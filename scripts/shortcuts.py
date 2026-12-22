#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Registers the capture shortcuts with the desktop environment, and removes them again.

  shortcuts.py status   [--desktop D]                 list the shortcuts and their conflicts
  shortcuts.py install  [--desktop D] [--exec PATH] [--on-conflict skip|replace]
  shortcuts.py remove   [--desktop D]                 undo, restoring replaced shortcuts

A shortcut that belongs to something else is never replaced unless --on-conflict replace is
given; the previous value is then saved in the state file and restored by "remove".
--dry-run shows the changes without making them. Exit codes: 0 done, 3 unsupported desktop.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, Iterable, List, NamedTuple, Optional, Tuple
from xml.sax.saxutils import escape

APP = "linux-capture-studio"
APP_ID = "org.linuxcapture.Studio"


class Action(NamedTuple):
    id: str
    name: str
    modifiers: Tuple[str, ...]  # Subset of ctrl, alt, shift, super.
    key: str
    desktop_action: str  # Section of the .desktop file, used by KDE.


ACTIONS = [
    Action("capture-menu", "Choose what to capture", (), "Print", "CaptureMenu"),
    Action("capture-region", "Capture a region", ("shift",), "Print", "CaptureRegion"),
    Action("capture-window", "Capture a window", ("ctrl",), "Print", "CaptureWindow"),
    Action("capture-active-window", "Capture the active window", ("alt",), "Print", "CaptureActiveWindow"),
    Action("record-toggle", "Start or stop recording", ("shift", "super"), "R", "RecordToggle"),
]

# Some keyboards send another key for Print, often F13, which X11 calls XF86Tools and GNOME
# uses to open its settings. An extra key has its own entry: "capture-region@XF86Tools".
def with_extra_keys(actions: List[Action], keys: Iterable[str]) -> List[Action]:
    extra = [a._replace(id=f"{a.id}@{key}", name=f"{a.name} ({key})", key=key)
             for key in keys for a in actions if a.key == "Print"]
    return actions + extra


# Shortcuts of earlier versions; an installation replaces them.
OBSOLETE = [Action("capture-default", "Capture the default target", (), "Print", "CaptureDefault")]

Combo = Tuple[frozenset, str]
MODIFIERS = {
    "control": "ctrl", "ctrl": "ctrl", "primary": "ctrl", "c": "ctrl",
    "alt": "alt", "mod1": "alt", "a": "alt",
    "shift": "shift", "s": "shift",
    "super": "super", "mod4": "super", "meta": "super", "win": "super", "w": "super",
}


def combo(action: Action) -> Combo:
    return frozenset(action.modifiers), action.key.lower()


def parse_gtk(text: str) -> Optional[Combo]:
    """'<Shift><Super>r' -> ({shift, super}, 'r')"""
    key = re.sub(r"<[^>]*>", "", text).strip().lower()
    if not key or key == "disabled":
        return None
    return frozenset(MODIFIERS.get(m.lower(), m.lower()) for m in re.findall(r"<([^>]+)>", text)), key


def parse_plus(text: str) -> Optional[Combo]:
    """'Meta+Shift+R' (Qt) or, with '-' as separator, 'W-S-r' (Openbox)."""
    parts = [p for p in re.split(r"[+-]", text.strip()) if p]
    if not parts or parts[-1].lower() == "none":
        return None
    return frozenset(MODIFIERS.get(p.lower(), p.lower()) for p in parts[:-1]), parts[-1].lower()


def gtk(action: Action, ctrl: str = "Control") -> str:
    names = {"ctrl": ctrl, "alt": "Alt", "shift": "Shift", "super": "Super"}
    return "".join(f"<{names[m]}>" for m in action.modifiers) + (action.key if len(action.key) > 1 else action.key.lower())


def plus(action: Action, names: Dict[str, str]) -> str:
    return "+".join([names[m] for m in ("super", "ctrl", "alt", "shift") if m in action.modifiers] + [action.key])


class Conflict(NamedTuple):
    owner: str
    location: Tuple[str, ...]  # Backend specific; enough for release().


class Backend:
    """One desktop environment. Subclasses must not write anything when dry is set."""

    name = ""
    relogin = False
    release_seconds = 0.0  # Time that the desktop needs to give up a key before it can be used again.

    def __init__(self, dry: bool):
        self.dry = dry

    def available(self) -> bool:
        raise NotImplementedError

    def bindings(self) -> Iterable[Tuple[Combo, Conflict]]:
        """Every shortcut in use, except the ones of this program."""
        raise NotImplementedError

    def release(self, conflict: Conflict, wanted: Combo) -> dict:
        """Frees the shortcut; returns what restore() needs."""
        raise NotImplementedError

    def restore(self, saved: dict) -> bool:
        raise NotImplementedError

    def add(self, action: Action, command: str) -> None:
        raise NotImplementedError

    def remove(self, action: Action) -> None:
        raise NotImplementedError

    def finish(self) -> None:
        pass

    def write(self, *command: str) -> None:
        if not self.dry:
            subprocess.run(system_tool(command), check=True, stdout=subprocess.DEVNULL)

    def write_file(self, path: Path, text: str) -> None:
        if self.dry:
            return
        path.parent.mkdir(parents=True, exist_ok=True)
        temporary = path.with_name(path.name + ".lcs-new")
        temporary.write_text(text, encoding="utf-8")
        if path.exists():
            shutil.copymode(path, temporary)
        temporary.replace(path)


def system_tool(command: Tuple[str, ...]) -> List[str]:
    """Prefers the tool of the distribution. The gsettings of Linuxbrew or conda, which may come
    first in PATH, has no access to dconf and writes to a file that the desktop never reads."""
    path = f"/usr/bin/{command[0]}"
    return [path if os.access(path, os.X_OK) else command[0], *command[1:]]


def output(*command: str) -> str:
    result = subprocess.run(system_tool(command), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
    return result.stdout if result.returncode == 0 else ""


def strings(variant: str) -> List[str]:
    """The string literals of a GVariant text such as "['<Super>a', 'b']"."""
    return [a or b for a, b in re.findall(r"'((?:[^'\\]|\\.)*)'|\"((?:[^\"\\]|\\.)*)\"", variant)]


def variant_list(values: Iterable[str]) -> str:
    items = ["'" + v.replace("\\", "\\\\").replace("'", "\\'") + "'" for v in values]
    return "[" + ", ".join(items) + "]" if items else "@as []"


class GSettings(Backend):
    """Shared by GNOME, Budgie, Cinnamon, and MATE."""

    schemas: Tuple[str, ...] = ()
    custom_schema = ""
    custom_root = ""
    fields = ("name", "command", "binding")
    release_seconds = 1.5

    def available(self) -> bool:
        return shutil.which("gsettings") is not None and self.schemas[0] in output("gsettings", "list-schemas").split()

    def path(self, identifier: str) -> str:
        return f"{self.custom_root}/{identifier}/"

    def custom_ids(self) -> List[str]:
        raise NotImplementedError

    def bindings(self):
        for schema in self.schemas:
            for line in output("gsettings", "list-recursively", schema).splitlines():
                _, key, value = (line.split(" ", 2) + ["", ""])[:3]
                if key in ("custom-keybindings", "custom-list"):
                    continue
                for text in strings(value):
                    parsed = parse_gtk(text)
                    if parsed:
                        yield parsed, Conflict(f"{schema} {key}", (schema, key))
        for identifier in self.custom_ids():
            if identifier.startswith(APP):
                continue
            target = f"{self.custom_schema}:{self.path(identifier)}"
            name = "".join(strings(output("gsettings", "get", target, self.fields[0]))[:1])
            for text in strings(output("gsettings", "get", target, self.fields[2])):
                parsed = parse_gtk(text)
                if parsed:
                    yield parsed, Conflict(f"custom shortcut '{name or identifier}'", (target, self.fields[2]))

    def release(self, conflict, wanted):
        schema, key = conflict.location
        previous = output("gsettings", "get", schema, key).strip()
        if previous.startswith(("[", "@as")):
            value = variant_list(s for s in strings(previous) if parse_gtk(s) != wanted)
        else:
            value = "''"
        self.write("gsettings", "set", schema, key, value)
        return {"schema": schema, "key": key, "previous": previous, "written": value}

    def restore(self, saved):
        current = output("gsettings", "get", saved["schema"], saved["key"]).strip()
        if strings(current) != strings(saved["written"]):
            return False  # Changed by the user in the meantime: theirs wins.
        self.write("gsettings", "set", saved["schema"], saved["key"], saved["previous"])
        return True

    def binding_value(self, action: Action) -> str:
        return gtk(action)

    def add(self, action, command):
        target = f"{self.custom_schema}:{self.path(f'{APP}-{action.id}')}"
        # A new value makes the desktop register the key again, even if that failed before.
        self.write("gsettings", "reset", target, self.fields[2])
        for field, value in zip(self.fields, (action.name, command, self.binding_value(action))):
            self.write("gsettings", "set", target, field, value)
        self.set_listed(f"{APP}-{action.id}", True)

    def remove(self, action):
        self.set_listed(f"{APP}-{action.id}", False)
        self.write("gsettings", "reset-recursively", f"{self.custom_schema}:{self.path(f'{APP}-{action.id}')}")

    def set_listed(self, identifier: str, listed: bool) -> None:
        pass


class Gnome(GSettings):
    name = "GNOME"
    schemas = (
        "org.gnome.settings-daemon.plugins.media-keys", "org.gnome.desktop.wm.keybindings",
        "org.gnome.shell.keybindings", "org.gnome.mutter.keybindings", "org.gnome.mutter.wayland.keybindings",
        "com.solus-project.budgie-wm",
    )
    custom_schema = "org.gnome.settings-daemon.plugins.media-keys.custom-keybinding"
    custom_root = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings"
    media = schemas[0]

    def release(self, conflict, wanted):
        saved = super().release(conflict, wanted)
        self.refresh_static(saved)
        return saved

    def restore(self, saved):
        restored = super().restore(saved)
        self.refresh_static(saved)
        return restored

    def refresh_static(self, saved: dict) -> None:
        """GNOME notices a change of "control-center-static" only when "control-center" changes."""
        schema, key = saved["schema"], saved["key"]
        if not key.endswith("-static"):
            return
        key = key[:-len("-static")]
        previous = output("gsettings", "get", schema, key).strip()
        if not previous.startswith(("[", "@as")):
            return
        self.write("gsettings", "set", schema, key, "@as []" if strings(previous) else "['']")
        self.write("gsettings", "reset", schema, key)
        if output("gsettings", "get", schema, key).strip() != previous:
            self.write("gsettings", "set", schema, key, previous)

    def paths(self) -> List[str]:
        return strings(output("gsettings", "get", self.media, "custom-keybindings"))

    def custom_ids(self):
        return [p.rstrip("/").rsplit("/", 1)[-1] for p in self.paths()]

    def set_listed(self, identifier, listed):
        paths = [p for p in self.paths() if p != self.path(identifier)] + ([self.path(identifier)] if listed else [])
        self.write("gsettings", "set", self.media, "custom-keybindings", variant_list(paths))


class Cinnamon(GSettings):
    name = "Cinnamon"
    schemas = ("org.cinnamon.desktop.keybindings", "org.cinnamon.desktop.keybindings.media-keys",
               "org.cinnamon.desktop.keybindings.wm")
    custom_schema = "org.cinnamon.desktop.keybindings.custom-keybinding"
    custom_root = "/org/cinnamon/desktop/keybindings/custom-keybindings"

    def custom_ids(self):
        # Cinnamon keeps a "__dummy__" entry that forces a reload; it is not a shortcut.
        return [i for i in strings(output("gsettings", "get", self.schemas[0], "custom-list")) if i != "__dummy__"]

    def binding_value(self, action):
        return variant_list([gtk(action)])

    def set_listed(self, identifier, listed):
        ids = strings(output("gsettings", "get", self.schemas[0], "custom-list"))
        ids = [i for i in ids if i != identifier] + ([identifier] if listed else [])
        self.write("gsettings", "set", self.schemas[0], "custom-list", variant_list(ids))


class Mate(GSettings):
    name = "MATE"
    schemas = ("org.mate.SettingsDaemon.plugins.media-keys", "org.mate.Marco.global-keybindings",
               "org.mate.Marco.window-keybindings")
    custom_schema = "org.mate.control-center.keybinding"
    custom_root = "/org/mate/desktop/keybindings"
    fields = ("name", "action", "binding")

    def custom_ids(self):  # MATE finds its shortcuts by listing the dconf directory.
        return [line.rstrip("/") for line in output("dconf", "list", self.custom_root + "/").split()]


class Xfce(Backend):
    name = "XFCE"
    channel = ("xfconf-query", "-c", "xfce4-keyboard-shortcuts")

    def available(self):
        return shutil.which("xfconf-query") is not None

    def bindings(self):
        for line in output(*self.channel, "-lv").splitlines():
            prop, _, value = line.partition(" ")
            match = re.match(r"/(commands|xfwm4)/custom/(.+)$", prop)
            if not match or match.group(2) == "override" or APP in value:
                continue
            parsed = parse_gtk(match.group(2))
            if parsed:
                yield parsed, Conflict(value.strip(), (prop, value.strip()))

    def release(self, conflict, wanted):
        prop, value = conflict.location
        self.write(*self.channel, "-p", prop, "-r")
        return {"property": prop, "value": value}

    def restore(self, saved):
        if output(*self.channel, "-p", saved["property"]).strip():
            return False
        self.write(*self.channel, "-p", saved["property"], "-n", "-t", "string", "-s", saved["value"])
        return True

    def add(self, action, command):
        self.write(*self.channel, "-p", "/commands/custom/" + gtk(action, "Primary"), "-n", "-t", "string", "-s", command)

    def remove(self, action):
        prop = "/commands/custom/" + gtk(action, "Primary")
        if APP in output(*self.channel, "-p", prop):
            self.write(*self.channel, "-p", prop, "-r")


def config_home() -> Path:
    return Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")


def ini_sections(text: str) -> List[List[str]]:
    """Splits an INI text into chunks that start at each header. Joining them gives the text back."""
    chunks: List[List[str]] = [[]]
    for line in text.splitlines(keepends=True):
        if line.startswith("["):
            chunks.append([])
        chunks[-1].append(line)
    return chunks


class Kde(Backend):
    """Plasma: kglobalaccel starts the actions of the installed .desktop file."""

    name = "KDE Plasma"
    relogin = True
    names = {"ctrl": "Ctrl", "alt": "Alt", "shift": "Shift", "super": "Meta"}

    def __init__(self, dry):
        super().__init__(dry)
        self.file = config_home() / "kglobalshortcutsrc"
        self.plasma6 = os.environ.get("KDE_SESSION_VERSION", "6") != "5"
        self.section = f"[services][{APP_ID}.desktop]" if self.plasma6 else f"[{APP_ID}.desktop]"

    def available(self):
        return True

    def text(self) -> str:
        return self.file.read_text(encoding="utf-8") if self.file.exists() else ""

    def bindings(self):
        configured = set()
        for chunk in ini_sections(self.text()):
            section = chunk[0].strip() if chunk else ""
            if APP_ID in section:
                continue
            for line in chunk[1:]:
                key, separator, value = line.rstrip("\n").partition("=")
                if not separator or key == "_k_friendly_name":
                    continue
                configured.add((section.split("[")[-1].rstrip("]"), key))
                # Plasma 5 and components: "active,default,name"; services of Plasma 6: "active".
                for text in value.split(",")[0].split("\\t"):
                    parsed = parse_plus(text)
                    if parsed:
                        yield parsed, Conflict(f"{section} {key}", (section, key))
        # Defaults that the user never touched exist only in the .desktop files.
        for root in (os.environ.get("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":"):
            for folder in ("kglobalaccel", "applications"):
                for file in sorted(Path(root, folder).glob("*.desktop")):
                    if APP_ID in file.name:
                        continue
                    action = "_launch"
                    for line in file.read_text(encoding="utf-8", errors="replace").splitlines():
                        if line.startswith("[Desktop Action "):
                            action = line[16:-1]
                        if line.startswith("X-KDE-Shortcuts=") and (file.name, action) not in configured:
                            for text in line.partition("=")[2].split(","):
                                parsed = parse_plus(text)
                                if parsed:
                                    section = f"[services][{file.name}]" if self.plasma6 else f"[{file.name}]"
                                    yield parsed, Conflict(f"{file.name} {action}", (section, action))

    def edit(self, section: str, key: str, value: Optional[str]) -> Optional[str]:
        """Sets or, with None, deletes a key. Returns the previous value."""
        chunks = ini_sections(self.text())
        chunk = next((c for c in chunks if c and c[0].strip() == section), None)
        if chunk is None:
            if value is None:
                return None
            if chunks[-1] and not chunks[-1][-1].endswith("\n"):
                chunks[-1][-1] += "\n"
            if chunks[-1] and chunks[-1][-1].strip():
                chunks[-1].append("\n")
            chunk = [f"{section}\n"]
            chunks.append(chunk)
        previous = None
        for index, line in enumerate(chunk):
            if line.startswith(key + "="):
                previous = line.rstrip("\n").partition("=")[2]
                del chunk[index]
                break
        if value is not None:
            chunk.insert(1, f"{key}={value}\n")
        elif not any(line.strip() for line in chunk[1:]):
            chunks.remove(chunk)
        self.write_file(self.file, "".join("".join(c) for c in chunks))
        return previous

    def release(self, conflict, wanted):
        section, key = conflict.location
        current = next((l.rstrip("\n").partition("=")[2] for c in ini_sections(self.text()) if c and c[0].strip() == section
                        for l in c if l.startswith(key + "=")), None)
        fields = (current or "none").split(",")
        keep = [t for t in fields[0].split("\\t") if parse_plus(t) not in (None, wanted)]
        written = ",".join(["\\t".join(keep) or "none"] + fields[1:])
        self.edit(section, key, written)
        return {"section": section, "key": key, "previous": current, "written": written}

    def restore(self, saved):
        current = next((l.rstrip("\n").partition("=")[2] for c in ini_sections(self.text()) if c and c[0].strip() == saved["section"]
                        for l in c if l.startswith(saved["key"] + "=")), None)
        if current != saved["written"]:
            return False
        self.edit(saved["section"], saved["key"], saved["previous"])
        return True

    def add(self, action, command):
        keys = plus(action, self.names)
        self.edit(self.section, action.desktop_action, keys if self.plasma6 else f"{keys},none,{action.name}")

    def remove(self, action):
        self.edit(self.section, action.desktop_action, None)


class Lxqt(Backend):
    name = "LXQt"
    relogin = True
    names = {"ctrl": "Control", "alt": "Alt", "shift": "Shift", "super": "Meta"}

    def __init__(self, dry):
        super().__init__(dry)
        self.file = config_home() / "lxqt" / "globalkeyshortcuts.conf"
        # Until the user changes something, the file of the distribution applies.
        self.default = next((Path(d, "lxqt/globalkeyshortcuts.conf") for d in
                             (os.environ.get("XDG_CONFIG_DIRS") or "/etc/xdg").split(":") + ["/usr/share"]
                             if Path(d, "lxqt/globalkeyshortcuts.conf").exists()), None)

    def available(self):
        return True

    def text(self) -> str:
        source = self.file if self.file.exists() else self.default
        return source.read_text(encoding="utf-8") if source else ""

    @staticmethod
    def keys(header: str) -> Optional[Combo]:
        match = re.match(r"\[(.+)\.\d+\]", header.strip())
        return parse_plus(match.group(1).replace("%2B", "+")) if match else None

    def bindings(self):
        for chunk in ini_sections(self.text()):
            body = "".join(chunk)
            parsed = self.keys(chunk[0]) if chunk else None
            if parsed and APP not in body and "Enabled=false" not in body:
                comment = re.search(r"^Comment=(.*)$", body, re.M)
                yield parsed, Conflict(comment.group(1) if comment else chunk[0].strip(), (chunk[0].strip(),))

    def toggle(self, header: str, enabled: bool) -> bool:
        chunks = ini_sections(self.text())
        for chunk in chunks:
            if chunk and chunk[0].strip() == header:
                old, new = ("Enabled=false\n", "Enabled=true\n") if enabled else ("Enabled=true\n", "Enabled=false\n")
                if old in chunk:
                    chunk[chunk.index(old)] = new
                elif not enabled:
                    chunk.insert(1, new)
                else:
                    return False
                self.write_file(self.file, "".join("".join(c) for c in chunks))
                return True
        return False

    def release(self, conflict, wanted):
        self.toggle(conflict.location[0], False)
        return {"header": conflict.location[0]}

    def restore(self, saved):
        return self.toggle(saved["header"], True)

    def add(self, action, command):
        self.remove(action)
        text = self.text()
        number = max([int(n) for n in re.findall(r"^\[.+\.(\d+)\]", text, re.M)] or [0]) + 1
        header = plus(action, self.names).replace("+", "%2B")
        text += ("" if not text or text.endswith("\n") else "\n") + (
            f"\n[{header}.{number}]\nComment={action.name}\nEnabled=true\nExec={', '.join(command.split(' '))}\n")
        self.write_file(self.file, text)

    def remove(self, action):
        chunks = ini_sections(self.text())
        kept = [c for c in chunks if not (APP in "".join(c) and c and self.keys(c[0]) == combo(action))]
        if len(kept) != len(chunks):
            self.write_file(self.file, "".join("".join(c) for c in kept).rstrip("\n") + "\n")


class Lxde(Backend):
    """LXDE delegates shortcuts to Openbox. The XML is edited as text to keep comments."""

    name = "LXDE (Openbox)"
    letters = {"ctrl": "C", "alt": "A", "shift": "S", "super": "W"}

    def __init__(self, dry):
        super().__init__(dry)
        folder = config_home() / "openbox"
        lxde = "LXDE" in os.environ.get("XDG_CURRENT_DESKTOP", "") or (folder / "lxde-rc.xml").exists()
        self.file = folder / ("lxde-rc.xml" if lxde else "rc.xml")
        self.default = next((Path(p) for p in ("/etc/xdg/openbox/LXDE/rc.xml" if lxde else "/etc/xdg/openbox/rc.xml",
                                               "/usr/share/lxde/openbox/rc.xml", "/etc/xdg/openbox/rc.xml") if Path(p).exists()), None)

    def available(self):
        return "</keyboard>" in self.text()

    def text(self) -> str:
        source = self.file if self.file.exists() else self.default
        return source.read_text(encoding="utf-8") if source else ""

    def blocks(self) -> List[str]:
        without_comments = re.sub(r"<!--.*?-->", lambda m: " " * len(m.group()), self.text(), flags=re.S)
        return [self.text()[m.start():m.end()] for m in re.finditer(r"<keybind\s.*?</keybind>", without_comments, re.S)]

    def bindings(self):
        for block in self.blocks():
            key = re.search(r'key="([^"]+)"', block)
            parsed = parse_plus(key.group(1)) if key else None
            if parsed and APP not in block:
                detail = re.search(r"<(?:command|execute)>(.*?)</", block, re.S) or re.search(r'action name="([^"]+)"', block)
                yield parsed, Conflict(detail.group(1).strip() if detail else key.group(1), (block,))

    def release(self, conflict, wanted):
        block = conflict.location[0]
        self.write_file(self.file, self.text().replace(block, "", 1))
        return {"block": block}

    def restore(self, saved):
        self.insert(saved["block"])
        return True

    def insert(self, block: str) -> None:
        head, separator, tail = self.text().rpartition("</keyboard>")
        self.write_file(self.file, head.rstrip() + "\n    " + block + "\n  " + separator + tail)

    def add(self, action, command):
        self.remove(action)
        key = "-".join([self.letters[m] for m in action.modifiers] + [action.key if len(action.key) > 1 else action.key.lower()])
        self.insert(f'<keybind key="{key}"><action name="Execute"><command>{escape(command)}</command></action></keybind>')

    def remove(self, action):
        text = self.text()
        for block in self.blocks():
            if APP in block and f"--action {action.id}<" in block:
                text = re.sub(r"[ \t]*" + re.escape(block) + r"\n?", "", text, count=1)
                self.write_file(self.file, text)

    def finish(self):
        if not self.dry and shutil.which("openbox") and os.environ.get("DISPLAY"):
            subprocess.run(["openbox", "--reconfigure"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


BACKENDS = {"gnome": Gnome, "budgie": Gnome, "cinnamon": Cinnamon, "mate": Mate, "xfce": Xfce,
            "kde": Kde, "lxqt": Lxqt, "lxde": Lxde, "openbox": Lxde}
ALIASES = {"unity": "gnome", "ubuntu": "gnome", "x-cinnamon": "cinnamon", "plasma": "kde"}


def detect() -> str:
    current = (os.environ.get("XDG_CURRENT_DESKTOP") or os.environ.get("DESKTOP_SESSION") or "").lower()
    parts = [ALIASES.get(p, p) for p in current.split(":")]
    return next((p for p in parts if p in BACKENDS), parts[-1] or "unknown")


def state_file() -> Path:
    return Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state") / APP / "shortcuts.json"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["status", "install", "remove"])
    parser.add_argument("--desktop", default="auto", choices=["auto", *BACKENDS])
    parser.add_argument("--exec", default=APP, help="path of the program")
    parser.add_argument("--on-conflict", default="skip", choices=["skip", "replace"])
    parser.add_argument("--also-key", metavar="KEYSYM", action="append", default=[],
                        help="another key that acts like Print, e.g. XF86Tools (GNOME, Budgie, Cinnamon, MATE)")
    parser.add_argument("--dry-run", action="store_true")
    options = parser.parse_args()

    state = json.loads(state_file().read_text(encoding="utf-8")) if state_file().exists() else {}
    desktop = options.desktop
    if desktop == "auto":
        desktop = state.get("desktop", detect()) if options.command == "remove" else detect()
    backend = BACKENDS[desktop](options.dry_run) if desktop in BACKENDS else None
    if backend is None or not backend.available():
        print(f"shortcuts: '{desktop}' has no supported shortcut configuration.")
        print("Assign these commands in the keyboard settings of your desktop:")
        for action in ACTIONS:
            print(f"  {'+'.join([*(m.capitalize() for m in action.modifiers), action.key]):16} {options.exec} --action {action.id}")
        return 0 if options.command == "remove" and not state else 3
    prefix = "would " if options.dry_run else ""
    if any(not re.fullmatch(r"[A-Za-z0-9_]+", key) for key in options.also_key):
        parser.error("--also-key needs the name of one key, such as XF86Tools")
    if options.also_key and not isinstance(backend, GSettings):
        parser.error(f"--also-key is not supported on {backend.name}")
    # An upgrade keeps the extra keys of the previous installation.
    extra_keys = list(dict.fromkeys([*state.get("extra_keys", []), *options.also_key]))
    actions = with_extra_keys(ACTIONS, extra_keys)
    obsolete = [a for a in with_extra_keys(OBSOLETE, extra_keys) if a.id in state.get("actions", [])]

    if options.command == "remove":
        for action in actions + obsolete:
            if action.id in state.get("actions", [a.id for a in ACTIONS]):
                backend.remove(action)
                print(f"shortcuts: {prefix}remove '{action.name}'")
        for saved in reversed(state.get("replaced", [])):
            done = backend.restore(saved)
            print(f"shortcuts: {prefix}restore {saved['owner']}" if done else
                  f"shortcuts: {saved['owner']} was changed since the installation; left as it is")
        if not options.dry_run and state_file().exists():
            state_file().unlink()
        backend.finish()
        return 0

    used: Dict[Combo, List[Conflict]] = {}
    for key, conflict in backend.bindings():
        used.setdefault(key, []).append(conflict)
    if options.command == "status":
        print(f"desktop\t{backend.name}")
        for action in actions:
            owners = "; ".join(c.owner for c in used.get(combo(action), []))
            print(f"{'conflict' if owners else 'free'}\t{'+'.join([*(m.capitalize() for m in action.modifiers), action.key])}\t{action.name}\t{owners}")
        return 0

    state = {"desktop": desktop, "extra_keys": extra_keys, "actions": state.get("actions", []), "replaced": state.get("replaced", [])}
    accepted = []
    try:
        for action in obsolete:
            backend.remove(action)
            if not options.dry_run:
                state["actions"].remove(action.id)
            print(f"shortcuts: {prefix}replace '{action.name}' of the earlier version")
        for action in actions:
            conflicts = used.get(combo(action), [])
            if conflicts and options.on_conflict == "skip":
                print(f"shortcuts: skipped '{action.name}': the keys belong to {conflicts[0].owner}")
                continue
            accepted.append(action)
            for conflict in conflicts:
                saved = backend.release(conflict, combo(action))
                state["replaced"].append({**saved, "owner": conflict.owner})
                print(f"shortcuts: {prefix}take the keys from {conflict.owner} (restored on uninstall)")
        if state["replaced"] and backend.release_seconds and not options.dry_run:
            time.sleep(backend.release_seconds)
        for action in accepted:
            backend.add(action, f"{options.exec} --action {action.id.split('@')[0]}")
            if action.id not in state["actions"]:
                state["actions"].append(action.id)
            print(f"shortcuts: {prefix}register '{action.name}'")
    finally:  # Even after an error, "remove" must be able to undo the finished part.
        if not options.dry_run:
            state_file().parent.mkdir(parents=True, exist_ok=True)
            state_file().write_text(json.dumps(state, indent=2) + "\n", encoding="utf-8")
    backend.finish()
    if backend.relogin:
        print("shortcuts: log out and in again to activate them.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        print(f"shortcuts: {error}", file=sys.stderr)
        sys.exit(1)

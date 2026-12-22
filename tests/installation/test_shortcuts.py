#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Runs shortcuts.py against sandboxed desktop configurations.

Never touches the settings of the user: HOME and the XDG directories point to a temporary
folder and GSettings uses its key file backend. Desktops whose tools are missing are skipped.
"""
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "shortcuts.py"
LABELS = 5


def schemas():
    if not shutil.which("gsettings"):
        return []
    return subprocess.run(["gsettings", "list-schemas"], stdout=subprocess.PIPE, universal_newlines=True).stdout.split()


class Sandbox(unittest.TestCase):
    def setUp(self):
        self.home = Path(tempfile.mkdtemp(prefix="lcs-shortcuts-"))
        self.addCleanup(shutil.rmtree, self.home)
        self.config = self.home / ".config"
        self.config.mkdir()
        keep = {k: v for k, v in os.environ.items() if k in ("PATH", "LANG", "XDG_DATA_DIRS", "DBUS_SESSION_BUS_ADDRESS")}
        self.env = {**keep, "HOME": str(self.home), "XDG_CONFIG_HOME": str(self.config), "GSETTINGS_BACKEND": "keyfile",
                    "XDG_STATE_HOME": str(self.home / "state"), "XDG_CONFIG_DIRS": str(self.home / "etc")}

    def run_script(self, *arguments, code=0):
        r = subprocess.run([str(SCRIPT), *arguments], env=self.env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        self.assertEqual(r.returncode, code, r.stdout)
        return r.stdout

    def tool(self, *command):
        return subprocess.run(command, env=self.env, stdout=subprocess.PIPE, check=True, universal_newlines=True).stdout.strip()

    def snapshot(self):
        return {str(p.relative_to(self.home)): p.read_text() for p in self.config.rglob("*") if p.is_file()}

    def round_trip(self, desktop):
        """dry run changes nothing; skip keeps foreign shortcuts; install is idempotent; remove restores."""
        before = self.snapshot()
        self.run_script("install", "--desktop", desktop, "--dry-run", "--on-conflict", "replace")
        self.assertEqual(self.snapshot(), before)
        self.assertFalse((self.home / "state").exists())
        self.assertIn("skipped", self.run_script("install", "--desktop", desktop))
        self.run_script("remove", "--desktop", desktop)
        out = self.run_script("install", "--desktop", desktop, "--on-conflict", "replace", "--exec", "/opt/x/linux-capture-studio")
        self.assertEqual(out.count("register"), LABELS)
        installed = self.snapshot()
        # Plasma refers to the .desktop file, every other desktop to the program.
        expected = "org.linuxcapture.Studio.desktop" if desktop == "kde" else "/opt/x/linux-capture-studio"
        self.assertIn(expected, "".join(installed.values()))
        self.assertNotIn("conflict", self.run_script("status", "--desktop", desktop))
        again = self.run_script("install", "--desktop", desktop, "--on-conflict", "replace", "--exec", "/opt/x/linux-capture-studio")
        self.assertNotIn("take the keys", again)
        self.run_script("remove")
        # The key file backend of GSettings keeps empty group headers; values must be gone.
        left = [line for text in self.snapshot().values() for line in text.splitlines() if not line.startswith("[org/")]
        self.assertFalse([line for line in left if "linux-capture-studio" in line or "org.linuxcapture" in line])


class GSettingsDesktops(Sandbox):
    def get(self, schema, key):
        return self.tool("gsettings", "get", schema, key)

    @unittest.skipUnless("org.gnome.settings-daemon.plugins.media-keys" in schemas(), "GNOME schemas are not installed")
    def test_gnome_keeps_existing_custom_shortcuts(self):
        media = "org.gnome.settings-daemon.plugins.media-keys"
        mine = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/mine/"
        self.tool("gsettings", "set", media, "custom-keybindings", f"['{mine}']")
        for field, value in (("name", "Mine"), ("command", "true"), ("binding", "<Shift><Super>r")):
            self.tool("gsettings", "set", f"{media}.custom-keybinding:{mine}", field, value)
        self.assertRegex(self.run_script("status", "--desktop", "gnome"), r"conflict\tShift\+Super\+R\t.*Mine")
        self.round_trip("gnome")
        self.assertEqual(self.get(media, "custom-keybindings"), f"['{mine}']")
        self.assertEqual(self.get(f"{media}.custom-keybinding:{mine}", "binding"), "'<Shift><Super>r'")

    @unittest.skipUnless("org.gnome.settings-daemon.plugins.media-keys" in schemas(), "GNOME schemas are not installed")
    def test_a_later_change_by_the_user_wins(self):
        media = "org.gnome.settings-daemon.plugins.media-keys"
        mine = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/mine/"
        target = f"{media}.custom-keybinding:{mine}"
        self.tool("gsettings", "set", media, "custom-keybindings", f"['{mine}']")
        self.tool("gsettings", "set", target, "binding", "<Shift>Print")
        self.run_script("install", "--desktop", "gnome", "--on-conflict", "replace")
        self.tool("gsettings", "set", target, "binding", "<Super>F5")
        self.assertIn("left as it is", self.run_script("remove"))
        self.assertEqual(self.get(target, "binding"), "'<Super>F5'")

    @unittest.skipUnless("org.gnome.settings-daemon.plugins.media-keys" in schemas(), "GNOME schemas are not installed")
    def test_an_upgrade_replaces_the_old_print_shortcut(self):
        media = "org.gnome.settings-daemon.plugins.media-keys"
        root = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/linux-capture-studio-"
        old = [f"{root}capture-default/", f"{root}capture-default@XF86Tools/"]
        self.tool("gsettings", "set", media, "custom-keybindings", str(old))
        for path, key in zip(old, ("Print", "XF86Tools")):
            self.tool("gsettings", "set", f"{media}.custom-keybinding:{path}", "binding", key)
        state = self.home / "state" / "linux-capture-studio" / "shortcuts.json"
        state.parent.mkdir(parents=True)
        state.write_text(json.dumps({"desktop": "gnome", "extra_keys": ["XF86Tools"], "replaced": [],
                                     "actions": ["capture-default", "capture-default@XF86Tools"]}))
        self.run_script("install", "--desktop", "gnome", "--on-conflict", "replace")
        listed = self.get(media, "custom-keybindings")
        self.assertNotIn("capture-default", listed)
        self.assertIn("capture-menu/", listed)
        self.assertIn("capture-menu@XF86Tools/", listed)
        self.assertNotIn("capture-default", state.read_text())

    @unittest.skipUnless("org.gnome.settings-daemon.plugins.media-keys" in schemas(), "GNOME schemas are not installed")
    def test_an_extra_print_key(self):
        media = "org.gnome.settings-daemon.plugins.media-keys"
        entry = f"{media}.custom-keybinding:/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/linux-capture-studio-"
        original = self.get(media, "control-center-static")
        self.tool("gsettings", "set", media, "control-center", "['<Super>i']")
        self.run_script("install", "--desktop", "gnome", "--on-conflict", "replace", "--also-key", "XF86Tools")
        self.assertEqual(self.get(media, "control-center"), "['<Super>i']")
        self.assertEqual(self.get(entry + "capture-region@XF86Tools/", "binding"), "'<Shift>XF86Tools'")
        self.assertIn("--action capture-region'", self.get(entry + "capture-region@XF86Tools/", "command"))
        self.assertNotIn("XF86Tools", self.get(media, "control-center-static"))
        upgrade = self.run_script("install", "--desktop", "gnome", "--on-conflict", "replace")
        self.assertIn("(XF86Tools)", upgrade, "an upgrade keeps the extra key")
        self.run_script("remove")
        self.assertEqual(self.get(media, "control-center-static"), original)
        self.assertNotIn("linux-capture-studio", self.get(media, "custom-keybindings"))
        self.run_script("install", "--desktop", "gnome", "--also-key", "a b", code=2)

    @unittest.skipUnless(os.access("/usr/bin/gsettings", os.X_OK) and "org.gnome.shell.keybindings" in schemas(), "no system gsettings with GNOME schemas")
    def test_a_foreign_gsettings_in_path_is_ignored(self):
        folder = self.home / "brew"
        folder.mkdir()
        (folder / "gsettings").write_text(f"#!/bin/sh\ntouch {self.home}/foreign\nexit 1\n")
        (folder / "gsettings").chmod(0o755)
        self.env["PATH"] = f"{folder}:{self.env['PATH']}"
        self.assertIn("Print", self.run_script("status", "--desktop", "gnome"))
        self.assertFalse((self.home / "foreign").exists())

    @unittest.skipUnless("org.cinnamon.desktop.keybindings" in schemas(), "Cinnamon schemas are not installed")
    def test_cinnamon(self):
        self.round_trip("cinnamon")

    @unittest.skipUnless("org.mate.SettingsDaemon.plugins.media-keys" in schemas(), "MATE schemas are not installed")
    def test_mate(self):
        self.tool("gsettings", "set", "org.mate.Marco.global-keybindings", "run-command-screenshot", "Print")
        self.round_trip("mate")
        self.assertEqual(self.get("org.mate.Marco.global-keybindings", "run-command-screenshot"), "'Print'")


class FileDesktops(Sandbox):
    def test_plasma_6(self):
        self.env["KDE_SESSION_VERSION"] = "6"
        file = self.config / "kglobalshortcutsrc"
        text = ("[kwin]\nExpose=Ctrl+F9,Ctrl+F9,Toggle\n_k_friendly_name=KWin\n\n"
                "[services][org.kde.spectacle.desktop]\nRectangularRegionScreenShot=Meta+Shift+Print\n_launch=Print\\tMeta+S\n")
        file.write_text(text)
        self.round_trip("kde")
        self.assertEqual(sorted(file.read_text().split()), sorted(text.split()))
        self.run_script("install", "--desktop", "kde", "--on-conflict", "replace")
        self.assertIn("[services][org.linuxcapture.Studio.desktop]\nRecordToggle=Meta+Shift+R", file.read_text())
        self.assertIn("_launch=Meta+S\n", file.read_text())

    def test_plasma_uses_defaults_of_desktop_files(self):
        folder = self.home / "share" / "kglobalaccel"
        folder.mkdir(parents=True)
        (folder / "org.kde.spectacle.desktop").write_text("[Desktop Entry]\nX-KDE-Shortcuts=Print\n[Desktop Action Win]\nX-KDE-Shortcuts=Alt+Print\n")
        self.env["XDG_DATA_DIRS"] = str(self.home / "share")
        self.assertEqual(len(re.findall("^conflict", self.run_script("status", "--desktop", "kde"), re.M)), 2)

    def test_plasma_5(self):
        self.env["KDE_SESSION_VERSION"] = "5"
        file = self.config / "kglobalshortcutsrc"
        file.write_text("[org.kde.spectacle.desktop]\n_launch=Print,Print,Spectacle\n")
        self.round_trip("kde")
        self.assertIn("_launch=Print,Print,Spectacle", file.read_text())

    def test_lxqt(self):
        file = self.config / "lxqt" / "globalkeyshortcuts.conf"
        file.parent.mkdir()
        text = "[General]\nMultipleActionsBehaviour=first\n\n[Print.12]\nComment=Screenshot\nEnabled=true\nExec=screengrab\n"
        file.write_text(text)
        self.round_trip("lxqt")
        self.assertEqual(file.read_text(), text)

    def test_lxde(self):
        file = self.config / "openbox" / "lxde-rc.xml"
        file.parent.mkdir()
        file.write_text('<openbox_config>\n  <keyboard>\n    <!-- <keybind key="S-Print"></keybind> -->\n'
                        '    <keybind key="Print"><action name="Execute"><command>scrot</command></action></keybind>\n  </keyboard>\n</openbox_config>\n')
        self.env["XDG_CURRENT_DESKTOP"] = "LXDE"
        self.round_trip("lxde")
        self.assertIn("<command>scrot</command>", file.read_text())
        self.assertIn("<!-- <keybind", file.read_text())

    @unittest.skipUnless(shutil.which("xfconf-query") and shutil.which("dbus-run-session"), "xfconf is not installed")
    def test_xfce(self):
        # One private bus for the whole test, so that one xfconfd serves it.
        code = ("import subprocess as s,sys;q=['xfconf-query','-c','xfce4-keyboard-shortcuts'];r=lambda *a,ok=0:(lambda p:(p.returncode==ok or sys.exit(p.stdout),p.stdout)[1])"
                "(s.run(a,stdout=s.PIPE,stderr=s.STDOUT,universal_newlines=True));x=sys.argv[1];"
                "r(*q,'-p','/commands/custom/Print','-n','-t','string','-s','xfce4-screenshooter');"
                "assert 'skipped' in r(x,'install','--desktop','xfce');r(x,'remove');"
                "o=r(x,'install','--desktop','xfce','--on-conflict','replace');assert o.count('register')==5,o;"
                "l=r(*q,'-lv');assert 'xfce4-screenshooter' not in l and '<Primary>Print' in l,l;"
                "r(x,'remove');l=r(*q,'-lv');assert 'linux-capture' not in l and 'xfce4-screenshooter' in l,l")
        self.tool("dbus-run-session", "--", "python3", "-c", code, str(SCRIPT))

    def test_unknown_desktop_explains_the_manual_way(self):
        self.env["XDG_CURRENT_DESKTOP"] = "sway"
        self.assertIn("--action capture-region", self.run_script("install", code=3))


if __name__ == "__main__":
    unittest.main()

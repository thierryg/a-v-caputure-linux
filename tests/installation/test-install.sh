#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Installs, upgrades, and uninstalls in a throwaway home directory. "sudo" is replaced by a
# stub that only records its arguments, so nothing outside the sandbox can change.
# Usage: test-install.sh BUILD_DIR
set -uo pipefail
source_dir=$(cd "$(dirname "$0")/../.." && pwd)
build=$(cd "${1:?build directory}" && pwd)
box=$(mktemp -d "${TMPDIR:-/tmp}/lcs-install-XXXXXX")
trap 'rm -rf "$box"' EXIT
mkdir -p "$box/home" "$box/stubs"
printf '#!/bin/sh\necho "$@" >>"%s/sudo.log"\n' "$box" >"$box/stubs/sudo"
chmod +x "$box/stubs/sudo"
prefix=$box/home/.local
config=$box/home/.config/linux-capture-studio/config.json
autostart=$box/home/.config/autostart/org.linuxcapture.Studio.desktop

failures=0 checks=0
check() { # DESCRIPTION COMMAND...
    local text=$1; shift
    checks=$((checks + 1))
    if "$@" >/dev/null 2>&1; then return; fi
    failures=$((failures + 1)); echo "FAILED: $text   [$*]"
}
# shellcheck disable=SC2317,SC2329
absent() { ! "$@"; }
sandbox() {
    # Without the stub, the real sudo would run.
    [[ -x $box/stubs/sudo ]] || { echo "FATAL: the sudo stub is missing" >&2; kill $$; exit 1; }
    env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS HOME="$box/home" XDG_CONFIG_HOME="$box/home/.config" \
        XDG_STATE_HOME="$box/home/.local/state" XDG_CURRENT_DESKTOP=LXQt GSETTINGS_BACKEND=keyfile \
        PATH="$box/stubs:$PATH" "$@" >"$box/last.log" 2>&1
}
install() { sandbox "$source_dir/scripts/install.sh" --prefix "$prefix" --build-dir "$build" "$@"; }
# shellcheck disable=SC2317,SC2329
value() { grep -q "\"$1\": $2" "$config"; }

# --- Dry run and refusals change nothing ---
check "dry run succeeds" install --dry-run --non-interactive
check "invalid option is refused" absent install --language xx -y
printf '\n\n\n\n\n\nno\n' >"$box/answers"
export LCS_ANSWERS_FROM_STDIN=1
check "answering no stops" absent install --shortcuts none <"$box/answers"
unset LCS_ANSWERS_FROM_STDIN
check "nothing was installed" absent test -e "$prefix/bin"
check "nothing was configured" absent test -e "$box/home/.config/linux-capture-studio"

for answer in "1:add the free keys" "2:use all keys" "3:add none"; do
    printf 'en\nno\nwrong\n%s\n' "${answer%%:*}" >"$box/answers"
    export LCS_ANSWERS_FROM_STDIN=1
    check "shortcut question, answer ${answer%%:*}" install --dry-run <"$box/answers"
    unset LCS_ANSWERS_FROM_STDIN
    check "a wrong answer is asked again" grep -q "Please type 1, 2, or 3" "$box/last.log"
    check "the plan explains answer ${answer%%:*}" grep -q "Shortcuts  *${answer#*:}" "$box/last.log"
done

# --- Interactive: language, tray at login, folders, log, AppArmor, go ---
printf 'fr\noui\n%s\n%s\nyes\nyes\nyes\n' "$box/home/Video/pics" "$box/home/Video/capture" >"$box/answers"
export LCS_ANSWERS_FROM_STDIN=1
check "interactive installation" install --shortcuts replace <"$box/answers"
unset LCS_ANSWERS_FROM_STDIN
cp "$box/last.log" "$box/install.log"
check "tray question is asked" grep -q "Tray at login   yes" "$box/install.log"
check "program runs" sandbox "$prefix/bin/linux-capture-studio" --version
check "menu entry is valid" desktop-file-validate "$prefix/share/applications/org.linuxcapture.Studio.desktop"
check "menu entry starts this copy" grep -qx "Exec=$prefix/bin/linux-capture-studio" "$prefix/share/applications/org.linuxcapture.Studio.desktop"
check "icons" test -f "$prefix/share/icons/hicolor/scalable/apps/org.linuxcapture.Studio.svg" -a -f "$prefix/share/icons/hicolor/48x48/apps/org.linuxcapture.Studio.png"
check "language" value language '"fr"'
check "tray setting" value trayEnabled true
check "folder" grep -q "$box/home/Video/capture" "$config"
check "autostart entry" grep -qx "Exec=$prefix/bin/linux-capture-studio --tray" "$autostart"
check "shortcuts registered" grep -q -- "--action, capture-region" "$box/home/.config/lxqt/globalkeyshortcuts.conf"
check "root needs no file of the sources" absent grep -q "$source_dir" "$box/sudo.log"
check "system part goes through sudo" grep -q "system-integration.sh install --log --apparmor --executable $prefix/bin/linux-capture-studio" "$box/sudo.log"

# --- Enter also takes the F13 code of some Print keys, "no" leaves it to GNOME ---
# shellcheck disable=SC2317,SC2329
gnome() { sandbox env XDG_CURRENT_DESKTOP=GNOME "$source_dir/scripts/install.sh" --prefix "$box/other" --build-dir "$build" "$@"; }
sandbox env XDG_CURRENT_DESKTOP=GNOME "$source_dir/scripts/shortcuts.py" status
if grep -q "^desktop.GNOME" "$box/last.log"; then # Only where the GNOME schemas are installed.
    for answer in ":use all keys and F13," "no:use all keys,"; do
        printf 'en\nno\n2\n%s\n\n\n\n\n' "${answer%%:*}" >"$box/answers"
        export LCS_ANSWERS_FROM_STDIN=1
        check "F13 question, answer '${answer%%:*}'" gnome --dry-run <"$box/answers"
        unset LCS_ANSWERS_FROM_STDIN
        check "the plan shows '${answer#*:}'" grep -q "${answer#*:}" "$box/last.log"
    done
else
    echo "skipped: F13 question (no GNOME schemas)"
fi

# --- Enter keeps the earlier answers ---
printf '\n\n\n\n\n\n\n' >"$box/answers"
export LCS_ANSWERS_FROM_STDIN=1
check "all defaults after an installation" install --dry-run <"$box/answers"
unset LCS_ANSWERS_FROM_STDIN
check "Enter keeps the language" grep -qE "Language +fr$" "$box/last.log"
check "Enter keeps the tray icon" grep -qE "Tray at login +yes$" "$box/last.log"
check "Enter keeps the folder" grep -qE "Videos +$box/home/Video/capture$" "$box/last.log"

# --- A folder that needs sudo: root reads only local copies. This stub really runs the command. ---
mkdir "$box/system"
printf '#!/bin/sh\necho "$@" >>"%s/sudo-system.log"\nchmod 755 "%s/system"\n"$@"\n' "$box" "$box" >"$box/stubs/sudo.system"
cp "$box/stubs/sudo" "$box/stubs/sudo.record"
cp "$box/stubs/sudo.system" "$box/stubs/sudo"; chmod +x "$box/stubs/sudo"
chmod 555 "$box/system"
check "installation with sudo" sandbox "$source_dir/scripts/install.sh" --prefix "$box/system/usr" --build-dir "$build" -y
check "the program of that installation runs" sandbox "$box/system/usr/bin/linux-capture-studio" --version
check "it is complete" test -s "$box/system/usr/share/linux-capture-studio/manifest.txt" -a -x "$box/system/usr/share/linux-capture-studio/system-integration.sh"
check "root needs neither the sources nor the build" absent grep -qE "$source_dir|$build" "$box/sudo-system.log"
cp "$box/stubs/sudo.record" "$box/stubs/sudo"

# --- Upgrade: idempotent, keeps settings, removes obsolete files ---
sandbox "$prefix/bin/linux-capture-studio" --set image.jpegQuality=61
echo old >"$prefix/share/linux-capture-studio/obsolete"
echo "$prefix/share/linux-capture-studio/obsolete" >>"$prefix/share/linux-capture-studio/manifest.txt"
echo "$box/home/precious/../precious/file" >>"$prefix/share/linux-capture-studio/manifest.txt"
mkdir -p "$box/home/precious" "$box/home/Video/capture"; echo keep >"$box/home/precious/file"; echo video >"$box/home/Video/capture/a.mp4"
cp "$config" "$box/before.json"
check "non-interactive upgrade" install -y
check "settings are unchanged" cmp "$config" "$box/before.json"
check "autostart is unchanged" test -f "$autostart"
check "obsolete file is gone" absent test -e "$prefix/share/linux-capture-studio/obsolete"
check "--no-tray removes the autostart entry" install -y --no-tray
check "autostart is gone" absent test -e "$autostart"
install -y --tray

# --- Uninstallation ---
uninstaller=$prefix/bin/linux-capture-studio-uninstall
find "$box/home" -type f | sort | xargs -d '\n' md5sum >"$box/tree1"
check "dry run" sandbox "$uninstaller" --dry-run
find "$box/home" -type f | sort | xargs -d '\n' md5sum >"$box/tree2"
check "dry run changes nothing" cmp "$box/tree1" "$box/tree2"
check "dry run lists the program" grep -q "would remove $prefix/bin/linux-capture-studio" "$box/last.log"
echo "$box/home/precious/file" >>"$prefix/share/linux-capture-studio/manifest.txt"
check "non-interactive uninstallation" sandbox "$uninstaller" -y
check "program is gone" absent test -e "$prefix/bin/linux-capture-studio"
check "no file is left in the prefix" test -z "$(find "$prefix/bin" "$prefix/share" -type f 2>/dev/null | grep -v 'mimeinfo.cache\|icon-theme.cache')"
check "autostart is gone" absent test -e "$autostart"
check "shortcuts are gone" absent grep -qs linux-capture-studio "$box/home/.config/lxqt/globalkeyshortcuts.conf"
check "settings are kept" test -f "$config"
check "captures are kept" test -f "$box/home/Video/capture/a.mp4"
check "files outside the prefix are never removed" test -f "$box/home/precious/file"
check "second run reports that nothing is installed" absent sandbox "$source_dir/scripts/uninstall.sh" --prefix "$prefix" -y
install -y
check "--remove-config" sandbox "$uninstaller" -y --remove-config
check "settings are gone" absent test -e "$box/home/.config/linux-capture-studio"
check "captures are still kept" test -f "$box/home/Video/capture/a.mp4"

# --- Staging for packages ---
check "DESTDIR" env DESTDIR="$box/stage" "$source_dir/scripts/install.sh" --prefix /usr --build-dir "$build" -y
check "staged below DESTDIR" test -x "$box/stage/usr/bin/linux-capture-studio"
check "system files can be staged" env DESTDIR="$box/stage" "$source_dir/scripts/system-integration.sh" install
check "log rotation file" grep -q "rotate 8" "$box/stage/etc/logrotate.d/linux-capture-studio"
check "AppArmor names the program" grep -q "profile linux-capture-studio /usr/bin/linux-capture-studio {" "$box/stage/etc/apparmor.d/linux-capture-studio"
check "paths cannot inject rules" absent env DESTDIR="$box/stage" "$source_dir/scripts/system-integration.sh" install --executable '/a b { /** rw, }'

if ((failures)); then echo "--- last output"; tail -n 30 "$box/last.log"; echo "--- install"; tail -n 40 "$box/install.log"; fi
echo "$((checks - failures)) of $checks checks passed"
exit $((failures > 0))

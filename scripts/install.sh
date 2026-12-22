#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Installs the program that was built in --build-dir. Asks about everything it changes;
# run it again to upgrade or to change an answer. Settings and captures are kept.
#
# Usage: install.sh [options]
#   --prefix DIR              default ~/.local; /usr/local installs for every user
#   --build-dir DIR           default build/release
#   --non-interactive, -y     no questions: apply the options below, leave the rest alone
#   --language CODE           system, en, fr, es, de, nl, pt, it
#   --tray | --no-tray        icon in the system tray when the session opens (default: no)
#   --shortcuts MODE          skip (keep conflicting shortcuts), replace, or none
#   --f13-print          the Print key of this keyboard sends F13 and opens the GNOME settings
#   --image-dir DIR           default folder of images
#   --video-dir DIR           default folder of videos
#   --system-log | --no-system-log   log file in /var/log with logrotate (needs sudo)
#   --apparmor | --no-apparmor       AppArmor confinement (needs sudo)
#   --dry-run                 show the plan and stop
# DESTDIR stages the files only, for packages.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
app=linux-capture-studio
app_id=org.linuxcapture.Studio
prefix=$HOME/.local build=$here/../build/release
ask=1 dry=0 language='' tray='' shortcuts='' f13='' images='' videos='' system_log='' apparmor=''
usage() { sed -n '4,23s/^# \{0,1\}//p' "$0"; }
die() { echo "install: error: $*" >&2; exit 1; }
while (($#)); do
    case $1 in
        --prefix) prefix=${2:?}; shift ;;
        --build-dir) build=${2:?}; shift ;;
        --non-interactive | -y | --yes) ask=0 ;;
        --f13-print) f13=yes ;;
        --language) language=${2:?}; shift ;;
        --tray) tray=yes ;; --no-tray) tray=no ;;
        --shortcuts) shortcuts=${2:?}; shift ;;
        --image-dir) images=${2:?}; shift ;;
        --video-dir) videos=${2:?}; shift ;;
        --system-log) system_log=yes ;; --no-system-log) system_log=no ;;
        --apparmor) apparmor=yes ;; --no-apparmor) apparmor=no ;;
        --dry-run) dry=1 ;;
        -h | --help) usage; exit 0 ;;
        *) usage >&2; die "unknown option $1" ;;
    esac
    shift
done
[[ $prefix == /* ]] || die "--prefix must be an absolute path"
[[ -z $language || $language =~ ^(system|en|fr|es|de|nl|pt|it)$ ]] || die "unknown language $language"
[[ -z $shortcuts || $shortcuts =~ ^(skip|replace|none)$ ]] || die "--shortcuts is skip, replace, or none"
build=$(cd "$build" 2>/dev/null && pwd) || die "no build found; run 'make release' first"
[[ -x $build/src/$app ]] || die "$build contains no program; run 'make release' first"
((EUID != 0)) || [[ $prefix != "$HOME"/* ]] || [[ -n ${DESTDIR:-} ]] ||
    die "do not run this as root; it asks for sudo where that is needed"

# Without a terminal nobody can answer.
if ((ask)) && ! { [[ -t 0 ]] || [[ -n ${LCS_ANSWERS_FROM_STDIN:-} ]]; }; then ask=0; fi
question() { # VARIABLE TEXT DEFAULT [CHOICES], where the choices show the default in capitals
    local -n answer=$1
    [[ -n $answer ]] && return
    if ((ask)); then
        read -r -p "$2 ${4:-[$3]}: " answer || true
        answer=${answer:-$3}
    fi
}
# After an earlier installation, the default is the current setting, so Enter never changes it.
current() { # SECTION KEY DEFAULT
    python3 - "${XDG_CONFIG_HOME:-$HOME/.config}/$app/config.json" "$@" <<'PY' 2>/dev/null || echo "$3"
import json, sys
file, section, key, default = sys.argv[1:]
value = json.load(open(file, encoding="utf-8"))[section][key]
print({True: "yes", False: "no"}.get(value, value) if value != "" else default)
PY
}
present() { if [[ -e $1 ]]; then echo yes; else echo no; fi; }
yes_no() { # VARIABLE TEXT DEFAULT
    question "$1" "$2" "$3" "$([[ $3 == yes ]] && echo '[YES/no]' || echo '[yes/NO]')"
    local -n value=$1
    case ${value,,} in y | yes | o | oui | s | si | sí | sim | j | ja) value=yes ;; '') ;; *) value=no ;; esac
}

declare DISTRIBUTION CODENAME KERNEL ARCHITECTURE DESKTOP DISPLAY_SERVER
eval "$("$here/detect-environment.sh")"
cat <<EOF
Linux Capture Studio installer
  Distribution    $DISTRIBUTION${CODENAME:+ ($CODENAME)}
  Kernel          $KERNEL, $ARCHITECTURE
  Desktop         $DESKTOP
  Display server  $DISPLAY_SERVER
EOF

manifest=$prefix/share/$app/manifest.txt
stage() {
    # The menu entry contains the installation path.
    cmake -DCMAKE_INSTALL_PREFIX="$prefix" "$build" >/dev/null
    if [[ $1 == sudo ]]; then
        # root cannot read the sources on a network file system such as sshfs or NFS:
        # collect the files in a local directory first.
        local collected; collected=$(mktemp -d)
        DESTDIR=$collected cmake --install "$build" --prefix "$prefix" >/dev/null
        "$@" mkdir -p "$prefix"
        "$@" cp -r "$collected$prefix/." "$prefix/"
        rm -rf --one-file-system "$collected"
    else
        "$@" cmake --install "$build" --prefix "$prefix" >/dev/null
    fi
    local list; list=$(mktemp)
    { cat "$build/install_manifest.txt"; printf '\n%s\n' "$manifest"; } | sed '/^$/d' | sort -u >"$list"
    # An upgrade removes files that only the previous version had.
    if [[ -f ${DESTDIR:-}$manifest ]]; then
        comm -23 <(sort -u "${DESTDIR:-}$manifest") "$list" | while IFS= read -r old; do
            if [[ $old == "$prefix"/* && $old != *..* ]]; then "$@" rm -f -- "${DESTDIR:-}$old"; fi
        done
    fi
    "$@" install -m 0644 "$list" "${DESTDIR:-}$manifest"
    rm -f "$list"
}
if [[ -n ${DESTDIR:-} ]]; then
    export DESTDIR
    ((dry)) && { echo "Would stage $prefix below $DESTDIR."; exit 0; }
    stage env
    echo "Staged $prefix below $DESTDIR. The desktop integration is left to the package."
    exit 0
fi

echo
"$here/install-deps.sh" --check --groups runtime ||
    { ((ask)) && "$here/install-deps.sh" --groups runtime; } || echo "install: continuing without the packages above"

echo
((ask)) && echo "Press Enter to accept the choice in capitals or the value in brackets."
default=$(current general language system)
languages=system/en/fr/es/de/nl/pt/it
question language "Language" "$default" "[${languages/$default/${default^^}}]"
language=${language,,}
[[ -z $language || $language =~ ^(system|en|fr|es|de|nl|pt|it)$ ]] || die "unknown language $language"
yes_no tray "Show an icon in the system tray when the session opens?" "$(current general trayEnabled no)"
if [[ -z $shortcuts ]] && ((ask)); then
    if status=$("$here/shortcuts.py" status 2>/dev/null); then
        echo; echo "Linux Capture Studio can start with these keys:"
        free='' used=0
        while IFS=$'\t' read -r state keys name owner; do
            owner=${owner//org.gnome.shell.keybindings /GNOME: }
            if [[ $state == free ]]; then free+="${free:+, }$keys"; note='free'
            else used=$((used + 1)); note="already used by $owner"; fi
            printf '  %-15s %-28s %s\n' "$keys" "$name" "$note"
        done < <(tail -n +2 <<<"$status")
        echo
        if ((used)); then
            echo "Some keys already do something else. What do you want?"
            echo "  1  Change nothing that exists. Add only the free keys: ${free:-none is free}."
            echo "  2  Use all keys for Linux Capture Studio. They stop doing what they do now;"
            echo "     uninstalling the program restores them."
            echo "  3  Add no keyboard shortcut. Start the program from the menu."
        else
            echo "All keys are free. What do you want?"
            echo "  1  Add these shortcuts."
            echo "  3  Add no keyboard shortcut. Start the program from the menu."
        fi
        until [[ $shortcuts =~ ^(skip|replace|none)$ ]]; do
            shortcuts=''
            question shortcuts "Your choice" 1 "$( ((used)) && echo "[1/2/3, default 1]" || echo "[1/3, default 1]")"
            case $shortcuts in
                1) shortcuts=skip ;;
                2) shortcuts=replace ;;
                3) shortcuts=none ;;
                skip | replace | none) ;;
                *) echo "Please type 1, 2, or 3." ;;
            esac
        done
        if [[ $shortcuts == replace && $status == $'desktop\tGNOME'* ]]; then
            echo; echo "On some keyboards, Print sends another code (F13) and GNOME opens its settings."
            echo "Yes makes that code take a capture too. Answer no only if your keyboard has a"
            echo "separate key for the settings that you want to keep."
            yes_no f13 "Use this code for captures too?" yes
        fi
    else
        echo; echo "Keyboard shortcuts: this desktop has no supported configuration; the program explains the manual way."
        shortcuts=none
    fi
    echo
fi
pictures=$(xdg-user-dir PICTURES 2>/dev/null || true) movies=$(xdg-user-dir VIDEOS 2>/dev/null || true)
[[ -n $pictures && $pictures != "$HOME" ]] || pictures=$HOME/Pictures
[[ -n $movies && $movies != "$HOME" ]] || movies=$HOME/Videos
question images "Folder for images" "$(current image directory "$pictures/Screenshots")"
question videos "Folder for videos" "$(current video directory "$movies/Captures")"
yes_no system_log "Write a log to /var/log/$app, rotated by logrotate? It needs sudo" "$(present "/etc/logrotate.d/$app")"
yes_no apparmor "Confine the program with AppArmor? It needs sudo" "$(present "/etc/apparmor.d/$app")"

sudo=()
probe=$prefix; while [[ ! -e $probe ]]; do probe=$(dirname "$probe"); done
[[ -w $probe ]] || sudo=(sudo)
unchanged='unchanged'
case $shortcuts in
    skip) shortcuts_text='add the free keys, keep the others as they are' ;;
    replace)
        shortcuts_text='use all keys, restored on uninstall'
        if [[ $f13 == yes ]]; then shortcuts_text='use all keys and F13, restored on uninstall'; fi
        ;;
    none) shortcuts_text='add none' ;;
    *) shortcuts_text=$unchanged ;;
esac
cat <<EOF

Plan
  Program files   $prefix${sudo:+ (with sudo)}
  Language        ${language:-$unchanged}
  Tray at login   ${tray:-$unchanged}
  Shortcuts       $shortcuts_text
  Images          ${images:-$unchanged}
  Videos          ${videos:-$unchanged}
  /var/log file   ${system_log:-$unchanged}
  AppArmor        ${apparmor:-$unchanged}
EOF
((dry)) && { echo "Dry run: nothing was changed."; exit 0; }
if ((ask)); then
    go=''; yes_no go "Install now?" yes
    [[ $go == yes ]] || { echo "Nothing was changed."; exit 1; }
fi

stage "${sudo[@]}" env
program=$prefix/bin/$app
"$program" --version >/dev/null || die "the installed program does not start; run it from a terminal for details"

settings=()
[[ -n $language ]] && settings+=(--set "general.language=${language/#system/}")
[[ -n $tray ]] && settings+=(--set "general.trayEnabled=$([[ $tray == yes ]] && echo true || echo false)")
[[ -n $images ]] && settings+=(--set "image.directory=${images/#\~/$HOME}")
[[ -n $videos ]] && settings+=(--set "video.directory=${videos/#\~/$HOME}")
# The desktop starts the program for these keys; a second registration would only conflict.
[[ $shortcuts == skip || $shortcuts == replace ]] && settings+=(--set "shortcuts.enabled=false")
((${#settings[@]})) && "$program" "${settings[@]}"

autostart=${XDG_CONFIG_HOME:-$HOME/.config}/autostart/$app_id.desktop
case $tray in
    yes)
        mkdir -p "$(dirname "$autostart")"
        printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=Linux Capture Studio' "Exec=$program --tray" \
            "TryExec=$program" "Icon=$app_id" 'Terminal=false' 'X-GNOME-Autostart-Delay=5' >"$autostart"
        ;;
    no) rm -f "$autostart" ;;
esac
if [[ $shortcuts == skip || $shortcuts == replace ]]; then
    extra=()
    [[ $f13 == yes ]] && extra+=(--also-key XF86Tools)
    "$here/shortcuts.py" install --exec "$program" --on-conflict "$shortcuts" "${extra[@]}" || true
fi

system=()
[[ $system_log == yes ]] && system+=(--log)
[[ $apparmor == yes ]] && system+=(--apparmor --executable "$program")
if ((${#system[@]})); then
    sysroot=$(sed -n 's/^LCS_SYSROOT:PATH=//p' "$build/CMakeCache.txt")
    [[ $apparmor == yes && -n $sysroot ]] && system+=(--library-dir "$sysroot")
    echo "install: sudo is needed for the log file and AppArmor"
    # The installed copy: root cannot read the sources on a network file system.
    integration=$prefix/share/$app/system-integration.sh
    (cd / && sudo "$integration" install "${system[@]}") || {
        echo "install: the log file and AppArmor were not set up; the program works without them. Try again with:" >&2
        echo "  sudo $integration install ${system[*]}" >&2
    }
fi
command -v update-desktop-database >/dev/null && "${sudo[@]}" update-desktop-database -q "$prefix/share/applications" || true
command -v gtk-update-icon-cache >/dev/null && "${sudo[@]}" gtk-update-icon-cache -qtf "$prefix/share/icons/hicolor" || true

echo
echo "Installed. Start it from the menu or with: $program"
[[ :$PATH: == *":$prefix/bin:"* ]] || echo "$prefix/bin is not in your PATH; new sessions usually add it."
echo "To remove it: $prefix/bin/$app-uninstall"

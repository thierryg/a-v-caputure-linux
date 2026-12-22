#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Removes the program and everything the installer changed. Captures are never deleted.
#
# Usage: linux-capture-studio-uninstall [options]
#   --dry-run               show what would be removed
#   --non-interactive, -y   no questions; settings and logs are kept unless requested
#   --remove-config         also delete settings, history, and the personal log
#   --purge-logs            also delete /var/log/linux-capture-studio
#   --prefix DIR            installation to remove (default: the one this script belongs to)
set -euo pipefail

app=linux-capture-studio
app_id=org.linuxcapture.Studio
self=$(readlink -f "$0")
here=$(dirname "$self")
prefix='' ask=1 dry=0 config='' logs=''
usage() { sed -n '4,12s/^# \{0,1\}//p' "$self"; }
die() { echo "uninstall: error: $*" >&2; exit 1; }
while (($#)); do
    case $1 in
        --dry-run) dry=1 ;;
        --non-interactive | -y | --yes) ask=0 ;;
        --remove-config) config=yes ;;
        --purge-logs) logs=yes ;;
        --prefix) prefix=${2:?}; shift ;;
        -h | --help) usage; exit 0 ;;
        *) usage >&2; die "unknown option $1" ;;
    esac
    shift
done
if [[ -z $prefix ]]; then
    if [[ $(basename "$here") == bin ]]; then prefix=$(dirname "$here"); else prefix=$HOME/.local; fi
fi
if ((ask)) && ! { [[ -t 0 ]] || [[ -n ${LCS_ANSWERS_FROM_STDIN:-} ]]; }; then ask=0; fi
yes_no() {
    local reply=''
    read -r -p "$1 (yes/no) [no]: " reply || true
    case ${reply,,} in y | yes | o | oui | s | si | sí | sim | j | ja) echo yes ;; *) echo no ;; esac
}

root=${DESTDIR:-}
data=$prefix/share/$app
manifest=$root$data/manifest.txt
tools=$root$data
[[ -f $tools/shortcuts.py ]] || tools=$here
[[ -f $manifest ]] || die "no installation found in $prefix (a package is removed with the package manager)"
config_dir=${XDG_CONFIG_HOME:-$HOME/.config}
state_dir=${XDG_STATE_HOME:-$HOME/.local/state}/$app
autostart=$config_dir/autostart/$app_id.desktop
captures=$(sed -nE 's/^ *"directory": *"([^"]+)".*/\1/p' "$config_dir/$app/config.json" 2>/dev/null || true)
sudo=(); [[ -w $root$data ]] || sudo=(sudo)
system=0
if [[ -z $root ]] && "$tools/system-integration.sh" status | grep -qE 'present|logs '; then system=1; fi

if ! ((dry)) && ((ask)); then
    [[ $(yes_no "Remove Linux Capture Studio from $prefix?") == yes ]] || { echo "Nothing was changed."; exit 1; }
    [[ -n $config || ! -d $config_dir/$app ]] || config=$(yes_no "Also delete the settings and the capture history?")
    [[ -n $logs || ! -d /var/log/$app || $system == 0 ]] || logs=$(yes_no "Also delete the log files in /var/log/$app?")
fi

removed=0 kept=() privilege=()
remove() { # PATH...
    local path
    for path in "$@"; do
        [[ -e $path || -L $path ]] || continue
        removed=$((removed + 1))
        if ((dry)); then echo "would remove $path"; continue; fi
        "${privilege[@]}" rm -rf -- "$path"
    done
}

flags=(); ((dry)) && flags=(--dry-run)
if [[ -z $root ]]; then
    python3 "$tools/shortcuts.py" remove "${flags[@]}" || echo "uninstall: some shortcuts remain; check the keyboard settings" >&2
    [[ -f $autostart ]] && grep -q "$app" "$autostart" && remove "$autostart"
    if ((system)); then
        [[ $logs == yes ]] && flags+=(--purge-logs)
        if ((dry)); then
            "$tools/system-integration.sh" remove "${flags[@]}"
        else
            echo "uninstall: sudo is needed to remove the files below /etc"
            sudo "$tools/system-integration.sh" remove "${flags[@]}" || kept+=("the system integration: run sudo $tools/system-integration.sh remove")
        fi
        [[ $logs == yes || ! -d /var/log/$app ]] || kept+=("log files in /var/log/$app")
    fi
fi

# Read everything first: the manifest and the tools are on the list themselves.
mapfile -t files <"$manifest"
privilege=("${sudo[@]}")
for file in "${files[@]}"; do
    [[ $file == "$prefix"/* && $file != *..* ]] || { echo "uninstall: ignored unexpected path $file" >&2; continue; }
    [[ -d $root$file && ! -L $root$file ]] && continue # The manifest lists files only.
    remove "$root$file"
done
privilege=()
if ! ((dry)); then
    "${sudo[@]}" rmdir --ignore-fail-on-non-empty "$root$data/system" "$root$data" "$root$prefix/share/licenses/$app" 2>/dev/null || true
    command -v update-desktop-database >/dev/null && "${sudo[@]}" update-desktop-database -q "$prefix/share/applications" 2>/dev/null || true
fi
if [[ -z $root ]]; then
    if [[ $config == yes ]]; then
        remove "$config_dir/$app" "$state_dir"
    elif [[ -d $config_dir/$app ]]; then
        kept+=("settings in $config_dir/$app")
    fi
fi

echo
((dry)) && echo "Dry run: nothing was changed. $removed items would be removed." || echo "Removed $removed items."
kept+=("all captures${captures:+ in $(paste -sd ',' <<<"$captures" | sed 's/,/, /g')}")
printf 'Kept: %s\n' "${kept[@]}"

#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# System-wide log file and AppArmor profile. This is the only part that needs root.
#
# Usage: system-integration.sh install|remove|status [options]
#   --log                 log file /var/log/linux-capture-studio/application.log + logrotate
#   --apparmor            confine the program with AppArmor
#   --mode enforce|complain   complain only reports violations (default: enforce)
#   --executable PATH     program to confine (default: /usr/bin/linux-capture-studio)
#   --library-dir DIR     additional directory with libraries of the program
#   --purge-logs          with remove: also delete the log files
#   --dry-run             show the changes only
# Without --log and --apparmor, both apply. DESTDIR stages the files for packages.
set -euo pipefail

app=linux-capture-studio
here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
templates=$here/system
[[ -d $templates ]] || templates=$here/../packaging/system
root=${DESTDIR:-}
log_dir=/var/log/$app
rsyslog=/etc/rsyslog.d/30-$app.conf
syslog_ng=/etc/syslog-ng/conf.d/30-$app.conf
rotate=/etc/logrotate.d/$app
profile=/etc/apparmor.d/$app

usage() { sed -n '4,16s/^# \{0,1\}//p' "$0"; }
die() { echo "system: error: $*" >&2; exit 1; }
say() { echo "system: $*"; }

command=${1:-}
case $command in
    install | remove | status) shift ;;
    -h | --help) usage; exit 0 ;;
    *) usage >&2; exit 64 ;;
esac
log=0 apparmor=0 mode=enforce executable=/usr/bin/$app library='' purge=0 dry=0
while (($#)); do
    case $1 in
        --log) log=1 ;;
        --apparmor) apparmor=1 ;;
        --mode) mode=${2:?}; shift ;;
        --executable) executable=${2:?}; shift ;;
        --library-dir) library=${2:?}; shift ;;
        --purge-logs) purge=1 ;;
        --dry-run) dry=1 ;;
        *) die "unknown option $1" ;;
    esac
    shift
done
((log || apparmor)) || { log=1; apparmor=1; }
[[ $mode == enforce || $mode == complain ]] || die "--mode is enforce or complain"
# These values end up in configuration files that root programs read.
for path in "$executable" ${library:+"$library"}; do
    [[ $path =~ ^/[A-Za-z0-9/._+@-]+$ ]] || die "unsupported characters in path: $path"
done

if [[ $command == status ]]; then
    for file in "$rsyslog" "$syslog_ng" "$rotate" "$profile"; do
        if [[ -e $root$file ]]; then say "present  $file"; else say "absent   $file"; fi
    done
    [[ -d $root$log_dir ]] && say "logs     $log_dir"
    exit 0
fi
((dry)) || [[ -n $root ]] || ((EUID == 0)) || die "$command needs root; run it with sudo"

run() { if ((dry)); then say "would run: $*"; else "$@"; fi; }
put() { # DESTINATION, content on stdin
    local content; content=$(cat)
    if ((dry)); then say "would write $1"; return; fi
    install -d "$(dirname "$root$1")"
    printf '%s\n' "$content" >"$root$1.new"
    chmod 0644 "$root$1.new"
    mv "$root$1.new" "$root$1"
    say "wrote $1"
}
drop() {
    [[ -e $root$1 ]] || return 0
    if ((dry)); then say "would remove $1"; else rm -f "$root$1"; say "removed $1"; fi
}
live() { [[ -z $root ]]; }
restart() { # SERVICE
    if command -v systemctl >/dev/null && systemctl is-active -q "$1"; then
        run systemctl restart "$1"
    elif command -v rc-service >/dev/null && rc-service -q "$1" status >/dev/null 2>&1; then
        run rc-service "$1" restart
    fi
}
apparmor_on() { [[ -r /sys/module/apparmor/parameters/enabled && $(</sys/module/apparmor/parameters/enabled) == Y ]]; }

install_log() {
    local owner=root group=root source
    if getent group adm >/dev/null; then group=adm; fi
    # Debian and Ubuntu may run rsyslogd as "syslog", which then has to own the file.
    # shellcheck disable=SC2016 # A literal dollar sign.
    if grep -qs '^\$PrivDropToUser[[:space:]]*syslog' /etc/rsyslog.conf; then owner=syslog; fi
    if command -v rsyslogd >/dev/null || [[ -n $root ]]; then
        put "$rsyslog" <"$templates/rsyslog.conf"
    elif [[ -r /etc/syslog-ng/syslog-ng.conf ]]; then
        source=$(sed -nE 's/^[[:space:]]*source[[:space:]]+([A-Za-z0-9_]+).*/\1/p' /etc/syslog-ng/syslog-ng.conf | head -n1)
        sed "s/@SOURCE@/${source:-s_src}/" "$templates/syslog-ng.conf" | put "$syslog_ng"
        grep -qs 'conf\.d' /etc/syslog-ng/syslog-ng.conf ||
            say "add this line to /etc/syslog-ng/syslog-ng.conf: @include \"/etc/syslog-ng/conf.d/*.conf\""
    else
        say "neither rsyslog nor syslog-ng is installed: nothing can write $log_dir."
        say "The messages are in the journal: journalctl -t $app"
        say "For a file, install rsyslog and logrotate, then run this command again."
        return 0
    fi
    sed "s/@LOG_USER@/$owner/g; s/@LOG_GROUP@/$group/g; s#@RELOAD@#/usr/bin/pkill -HUP -x 'rsyslogd|syslog-ng' || true#" \
        "$templates/logrotate.conf" | put "$rotate"
    if ((dry)); then
        say "would create $log_dir ($owner:$group, 0750)"
    elif [[ -n $root ]]; then
        install -d -m 0750 "$root$log_dir"
    else
        install -d -m 0750 -o "$owner" -g "$group" "$log_dir"
        if command -v restorecon >/dev/null; then restorecon -R "$log_dir" "$rotate" || true; fi
        if command -v rsyslogd >/dev/null; then
            rsyslogd -N1 >/dev/null 2>&1 || { rm -f "$rsyslog"; die "rsyslog rejects its configuration; the rule was removed again"; }
        fi
        command -v logrotate >/dev/null || say "logrotate is not installed; the log would grow without limit"
    fi
    if live; then restart rsyslog; restart syslog-ng; fi
}

install_apparmor() {
    if live && ! apparmor_on; then
        say "the kernel does not use AppArmor (Fedora and RHEL use SELinux instead); no profile installed"
        return 0
    fi
    local flags='' extra=''
    [[ $mode == complain ]] && flags='flags=(complain) '
    [[ -n $library ]] && extra="  $library/{,**} mr,"
    sed -e "s#@EXECUTABLE@ {#$executable $flags{#; s#@EXECUTABLE@#$executable#g" "$templates/apparmor.profile" |
        awk -v extra="$extra" '{ print } /# --- Program and libraries/ && extra { print extra }' | put "$profile"
    if live && ! ((dry)); then
        if ! apparmor_parser -r -W "$profile"; then
            rm -f "$profile"
            die "this AppArmor version rejects the profile; it was removed again"
        fi
        say "AppArmor profile loaded ($mode); restart the program to confine it"
    fi
}

if [[ $command == install ]]; then
    ((log)) && install_log
    ((apparmor)) && install_apparmor
    exit 0
fi

if ((log)); then
    drop "$rsyslog"; drop "$syslog_ng"; drop "$rotate"
    if live; then restart rsyslog; restart syslog-ng; fi
    if [[ -d $root$log_dir ]]; then
        if ((purge)); then run rm -rf -- "$root$log_dir"; else say "kept the log files in $log_dir"; fi
    fi
fi
if ((apparmor)) && [[ -e $root$profile ]]; then
    if live && command -v apparmor_parser >/dev/null; then run apparmor_parser -R "$profile" || true; fi
    drop "$profile"
fi
exit 0

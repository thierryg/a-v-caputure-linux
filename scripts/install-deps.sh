#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Installs what is needed to build, test, document, and package the project.
# Package names follow the detected distribution and release.
#
# Usage: install-deps.sh [OPTION...]
#   --check           Report only; exit 0 if every mandatory dependency is present.
#   --dry-run         Print the installation command without running it.
#   --yes             Do not ask for confirmation (for CI).
#   --groups LIST     Comma-separated subset of build,runtime,test,dev,docs,package
#                     (default: all). "build" is mandatory, the rest is optional.
#   --quiet           Print nothing if everything is present.
#
# Nothing is installed without confirmation. When nothing is missing, the script
# only runs quick local probes, so other targets can depend on it.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
mode=install assume_yes=0 quiet=0 groups=build,runtime,test,dev,docs,package
while (($#)); do
    case $1 in
    --check) mode=check ;;
    --dry-run) mode=dry-run ;;
    --yes | -y) assume_yes=1 ;;
    --quiet) quiet=1 ;;
    --groups) groups=${2:?--groups needs a value}; shift ;;
    --help | -h) sed -n '3,17s/^# \{0,1\}//p' "$0"; exit 0 ;;
    *) echo "install-deps: unknown option '$1'" >&2; exit 64 ;;
    esac
    shift
done

# --- Distribution -----------------------------------------------------------
os_release=${LCS_OS_RELEASE:-/etc/os-release} # Overridable for tests.
[[ -r $os_release ]] || os_release=/usr/lib/os-release
os_value() { sed -n "s/^$1=//p" "$os_release" 2>/dev/null | head -n1 | tr -d "\"'"; }
id=$(os_value ID) like=$(os_value ID_LIKE) version=$(os_value VERSION_ID) codename=$(os_value VERSION_CODENAME)
pretty=$(os_value PRETTY_NAME)
family=unknown
for name in $id $like; do
    case $name in
    debian | ubuntu | linuxmint | pop | elementary | zorin | kali | neon | devuan | raspbian) family=debian ;;
    fedora | rhel | centos | rocky | almalinux | ol | amzn | nobara) family=redhat ;;
    suse | opensuse* | sles | sled) family=suse ;;
    arch | archarm | manjaro | endeavouros | garuda | cachyos) family=arch ;;
    gentoo | funtoo | calculate) family=gentoo ;;
    alpine | postmarketos) family=alpine ;;
    void) family=void ;;
    mageia | openmandriva) family=mageia ;;
    esac
    [[ $family != unknown ]] && break
done

# --- Requirements -------------------------------------------------------------
# GROUP | PROBE | debian | redhat | suse | arch | gentoo | alpine | void | mageia
# PROBE: cmd:PROGRAM, any:PROGRAM,PROGRAM, pc:MODULE, qt:COMPONENT, py:MODULE, lib:SONAME-PREFIX
# In a package cell, "a~b" lists alternatives (the first one the release offers is used),
# "+" joins several packages, and "-" means that the distribution does not package it.
requirements() {
    cat <<'TABLE'
build|cmd:cmake|cmake|cmake|cmake|cmake|dev-build/cmake|cmake|cmake|cmake
build|cmd:ninja|ninja-build|ninja-build|ninja|ninja|dev-build/ninja|samurai|ninja|ninja
build|cmd:make|make|make|make|make|dev-build/make|make|make|make
build|cxx20|g++|gcc-c++|gcc-c++|gcc|sys-devel/gcc|g++|gcc|gcc-c++
build|any:pkg-config,pkgconf|pkg-config|pkgconf-pkg-config|pkgconf-pkg-config~pkg-config|pkgconf|virtual/pkgconfig|pkgconf|pkg-config|pkgconf
build|qt:Core|qt6-base-dev|qt6-qtbase-devel|qt6-base-devel|qt6-base|dev-qt/qtbase[dbus,gui,widgets,X,wayland]|qt6-qtbase-dev|qt6-base-devel|lib64qt6base6-devel~qtbase6-common-devel
build|qt:LinguistTools|qt6-tools-dev+qt6-tools-dev-tools+qt6-l10n-tools|qt6-qttools-devel+qt6-linguist|qt6-tools-devel+qt6-linguist-devel~qt6-tools-linguist|qt6-tools|dev-qt/qttools[linguist]|qt6-qttools-dev|qt6-tools-devel|qttools6
build|pc:gl|libgl-dev~libgl1-mesa-dev|mesa-libGL-devel|Mesa-libGL-devel|libglvnd|media-libs/libglvnd|mesa-dev|libglvnd-devel|lib64mesagl-devel
build|pc:xcb-randr|libxcb1-dev+libxcb-shm0-dev+libxcb-randr0-dev+libxcb-composite0-dev+libxcb-xfixes0-dev|libxcb-devel|libxcb-devel|libxcb|x11-libs/libxcb|libxcb-dev|libxcb-devel|lib64xcb-devel
build|pc:xcb-keysyms|libxcb-keysyms1-dev|xcb-util-keysyms-devel|xcb-util-keysyms-devel|xcb-util-keysyms|x11-libs/xcb-util-keysyms|xcb-util-keysyms-dev|xcb-util-keysyms-devel|lib64xcb-util-keysyms-devel
build|pc:xproto|x11proto-dev|xorg-x11-proto-devel|xorgproto-devel|xorgproto|x11-base/xorg-proto|xorgproto|xorgproto|x11-proto-devel
build|pc:libavformat|libavcodec-dev+libavformat-dev+libavutil-dev|libavcodec-free-devel~ffmpeg-free-devel~ffmpeg-devel+libavformat-free-devel~ffmpeg-free-devel~ffmpeg-devel|ffmpeg-7-libavformat-devel~ffmpeg-6-libavformat-devel~ffmpeg-4-libavformat-devel~ffmpeg-devel+ffmpeg-7-libavcodec-devel~ffmpeg-6-libavcodec-devel~ffmpeg-4-libavcodec-devel~ffmpeg-devel|ffmpeg|media-video/ffmpeg|ffmpeg-dev|ffmpeg-devel|lib64ffmpeg-devel
build|pc:libswscale|libswscale-dev|libswscale-free-devel~ffmpeg-free-devel~ffmpeg-devel|ffmpeg-7-libswscale-devel~ffmpeg-6-libswscale-devel~ffmpeg-4-libswscale-devel~ffmpeg-devel|ffmpeg|media-video/ffmpeg|ffmpeg-dev|ffmpeg-devel|lib64ffmpeg-devel
build|pc:libswresample|libswresample-dev|libswresample-free-devel~ffmpeg-free-devel~ffmpeg-devel|ffmpeg-7-libswresample-devel~ffmpeg-6-libswresample-devel~ffmpeg-4-libswresample-devel~ffmpeg-devel|ffmpeg|media-video/ffmpeg|ffmpeg-dev|ffmpeg-devel|lib64ffmpeg-devel
build|pc:libpulse|libpulse-dev|pulseaudio-libs-devel|libpulse-devel|libpulse|media-libs/libpulse|pulseaudio-dev|pulseaudio-devel|lib64pulseaudio-devel
build|pc:alsa|libasound2-dev|alsa-lib-devel|alsa-devel|alsa-lib|media-libs/alsa-lib|alsa-lib-dev|alsa-lib-devel|lib64alsa2-devel
build|pc:jack|libjack-jackd2-dev|pipewire-jack-audio-connection-kit-devel~jack-audio-connection-kit-devel|libjack-devel~pipewire-libjack-0_3-devel|jack2|virtual/jack|jack-dev|jack-devel|lib64jack-devel
build|pc:libpng|libpng-dev|libpng-devel|libpng16-compat-devel+libpng16-devel|libpng|media-libs/libpng|libpng-dev|libpng-devel|lib64png-devel
build|pc:libjpeg|libjpeg-dev|libjpeg-turbo-devel|libjpeg8-devel|libjpeg-turbo|media-libs/libjpeg-turbo|libjpeg-turbo-dev|libjpeg-turbo-devel|lib64jpeg-devel
build|pc:libtiff-4|libtiff-dev|libtiff-devel|libtiff-devel|libtiff|media-libs/tiff|tiff-dev|tiff-devel|lib64tiff-devel
build|pc:zlib|zlib1g-dev|zlib-devel~zlib-ng-compat-devel|zlib-devel~zlib-ng-compat-devel|zlib|sys-libs/zlib|zlib-dev|zlib-devel|lib64zlib-devel
build|pc:libpipewire-0.3|libpipewire-0.3-dev|pipewire-devel|pipewire-devel|libpipewire~pipewire|media-video/pipewire|pipewire-dev|pipewire-devel|lib64pipewire-devel
build|pc:wayland-client|libwayland-dev|wayland-devel|wayland-devel|wayland|dev-libs/wayland|wayland-dev|wayland-devel|lib64wayland-devel
build|cmd:wayland-scanner|libwayland-bin~libwayland-dev|wayland-devel|wayland-devel|wayland|dev-util/wayland-scanner|wayland-dev|wayland-devel|wayland-tools
build|pc:libwebp|libwebp-dev|libwebp-devel|libwebp-devel|libwebp|media-libs/libwebp|libwebp-dev|libwebp-devel|lib64webp-devel
build|pc:libavif|libavif-dev|libavif-devel|libavif-devel|libavif|media-libs/libavif|libavif-dev|libavif-devel|lib64avif-devel
runtime|qtplugin:wayland|qt6-wayland|qt6-qtwayland|qt6-wayland|qt6-wayland|dev-qt/qtwayland|qt6-qtwayland|qt6-wayland|qtwayland6
runtime|cmd:pipewire|pipewire|pipewire|pipewire|pipewire|media-video/pipewire|pipewire|pipewire|pipewire
test|gtest|libgtest-dev|gtest-devel|gtest~googletest-devel|gtest|dev-cpp/gtest|gtest-dev|gtest-devel|lib64gtest-devel
test|cmd:ffprobe|ffmpeg|ffmpeg-free~ffmpeg|ffmpeg-7~ffmpeg-6~ffmpeg-4~ffmpeg|ffmpeg|media-video/ffmpeg|ffmpeg|ffmpeg|ffmpeg
test|cmd:Xvfb|xvfb|xorg-x11-server-Xvfb|xorg-x11-server-Xvfb~xorg-x11-server-extra|xorg-server-xvfb|x11-base/xorg-server[xvfb]|xvfb|xorg-server-xvfb|x11-server-xvfb
test|cmd:openbox|openbox|openbox|openbox|openbox|x11-wm/openbox|openbox|openbox|openbox
test|cmd:sway|sway|sway|sway|sway|gui-wm/sway|sway|sway|sway
test|lib:xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|gui-libs/xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|xdg-desktop-portal-wlr|xdg-desktop-portal-wlr
test|cmd:grim|grim|grim|grim|grim|gui-apps/grim|grim|grim|grim
test|cmd:pw-play|pipewire-bin|pipewire-utils|pipewire-tools|pipewire-audio|media-video/pipewire|pipewire-tools|pipewire|pipewire-utils
test|cmd:jackd|jackd2|-|-|jack2|media-sound/jack2|-|-|-
test|cmd:jack_lsp|jack-example-tools~jackd2|-|-|jack-example-tools~jack2|media-sound/jack-example-tools|-|-|-
test|cmd:wireplumber|wireplumber|wireplumber|wireplumber|wireplumber|media-video/wireplumber|wireplumber|wireplumber|wireplumber
test|any:pulseaudio,pipewire-pulse|pulseaudio|pulseaudio~pipewire-pulseaudio|pulseaudio~pipewire-pulseaudio|pipewire-pulse|media-libs/libpulse|pulseaudio|pulseaudio|pulseaudio
test|cmd:pactl|pulseaudio-utils|pulseaudio-utils|pulseaudio-utils|libpulse|media-libs/libpulse|pulseaudio-utils|pulseaudio-utils|pulseaudio-client-config
test|cmd:dbus-daemon|dbus~dbus-daemon|dbus-daemon|dbus-1~dbus-1-daemon|dbus|sys-apps/dbus|dbus|dbus|dbus
test|cmd:xdotool|xdotool|xdotool|xdotool|xdotool|x11-misc/xdotool|xdotool|xdotool|xdotool
test|cmd:xprop|x11-utils|xprop~xorg-x11-utils|xprop|xorg-xprop|x11-apps/xprop|xprop|xprop|xprop
test|cmd:xsetroot|x11-xserver-utils|xsetroot~xorg-x11-server-utils|xsetroot|xorg-xsetroot|x11-apps/xsetroot|xsetroot|xsetroot|xsetroot
test|py:gi|python3-gi|python3-gobject|python3-gobject|python-gobject|dev-python/pygobject|py3-gobject3|python3-gobject|python3-gobject3.0
dev|cmd:gdb|gdb|gdb|gdb|gdb|dev-debug/gdb|gdb|gdb|gdb
dev|cmd:valgrind|valgrind|valgrind|valgrind|valgrind|dev-debug/valgrind|valgrind|valgrind|valgrind
dev|cmd:clang-format|clang-format|clang-tools-extra|clang-tools~clang|clang|llvm-core/clang|clang-extra-tools|clang-tools-extra|clang
dev|cmd:clang-tidy|clang-tidy|clang-tools-extra|clang-tools~clang|clang|llvm-core/clang|clang-extra-tools|clang-tools-extra|clang
dev|cmd:cppcheck|cppcheck|cppcheck|cppcheck|cppcheck|dev-util/cppcheck|cppcheck|cppcheck|cppcheck
dev|cmd:shellcheck|shellcheck|ShellCheck|ShellCheck|shellcheck|dev-util/shellcheck-bin~dev-util/shellcheck|shellcheck|shellcheck|shellcheck
dev|cmd:lcov|lcov|lcov|lcov|lcov|dev-util/lcov|lcov|lcov|lcov
docs|cmd:pandoc|pandoc|pandoc-cli~pandoc|pandoc-cli~pandoc|pandoc-cli|app-text/pandoc-bin~app-text/pandoc-cli|pandoc-cli~pandoc|pandoc|pandoc
docs|any:weasyprint,weasyprint-3|weasyprint~python3-weasyprint|weasyprint~python3-weasyprint|python3-weasyprint~python311-weasyprint~python313-weasyprint|python-weasyprint|dev-python/weasyprint|weasyprint|python3-weasyprint|python3-weasyprint
docs|cmd:npm|npm|nodejs-npm~npm|npm-default~npm|npm|net-libs/nodejs|npm|nodejs|npm~nodejs
package|cmd:desktop-file-validate|desktop-file-utils|desktop-file-utils|desktop-file-utils|desktop-file-utils|dev-util/desktop-file-utils|desktop-file-utils|desktop-file-utils|desktop-file-utils
package|native|build-essential+debhelper+fakeroot+file|rpm-build|rpm-build|base-devel|-|abuild|-|rpm-build
TABLE
}

sysroot=${LCS_SYSROOT:-}
libdirs=(/usr/lib/*-linux-gnu* /usr/lib64 /usr/lib)
if [[ -n $sysroot ]]; then
    # An unpacked sysroot counts as installed (see scripts/bootstrap-sysroot.sh).
    PKG_CONFIG_PATH=$(printf '%s:' "$sysroot"/usr/lib/*/pkgconfig)${PKG_CONFIG_PATH:-}
    export PKG_CONFIG_PATH
    PATH=$PATH:$sysroot/usr/bin:$sysroot/usr/sbin
    libdirs+=("$sysroot"/usr/lib/*-linux-gnu*)
fi
in_libdirs() { # RELATIVE-GLOB
    local dir
    for dir in "${libdirs[@]}"; do compgen -G "$dir/$1" >/dev/null && return 0; done
    return 1
}
present() { # PROBE
    local value=${1#*:} program
    case $1 in
    cmd:*) command -v "$value" >/dev/null || compgen -G "${sysroot:-/nonexistent}/usr/bin/$value-[0-9]*" >/dev/null ||
        compgen -G "/usr/bin/$value-[0-9]*" >/dev/null ;;
    cxx20) # GCC 10 or later under any name (cmake/SelectCompiler.cmake uses the newest).
        for program in "${CXX:-g++}" $(compgen -c g++- | grep -xE 'g\+\+-[0-9]+'); do
            if (($("$program" -dumpversion 2>/dev/null | cut -d. -f1 || echo 0) >= 10)); then return 0; fi
        done
        compgen -G "${sysroot:-/nonexistent}/usr/bin/g++-[0-9]*" >/dev/null ;;
    any:*) for program in ${value//,/ }; do command -v "$program" >/dev/null && return 0; done; return 1 ;;
    pc:*) (command -v pkg-config || command -v pkgconf) >/dev/null && "$(command -v pkg-config || command -v pkgconf)" --exists "$value" 2>/dev/null ;;
    qt:*) in_libdirs "cmake/Qt6$value/Qt6${value}Config.cmake" ;;
    qtplugin:*) in_libdirs "qt6/plugins/platforms/*$value*" ;;
    py:*) /usr/bin/python3 -c "import $value" 2>/dev/null ;;
    lib:*) compgen -G "{,$sysroot}/usr/lib*/$value" >/dev/null || [[ -e $sysroot/usr/libexec/$value || -e /usr/libexec/$value || -e /usr/lib/$value ]] ;;
    gtest) in_libdirs "cmake/GTest/GTestConfig.cmake" ;;
    native) case $family in
        debian) { dpkg-query -W -f "\${Status}" build-essential | grep -q "ok installed" && command -v dh && command -v fakeroot && command -v file; } >/dev/null ;;
        redhat | suse | mageia) command -v rpmbuild >/dev/null ;;
        arch) { command -v makepkg && command -v fakeroot; } >/dev/null ;;
        alpine) command -v abuild >/dev/null ;;
        *) true ;;
        esac ;;
    esac
}

# --- Package manager ------------------------------------------------------------
# Command substitutions instead of "| grep -q": with pipefail, grep closing the pipe
# early would make a successful query look like a failure.
available() { # PACKAGE
    case $family in
    debian) [[ -n $(apt-cache show --no-all-versions "$1" 2>/dev/null) ]] ;;
    redhat) "$dnf" -q list "$1" >/dev/null 2>&1 ;;
    suse) [[ $(zypper -n -q search -x "$1" 2>/dev/null) == *'|'* ]] ;;
    arch) pacman -Si "$1" >/dev/null 2>&1 || pacman -Sg "$1" >/dev/null 2>&1 ;;
    alpine) [[ -n $(apk search -xq "$1") ]] ;;
    void) xbps-query -R "$1" >/dev/null 2>&1 ;;
    mageia) urpmq "$1" >/dev/null 2>&1 || dnf -q list "$1" >/dev/null 2>&1 ;;
    gentoo) [[ -d $(portageq get_repo_path / gentoo 2>/dev/null)/${1%%[*} ]] ;;
    *) false ;;
    esac
}
dnf=$(command -v dnf5 || command -v dnf || command -v yum || true)
declare -a install_command prepare_commands=()
case $family in
debian) install_command=(apt-get install --no-install-recommends)
    # Always: with old package lists, the mirrors answer 404 for replaced versions.
    prepare_commands+=("apt-get update")
    if [[ $id == debian && $version == 11 ]]; then
        install_command+=(-t bullseye-backports)
        grep -qrs bullseye-backports /etc/apt/ || prepare_commands+=(
            "sh -c 'echo deb http://archive.debian.org/debian bullseye-backports main > /etc/apt/sources.list.d/bullseye-backports.list'"
            "apt-get update")
    fi ;;
redhat) install_command=("${dnf##*/}" install)
    if [[ $id != fedora && $id != nobara && -n $dnf ]]; then
        # Qt 6 and FFmpeg come from EPEL, their -devel dependencies from CRB.
        major=${version%%.*}
        rpm -q epel-release >/dev/null 2>&1 || prepare_commands+=("${dnf##*/} -y install https://dl.fedoraproject.org/pub/epel/epel-release-latest-$major.noarch.rpm")
        grep -iqE '^(crb|powertools|codeready)' <<<"$("$dnf" -q repolist --enabled 2>/dev/null)" || prepare_commands+=(
            "sh -c '${dnf##*/} config-manager --set-enabled crb || /usr/bin/crb enable'")
    fi ;;
suse) install_command=(zypper install --no-recommends) ;;
arch) install_command=(pacman -S --needed)
    [[ -n $(ls /var/lib/pacman/sync/ 2>/dev/null) ]] || prepare_commands+=("pacman -Sy") ;;
gentoo) install_command=(emerge --ask=n --noreplace) ;;
alpine) install_command=(apk add) ;;
void) install_command=(xbps-install -S) ;;
mageia) install_command=(urpmi) ;;
esac
if ((assume_yes)); then
    case $family in
    debian | redhat) install_command+=(-y) ;;
    suse) install_command=(zypper --non-interactive install --no-recommends) ;;
    arch) install_command+=(--noconfirm) ;;
    void) install_command+=(-y) ;;
    mageia) install_command+=(--auto) ;;
    esac
fi

# --- Evaluation --------------------------------------------------------------
column=0 index=3
for name in debian redhat suse arch gentoo alpine void mageia; do
    [[ $name == "$family" ]] && column=$index
    index=$((index + 1))
done
missing_mandatory=() missing_optional=() cells_mandatory=() cells_optional=()
collect() {
    local row fields
    missing_mandatory=() missing_optional=() cells_mandatory=() cells_optional=()
    while IFS= read -r row; do
        IFS='|' read -ra fields <<<"$row"
        [[ ,$groups, == *",${fields[0]},"* ]] || continue
        present "${fields[1]}" && continue
        if [[ ${fields[0]} == build ]]; then
            missing_mandatory+=("${fields[1]}") cells_mandatory+=("${fields[column - 1]}")
        else
            missing_optional+=("${fields[1]}") cells_optional+=("${fields[column - 1]}")
        fi
    done < <(requirements)
}
collect

total=$((${#missing_mandatory[@]} + ${#missing_optional[@]}))
if ((total == 0)); then
    ((quiet)) || echo "deps: every dependency is present (${pretty:-unknown system})."
    exit 0
fi

# A refusal of optional tools is remembered until the list of missing tools changes.
decline_file=$root/build/.deps-declined
fingerprint=$(printf '%s\n' "$family" "${missing_optional[@]}" | cksum)
if ((${#missing_mandatory[@]} == 0)) && [[ $mode == install && -r $decline_file && $(<"$decline_file") == "$fingerprint" ]]; then
    ((quiet)) || echo "deps: build dependencies are present; optional tools were declined (remove $decline_file to be asked again)."
    exit 0
fi

echo "deps: ${pretty:-unknown system} — family: $family, release: ${version:-rolling}${codename:+ ($codename)}, architecture: $(uname -m)"
((${#missing_mandatory[@]})) && echo "  missing, required to build: ${missing_mandatory[*]}"
((${#missing_optional[@]})) && echo "  missing, optional (runtime, tests, tools, documentation): ${missing_optional[*]}"

if [[ $mode == check ]]; then
    ((${#missing_mandatory[@]} == 0))
    exit
fi
if [[ $family == unknown ]]; then
    echo "deps: this distribution is not recognized; install the items above with its package manager." >&2
    ((${#missing_mandatory[@]} == 0))
    exit
fi

as_root=()
if ((EUID != 0)); then
    for tool in sudo doas run0; do
        command -v "$tool" >/dev/null && { as_root=("$tool"); break; }
    done
    if ((${#as_root[@]} == 0)) && [[ $mode == install ]]; then
        echo "deps: neither sudo nor doas is available; run this script as root." >&2
        exit 1
    fi
fi

if ((${#prepare_commands[@]})); then
    echo "  repository setup:"
    printf '    %s\n' "${prepare_commands[@]/#/${as_root[*]:+${as_root[*]} }}"
fi
if [[ $mode == install ]] && ((!assume_yes)); then
    if [[ ! -t 0 ]]; then
        echo "deps: no terminal to ask for confirmation; run 'make deps' or use --yes." >&2
        ((${#missing_mandatory[@]} == 0))
        exit
    fi
    read -rp "Install the missing packages with ${install_command[0]}? [y/N] " answer
    if [[ ! $answer =~ ^([yY]|[yY][eE][sS]|[oO]|[oO][uU][iI])$ ]]; then
        if ((${#missing_mandatory[@]})); then
            echo "deps: the build needs the packages listed as required." >&2
            exit 1
        fi
        mkdir -p "$root/build"
        printf '%s' "$fingerprint" >"$decline_file"
        echo "deps: continuing without the optional tools."
        exit 0
    fi
fi
if [[ $mode == install ]]; then
    for command in "${prepare_commands[@]}"; do
        eval "${as_root[*]} $command"
    done
fi

# Resolves alternatives against the repositories of this release.
packages=() unavailable=()
resolve() { # MANDATORY CELL...
    local mandatory=$1 cell part option found
    shift
    for cell in "$@"; do
        [[ $cell == - ]] && continue
        local -a parts options
        IFS=+ read -ra parts <<<"$cell"
        # Names such as "g++" and "gcc-c++" contain the separator.
        [[ $cell == *g++ || $cell == gcc-c++ ]] && parts=("$cell")
        # The default compiler of openSUSE Leap 15 is GCC 7.
        if [[ $cell == gcc-c++ && $family == suse ]] && ! grep -qi tumbleweed /etc/os-release; then
            parts=("gcc15-c++~gcc14-c++~gcc13-c++~gcc12-c++~gcc-c++")
        fi
        for part in "${parts[@]}"; do
            IFS='~' read -ra options <<<"$part"
            found=
            for option in "${options[@]}"; do
                if available "$option"; then found=$option; break; fi
            done
            if [[ -n $found ]]; then packages+=("$found"); else unavailable+=("$mandatory:${options[0]}"); fi
        done
    done
}
resolve required "${cells_mandatory[@]}"
resolve optional "${cells_optional[@]}"
mapfile -t packages < <(printf '%s\n' "${packages[@]}" | sort -u | sed '/^$/d')

if ((${#unavailable[@]})); then
    echo "  not offered by the repositories of this release: ${unavailable[*]}"
fi
if ((${#packages[@]})); then
    echo "  command: ${as_root[*]} ${install_command[*]} ${packages[*]}"
    if [[ $mode == install ]]; then
        if [[ $family == debian ]]; then
            # With --yes nobody answers the questions of packages such as tzdata.
            # sudo removes this variable from the environment, so env sets it behind sudo.
            frontend=${DEBIAN_FRONTEND:-readline}
            ((assume_yes)) && frontend=noninteractive
            install_command=(env "DEBIAN_FRONTEND=$frontend" "${install_command[@]}")
        fi
        "${as_root[@]}" "${install_command[@]}" "${packages[@]}"
        hash -r
    fi
fi
[[ $mode == dry-run ]] && { [[ ${unavailable[*]} != *required:* ]]; exit; }

collect
if ((${#missing_mandatory[@]})); then
    echo "deps: still missing: ${missing_mandatory[*]}" >&2
    echo "deps: this release (${pretty:-unknown}) does not provide everything the build needs;" >&2
    echo "deps: see docs/INSTALLATION.md for the Flatpak package, which works on every distribution." >&2
    exit 1
fi
echo "deps: ready to build."

#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Builds distribution packages from the working tree into dist/.
#
# Usage: package.sh [auto|source|deb|rpm|arch|gentoo|flatpak|snap]...
#   auto     the native format of this distribution (default)
#   gentoo   writes the source archive and an overlay; emerge does the build
set -euo pipefail
name=linux-capture-studio
root=$(cd "$(dirname "$0")/.." && pwd)
version=$(sed -nE 's/^ *VERSION ([0-9.]+)$/\1/p' "$root/CMakeLists.txt" | head -n 1)
dist=${DIST_DIR:-$root/dist}
work=$(mktemp -d "${TMPDIR:-/tmp}/lcs-package.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$dist"
archive=$dist/$name-$version.tar.gz
die() { echo "package: error: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null || die "$1 is not installed (try: make deps)"; }

native() {
    # shellcheck disable=SC1091
    case " $(. /etc/os-release; echo "$ID ${ID_LIKE:-}") " in
        *" debian "* | *" ubuntu "*) echo deb ;;
        *" fedora "* | *" rhel "* | *" suse "* | *" opensuse "* | *" mageia "*) echo rpm ;;
        *" arch "*) echo arch ;;
        *" gentoo "*) echo gentoo ;;
        *) die "no native format is known for this distribution; choose one: source deb rpm arch gentoo flatpak snap" ;;
    esac
}
source_archive() {
    [[ -f $work/$name-$version.tar.gz ]] && return
    tar -C "$root" --exclude=./.git --exclude='./build*' --exclude=./dist --exclude=./.deps --exclude=./.cache --exclude='.fuse_hidden*' --exclude=__pycache__ \
        --transform "s,^\.,$name-$version," --owner=0 --group=0 -czf "$work/$name-$version.tar.gz" .
    cp "$work/$name-$version.tar.gz" "$archive"
}
build_deb() {
    need dpkg-buildpackage; need dh
    mkdir "$work/deb"
    tar -C "$work/deb" -xzf "$archive"
    cp -r "$root/packaging/debian" "$work/deb/$name-$version/debian"
    (cd "$work/deb/$name-$version" && dpkg-buildpackage -b -us -uc)
    cp "$work/deb/"*.deb "$dist/"
}
build_rpm() {
    need rpmbuild
    mkdir -p "$work/rpm/SOURCES"
    cp "$archive" "$work/rpm/SOURCES/"
    rpmbuild -bb --define "_topdir $work/rpm" "$root/packaging/rpm/$name.spec"
    find "$work/rpm/RPMS" -name '*.rpm' -exec cp {} "$dist/" \;
}
build_arch() {
    need makepkg
    ((EUID != 0)) || die "makepkg refuses to run as root"
    mkdir "$work/arch"
    cp "$archive" "$root/packaging/arch/PKGBUILD" "$work/arch/"
    (cd "$work/arch" && PKGDEST=$dist makepkg --force)
}
build_gentoo() {
    rm -rf "$dist/gentoo-overlay"
    cp -r "$root/packaging/gentoo" "$dist/gentoo-overlay"
    echo "package: overlay in $dist/gentoo-overlay; copy $(basename "$archive") to DISTDIR and run 'ebuild ... manifest'"
}
build_flatpak() {
    # The current runtimes no longer contain appstream-compose, which flatpak-builder needs
    # before version 1.4. The builder from Flathub works on every distribution.
    local builder=(flatpak-builder) version_found directory
    version_found=$(flatpak-builder --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' || echo 0)
    if [[ $(printf '%s\n' 1.4 "$version_found" | sort -V | head -1) != 1.4 ]]; then
        flatpak info org.flatpak.Builder >/dev/null 2>&1 ||
            die "needs flatpak-builder 1.4 or later (found: $version_found); run: flatpak install --user flathub org.flatpak.Builder"
        builder=(flatpak run org.flatpak.Builder)
    fi
    # Not in /tmp, which the sandboxed builder cannot see.
    mkdir -p "${XDG_CACHE_HOME:-$HOME/.cache}"
    directory=$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/lcs-flatpak.XXXXXX")
    cp "$archive" "$root/packaging/flatpak/org.linuxcapture.Studio.yml" "$directory/"
    # Installs the runtime from Flathub for the current user if it is missing.
    (cd "$directory" && "${builder[@]}" --user --install-deps-from=flathub --disable-rofiles-fuse \
        --repo=repo build org.linuxcapture.Studio.yml &&
        flatpak build-bundle repo "$dist/org.linuxcapture.Studio-$version.flatpak" org.linuxcapture.Studio)
    rm -rf --one-file-system "$directory"
}
build_snap() {
    need snapcraft
    # Not in /tmp: snapcraft runs in a snap and shares the home directory with its container.
    local directory
    directory=$(mktemp -d "$HOME/lcs-snap.XXXXXX")
    cp "$archive" "$root/packaging/snap/snapcraft.yaml" \
        "$root/resources/icons/org.linuxcapture.Studio.svg" "$directory/"
    # snapcraft builds in LXD or Multipass; SNAPCRAFT_FLAGS can change that.
    # shellcheck disable=SC2086
    (cd "$directory" && snapcraft pack ${SNAPCRAFT_FLAGS:-}) && cp "$directory"/*.snap "$dist/"
    rm -rf --one-file-system "$directory"
    ls "$dist"/*.snap >/dev/null 2>&1 || die "snapcraft did not produce a package"
}
(($#)) || set -- auto
for format in "$@"; do
    [[ $format != auto ]] || format=$(native)
    source_archive
    case $format in
        source) ;;
        deb | rpm | arch | gentoo | flatpak | snap) "build_$format" ;;
        *) die "unknown format $format" ;;
    esac
done
echo "package: results in $dist"; ls -1 "$dist"

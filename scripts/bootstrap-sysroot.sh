#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Rootless development sysroot for Debian/Ubuntu hosts.
#
# Downloads the *-dev packages that are missing on the host from the configured
# APT repositories and unpacks them into a user-owned directory. Nothing is
# installed system-wide and no privileges are required. Use this only when
# `sudo apt install` is not an option; see docs/DEVELOPMENT.md.
#
# Usage: bootstrap-sysroot.sh [--with-test-servers] [SYSROOT]
set -euo pipefail

with_servers=0
if [[ "${1:-}" == "--with-test-servers" ]]; then with_servers=1; shift; fi
sysroot="${1:-${XDG_CACHE_HOME:-$HOME/.cache}/linux-capture-studio/sysroot}"

command -v apt-get >/dev/null || { echo "error: this script requires APT" >&2; exit 1; }

dev_packages=(libasound2-dev libjack-jackd2-dev qt6-base-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools
  libpipewire-0.3-dev libspa-0.2-dev libgtest-dev libgmock-dev libwebp-dev
  libavif-dev libxcb1-dev libxcb-shm0-dev libxcb-randr0-dev libxcb-composite0-dev
  libxcb-xfixes0-dev libxcb-keysyms1-dev libxcb-render0-dev libxcb-shape0-dev
  libxcb-util-dev libpng-dev libjpeg-dev libtiff-dev libpulse-dev
  libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev)
server_packages=(xvfb openbox sway grim xdg-desktop-portal-wlr wireplumber clang-format-14 gcovr)

sysroot="$(realpath -m "$sysroot")"
requested=("${dev_packages[@]}")
(( with_servers )) && requested+=("${server_packages[@]}")

# Resolve the dependency closure, then drop everything already installed.
mapfile -t closure < <(apt-get install --simulate --no-install-recommends "${requested[@]}" 2>/dev/null \
  | awk '/^Inst /{print $2}' | sort -u)
if (( ${#closure[@]} == 0 )); then echo "Every requested package is already installed."; exit 0; fi

mkdir -p "$sysroot/.debs"
echo "Unpacking ${#closure[@]} packages into $sysroot"
( cd "$sysroot/.debs" && apt-get download "${closure[@]}" )
for deb in "$sysroot"/.debs/*.deb; do dpkg-deb -x "$deb" "$sysroot"; done
rm -rf "$sysroot/.debs"

# Development symlinks whose runtime target lives on the host must be absolute,
# and pkg-config files must point inside the sysroot.
libdir="$sysroot/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)"
hostlib="/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)"
find "$libdir" -maxdepth 1 -type l | while read -r link; do
  target="$(readlink "$link")"
  if [[ ! -e "$link" && -e "$hostlib/$target" ]]; then ln -sfn "$hostlib/$target" "$link"; fi
done
find "$sysroot/usr" -name '*.pc' -exec sed -i "s|^prefix=/usr|prefix=$sysroot/usr|; s|=/usr/|=$sysroot/usr/|; s|\(-[IL]\)/usr/|\1$sysroot/usr/|g" {} +

# CMake package files verify that every library they reference exists. Link the
# ones that are provided by already-installed host packages.
{ grep -rhoE '\$\{_IMPORT_PREFIX\}/[^";) ]+' "$libdir/cmake" || true; } | sort -u \
  | while read -r ref; do
  rel="${ref#\$\{_IMPORT_PREFIX\}/}"
  if [[ ! -e "$sysroot/usr/$rel" && -e "/usr/$rel" ]]; then
    mkdir -p "$(dirname "$sysroot/usr/$rel")"
    ln -sfn "/usr/$rel" "$sysroot/usr/$rel"
  fi
done

# xcb extension headers use `#include "xcb.h"`, i.e. a sibling lookup.
if [[ -d "$sysroot/usr/include/xcb" ]]; then
  for header in /usr/include/xcb/*.h; do
    [[ -e "$sysroot/usr/include/xcb/${header##*/}" ]] || ln -s "$header" "$sysroot/usr/include/xcb/"
  done
fi
echo "Done. Configure with: cmake --preset release -DLCS_SYSROOT=$sysroot"

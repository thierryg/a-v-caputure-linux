# Installation

## From source, on any supported distribution

```sh
make            # installs missing dependencies after a question, then builds
make install    # installs for the current user in ~/.local
```

`make` starts with the target `deps`. It detects the distribution and its release, lists what is missing, and asks before it calls the package manager with `sudo`. Every other target depends on `deps`. For unattended builds, use `make DEPS_FLAGS=--yes`. To only look: `scripts/install-deps.sh --check`.

## Supported distributions

| Family | Examples | Package manager |
|---|---|---|
| Debian | Debian, Ubuntu, Linux Mint, Pop!_OS, Zorin, elementary OS, Kali | apt |
| Red Hat | Fedora, RHEL, AlmaLinux, Rocky Linux, CentOS Stream (with EPEL and CRB) | dnf |
| SUSE | openSUSE Tumbleweed and Leap | zypper |
| Arch | Arch Linux, Manjaro, EndeavourOS | pacman |
| Gentoo | Gentoo | emerge |
| Others | Alpine, Void, Mageia | apk, xbps, urpmi |

Which releases were actually built and tested is recorded in [Project status](../PROJECT_STATUS.md). The minimum is GCC 10, CMake 3.22, and Qt 6.2; older releases can use the Flatpak package.

## Installer

`make install` calls `scripts/install.sh`.

```mermaid
flowchart TD
  A[Check environment and dependencies] --> B{Interactive?}
  B -->|yes| C[Ask: language, tray icon at login, shortcuts, folders, /var/log, AppArmor]
  B -->|no| D[Use the options, leave the rest unchanged]
  C --> E[Show the plan]
  D --> E
  E --> F{Confirmed, or non-interactive?}
  F -->|no| Z[Nothing changed]
  F -->|yes| G[Copy files, write the manifest]
  G --> H[Remove files that only the old version had]
  H --> I[Settings, autostart, shortcuts without conflicts]
  I --> J{/var/log or AppArmor chosen?}
  J -->|yes| K[sudo system-integration.sh]
  J -->|no| L[Done]
  K --> L
```

Run it again to upgrade or to change an answer. Settings and captures are kept.

If other programs already use the keys, the installer offers three choices: add only the free keys (1, the default), use all keys and restore them on uninstall (2), or add none (3).

```sh
scripts/install.sh --non-interactive --language fr --tray --shortcuts skip
scripts/install.sh --prefix /usr/local --system-log --apparmor
scripts/install.sh --dry-run
```

## Packages

| Format | Distributions | Install | Remove |
|---|---|---|---|
| DEB | Debian, Ubuntu, Mint, and relatives | `sudo apt install ./NAME.deb` | `sudo apt remove linux-capture-studio` |
| RPM | Fedora, RHEL and relatives | `sudo dnf install ./NAME.rpm` | `sudo dnf remove linux-capture-studio` |
| RPM | openSUSE | `sudo zypper install --allow-unsigned-rpm ./NAME.rpm` | `sudo zypper remove linux-capture-studio` |
| Flatpak | Any | `flatpak install --user ./NAME.flatpak` | `flatpak uninstall --user org.linuxcapture.Studio` |
| Snap | Any with snapd | `sudo snap install --dangerous ./NAME.snap` | `sudo snap remove linux-capture-studio` |

A DEB or RPM package fits the release on which it was built, because it uses the libraries of that release. A package built on Ubuntu 24.04 also fits Linux Mint 22. RHEL needs the repositories EPEL, CRB, and RPM Fusion.

```sh
make package                         # native format of this distribution
make package FORMATS="deb flatpak"   # or: rpm, snap, arch, gentoo, source
sudo apt install ./dist/linux-capture-studio_1.0.0_amd64.deb
```

The Flatpak package needs flatpak-builder 1.4 or later. On older systems, install the builder from Flathub: `flatpak install --user flathub org.flatpak.Builder`.

The Snap package needs snapcraft, which builds in LXD or Multipass. `--dangerous` only means that the file does not come from the Snap Store. The snap may write to the visible folders of the home directory. Captures go to Pictures and Videos, so they stay when the snap is removed. Recording any sound, from a microphone or the system, needs a permission. Without it, a recording with sound is refused:

```sh
sudo snap connect linux-capture-studio:audio-record
```

`make test-packages` builds DEB and RPM packages in containers, installs each one in a fresh container, starts it, and removes it.

A package does not change system logging or AppArmor. The administrator can do that afterwards:

```sh
sudo /usr/share/linux-capture-studio/system-integration.sh install --log --apparmor
```

## Tests on many distributions

`scripts/test-distributions.sh` builds and tests the source tree in containers: `scripts/test-distributions.sh debian:13 fedora:43`.

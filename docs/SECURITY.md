# Security

## Principles

| Principle | Implementation |
|---|---|
| No capture without the user | Every capture starts from a click, a shortcut, or a command. Recordings always show an indicator |
| Consent on Wayland | The portal dialog is never bypassed, and no permission token is stored |
| No privileges | The program runs as the user; there is no setuid file and no daemon |
| Offline | No network code, no telemetry, no update check |
| No content in logs | The logger receives sizes, formats, and identifiers, never pixels or samples |
| Safe files | Temporary files with mode 0600 and `O_EXCL`, published atomically; names cannot leave the folder |
| No shell | No user input is passed to a shell |

A command such as `--capture desktop` works for every program of the same user, as X11 permits it to any client. On Wayland, the compositor remains in control.

## AppArmor

The optional profile `packaging/system/apparmor.profile` limits the damage of a flaw in a decoder, driver, or codec library.

| Allowed | Denied |
|---|---|
| Display, sound, GPU, session bus | Network over IPv4 and IPv6 |
| Visible folders of the home directory, removable media | Hidden folders except its own; `.ssh`, `.gnupg`, browser profiles, and keyrings explicitly |
| Its settings, state, and caches | Execution of other programs, except the "open file" helpers |

```sh
sudo system-integration.sh install --apparmor --mode complain   # report only
sudo system-integration.sh install --apparmor                   # enforce
sudo journalctl -k | grep 'apparmor="DENIED"' | grep linux-capture
```

Add local rules to `/etc/apparmor.d/local/linux-capture-studio`. AppArmor exists on Debian, Ubuntu, openSUSE, and others. Fedora and RHEL use SELinux, for which there is no profile yet; the Flatpak package is a sandbox on every distribution.

## Hardening of the binary

Stack protector, `_FORTIFY_SOURCE=2`, position-independent code. Tests run with AddressSanitizer, LeakSanitizer, UndefinedBehaviorSanitizer, and ThreadSanitizer.

## Reporting a problem

Report vulnerabilities privately to the maintainer, with the output of `linux-capture-studio --diagnostics`. Check the report before you send it: it contains names of monitors and sound devices, but no captured content.

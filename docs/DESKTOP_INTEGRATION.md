# Desktop integration

| Desktop | Permanent shortcuts are stored in | Tray |
|---|---|---|
| GNOME, Budgie | GSettings, custom keybindings | Needs an extension in GNOME |
| Cinnamon, MATE | GSettings / dconf, custom keybindings | Yes |
| KDE Plasma | `kglobalshortcutsrc` through the actions of the menu entry | Yes |
| Xfce | `xfconf`, channel `xfce4-keyboard-shortcuts` | Yes |
| LXQt | `globalkeyshortcuts.conf` | Yes |
| LXDE | Openbox `lxde-rc.xml` | Yes |
| Sway, Hyprland, others | Add `bindsym`/`bind` lines yourself; see below | Depends on the bar |

## Shortcuts

| Action | Key | Command |
|---|---|---|
| Choose what to capture | Print | `linux-capture-studio --action capture-menu` |
| Default target, without a question | None | `linux-capture-studio --action capture-default` |
| Region | Shift+Print | `linux-capture-studio --action capture-region` |
| Window | Ctrl+Print | `linux-capture-studio --action capture-window` |
| Active window | Alt+Print | `linux-capture-studio --action capture-active-window` |
| Start or stop recording | Super+Shift+R | `linux-capture-studio --action record-toggle` |

Most desktops already use Print. `shortcuts.py` therefore reads the existing assignments first, and never replaces one without permission:

```sh
~/.local/share/linux-capture-studio/shortcuts.py status
~/.local/share/linux-capture-studio/shortcuts.py install --on-conflict skip      # keep the others
~/.local/share/linux-capture-studio/shortcuts.py install --on-conflict replace   # save and replace
~/.local/share/linux-capture-studio/shortcuts.py remove                          # restore them
```

Alternatively, the running program can register shortcuts itself (Settings → Shortcuts): with key grabs on X11, or with the `GlobalShortcuts` portal where a desktop has it.

For Sway:

```text
bindsym Print exec linux-capture-studio --action capture-menu
bindsym Shift+Print exec linux-capture-studio --action capture-region
```

## Tray

The icon is off by default. The installer asks whether to show it when the session opens; the settings can change that later. It is an XDG autostart entry, `~/.config/autostart/org.linuxcapture.Studio.desktop`, that starts the program with `--tray`. If a desktop has no tray, the window opens instead of leaving an invisible program.

## Single instance

The program owns the D-Bus name `org.linuxcapture.Studio`. A shortcut sends its action to the running instance, which reacts without a new start.

## Files

The menu entry has an action for each capture type. Icons exist in 48, 128, and 256 pixels and as SVG. AppStream metadata makes the program visible in software centers.

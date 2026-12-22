# Uninstallation

```sh
linux-capture-studio-uninstall --dry-run   # show what would be removed
linux-capture-studio-uninstall
```

```mermaid
flowchart TD
  A[Read share/linux-capture-studio/manifest.txt] --> B{--dry-run?}
  B -->|yes| C[List the items] --> X[Nothing changed]
  B -->|no| D{Confirmed?}
  D -->|no| X
  D -->|yes| E[Remove our shortcuts, restore replaced ones]
  E --> F[Remove the autostart entry]
  F --> G[Remove log rules and the AppArmor profile with sudo, if present]
  G --> H[Remove the files of the manifest and empty directories]
  H --> I{--remove-config, or answered yes?}
  I -->|yes| J[Delete settings and history]
  I -->|no| K[Keep them]
  J --> L[Report what was kept]
  K --> L
```

| Item | Removed |
|---|---|
| Program, icons, menu entry | Always |
| Shortcuts, autostart entry | Always; replaced shortcuts are restored |
| Settings, history, personal log | Only with `--remove-config` or a "yes" |
| `/var/log/linux-capture-studio` | Only with `--purge-logs` or a "yes" |
| Images and videos | **Never** |

Packages are removed with the package manager, for example `sudo apt remove linux-capture-studio`.

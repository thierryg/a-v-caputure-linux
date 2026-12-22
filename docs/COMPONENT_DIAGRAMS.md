# Component diagrams

An arrow means "links against and may include headers of". The graph is taken from `src/CMakeLists.txt`; private dependencies on external libraries are listed in [Architecture](ARCHITECTURE.md).

```mermaid
flowchart TD
  exe[linux-capture-studio<br/>main.cpp] --> gui[lcs_gui]
  exe --> res[lcs_resources<br/>icons, translations]
  gui --> services[lcs_services]
  gui --> desktop[lcs_desktop]
  services --> application[lcs_application]
  services --> configuration[lcs_configuration]
  services --> platform[lcs_platform]
  services --> portal[lcs_portal]
  desktop --> portal
  portal --> capture[lcs_capture]
  application --> capture
  application --> audio[lcs_audio]
  application --> encoding[lcs_encoding]
  capture --> protocols[lcs_wayland_protocols<br/>generated]
  capture --> domain[lcs_domain]
  audio --> domain
  encoding --> domain
  configuration --> domain
  platform --> domain
```

## Deployment

```mermaid
flowchart LR
  subgraph prefix[Installation prefix]
    bin[bin/linux-capture-studio]
    un[bin/linux-capture-studio-uninstall]
    share[share/linux-capture-studio<br/>shortcuts.py, system-integration.sh, templates]
    desk[share/applications, icons, metainfo, man]
  end
  subgraph home[Home directory]
    cfg[~/.config/linux-capture-studio/config.json]
    state[~/.local/state/linux-capture-studio<br/>history.json, application.log]
    media[Captures]
  end
  subgraph etc[Optional, needs root]
    aa[/etc/apparmor.d/]
    rs[/etc/rsyslog.d/ and /etc/logrotate.d/]
    log[/var/log/linux-capture-studio/]
  end
  bin --> cfg & state & media
  share -. installs .-> aa & rs
  bin -- syslog --> rs --> log
```

## Optional components

| CMake option | Default | Without it |
|---|---|---|
| `LCS_WITH_PIPEWIRE` | `AUTO` | No portal video, no native PipeWire audio |
| `LCS_WITH_WAYLAND` | `AUTO` | No native Wayland backend |
| `LCS_WITH_JACK`, `LCS_WITH_ALSA` | `AUTO` | That audio backend reports that it is not compiled in |
| `LCS_WITH_WEBP`, `LCS_WITH_AVIF` | `AUTO` | The format is not offered |
| `LCS_MANAGE_DEPS` | `ON` | No `deps` target; for packagers |

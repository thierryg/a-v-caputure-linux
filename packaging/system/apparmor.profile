# AppArmor profile of Linux Capture Studio.
#
# Goal: a flaw in a decoder, encoder, or driver library must not give access to secrets,
# to the network, or to other programs. The program may write captures to visible folders
# of the home directory and to removable media, and nothing else of the user's files.
#
# Local additions, such as another capture folder, belong in
# /etc/apparmor.d/local/linux-capture-studio, which upgrades never touch.

#include <tunables/global>

profile linux-capture-studio @EXECUTABLE@ {
  #include <abstractions/base>
  #include <abstractions/fonts>
  #include <abstractions/X>
  #include <abstractions/audio>
  #include <abstractions/dbus-session-strict>
  #include <abstractions/nameservice>

  # --- Program and libraries ---
  @EXECUTABLE@ mr,
  /usr/{,local/}share/** r,
  /usr/lib{,32,64}/** mr,
  /etc/{fonts,xdg,gtk-3.0,vulkan,OpenCL,pulse,pipewire,glvnd}/{,**} r,
  /etc/{libva.conf,drirc,nv_tegra_release} r,
  /etc/{machine-id,localtime} r,
  /var/lib/{dbus/machine-id,flatpak/exports/share/**} r,

  # --- Display, GPU, audio ---
  owner @{run}/user/@{uid}/** rw,
  owner @{run}/user/@{uid}/{pulse,pipewire*,wayland-*,dconf}{,/**} rwk,
  owner /{dev/shm,run/shm}/** rwmk, # JACK uses a subdirectory
  owner /tmp/** rwk,
  /tmp/.X11-unix/* rw,
  owner @{HOME}/.{Xauthority,ICEauthority} r,
  /dev/dri/{,**} rw,
  /dev/nvidia* rwm,
  /dev/nvidia-caps/{,**} rw,
  # Video engines of Rockchip and Jetson boards. V4L2 codecs share the names /dev/video* with
  # cameras; allow the right one in the local file, for example "/dev/video11 rw,".
  /dev/{mpp_service,rga,dma_heap/*,nvhost-*,nvmap,v4l2-nvenc} rw,
  /dev/udmabuf rw,
  owner /memfd:* rwm,
  @{sys}/{bus,class,dev,devices,module}/** r,
  @{sys}/{bus,class,dev,devices,module}/ r,
  @{PROC}/{cpuinfo,meminfo,modules,devices,version,driver/nvidia/**} r,
  @{PROC}/sys/{kernel,vm}/** r,
  owner @{PROC}/@{pid}/** r,
  owner @{PROC}/@{pid}/task/@{tid}/comm rw,

  # --- D-Bus: desktop portal, notifications, tray, single instance ---
  unix (connect, create, getattr, getopt, setopt, shutdown, send, receive, bind, listen, accept) type=stream,
  unix (create, getattr, getopt, setopt, shutdown, send, receive, connect) type=dgram,
  unix (create, getattr, getopt, setopt, shutdown, send, receive, connect) type=seqpacket,
  dbus (send, receive, bind) bus=session,

  # --- Network: none. PulseAudio and D-Bus use local sockets. ---
  deny network inet,
  deny network inet6,
  network netlink raw,
  network netlink dgram,

  # --- Files of the user ---
  owner @{HOME}/ r,
  owner @{HOME}/[^.]** rwkl,
  owner /{media,mnt,run/media}/** rwkl,
  /{media,mnt,run/media}/{,*/,*/*/} r,
  owner @{HOME}/.config/ r,
  owner @{HOME}/.config/linux-capture-studio/{,**} rwkl,
  owner @{HOME}/.config/autostart/{,org.linuxcapture.Studio.desktop*} rwkl,
  owner @{HOME}/.config/{user-dirs.dirs,user-dirs.locale,mimeapps.list,QtProject.conf,Trolltech.conf,kdeglobals,pulse/**,gtk-3.0/**,fontconfig/**,qt6ct/**,dconf/user} r,
  owner @{HOME}/.config/pulse/{,cookie} rwk,
  owner @{HOME}/.local/state/{,linux-capture-studio/{,**}} rwkl,
  owner @{HOME}/.local/{bin,share,lib}/ r,
  owner @{HOME}/.local/share/{applications,fonts,icons,mime,themes}{,/**} r,
  owner @{HOME}/.{icons,fonts,themes}{,/**} r,
  owner @{HOME}/.local/share/recently-used.xbel* rwkl,
  owner @{HOME}/.cache/ r,
  owner @{HOME}/.cache/{fontconfig,mesa_shader_cache*,nvidia,radv_builtin_shaders*,qtshadercache*,linux-capture-studio}{,/**} rwkl,
  owner @{HOME}/.nv/{,**} rwkl,

  # --- Never, whatever the rules above say ---
  deny @{HOME}/.{ssh,gnupg,aws,kube,docker,password-store,mozilla,thunderbird}/{,**} mrwkl,
  deny @{HOME}/.config/{google-chrome,chromium,BraveSoftware}/{,**} mrwkl,
  deny @{HOME}/.local/share/{keyrings,kwalletd}/{,**} mrwkl,
  deny @{HOME}/.*history mrwkl,
  deny /etc/{shadow,gshadow,sudoers}{,-,.d/**} mrwkl,

  # --- "Open the image" and "Open the folder" run the user's own applications ---
  /usr/bin/{xdg-open,gio,kde-open*,exo-open} PUx,
  /usr/bin/nvidia-modprobe PUx,

  signal (receive) peer=unconfined,
  signal (send, receive) peer=linux-capture-studio,
  ptrace (read) peer=linux-capture-studio,

  #include if exists <local/linux-capture-studio>
}

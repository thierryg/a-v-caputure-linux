Name:           linux-capture-studio
Version:        1.0.0
Release:        1%{?dist}
Summary:        Screen capture and video recording for the Linux desktop
License:        MIT
URL:            https://github.com/thierryg/a-v-caputure-linux
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.22, gcc-c++, desktop-file-utils
%if 0%{?suse_version}
BuildRequires:  ninja
%global __builder ninja
%else
BuildRequires:  ninja-build
%endif
BuildRequires:  cmake(Qt6Core), cmake(Qt6Gui), cmake(Qt6Widgets), cmake(Qt6DBus)
BuildRequires:  cmake(Qt6LinguistTools), cmake(Qt6Test), pkgconfig(gl), pkgconfig(gtest)
BuildRequires:  pkgconfig(xcb-shm), pkgconfig(xcb-randr), pkgconfig(xcb-composite)
BuildRequires:  pkgconfig(xcb-xfixes), pkgconfig(xcb-keysyms), pkgconfig(xproto)
BuildRequires:  pkgconfig(libavcodec), pkgconfig(libavformat), pkgconfig(libswscale)
BuildRequires:  pkgconfig(libswresample), pkgconfig(libpulse), pkgconfig(alsa), pkgconfig(jack)
BuildRequires:  pkgconfig(libpng), pkgconfig(libjpeg), pkgconfig(libtiff-4), pkgconfig(zlib)
BuildRequires:  pkgconfig(libpipewire-0.3), pkgconfig(wayland-client), pkgconfig(libwebp)
BuildRequires:  pkgconfig(libavif)
Requires:       python3
Recommends:     qt6-qtwayland, pipewire, xdg-desktop-portal, python3-dbus, python3-gobject

%description
Takes screenshots (PNG, JPEG, WebP, BMP, TIFF, AVIF) and records videos with sound
(MP4, MKV, WebM, MOV) on X11 and Wayland. Records a monitor, a region, or a window, and
mixes microphones, the system sound, and single applications.

%prep
%autosetup

%build
%if 0%{?suse_version}
%cmake -DLCS_MANAGE_DEPS=OFF
%else
%cmake -G Ninja -DLCS_MANAGE_DEPS=OFF
%endif
%cmake_build

%install
%cmake_install
# The package manager removes the program, not the script of the source installer.
rm -f %{buildroot}%{_bindir}/linux-capture-studio-uninstall
rm -rf %{buildroot}%{_datadir}/licenses/%{name}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/org.linuxcapture.Studio.desktop
# Not the ctest macro: it accepts no options on openSUSE and RHEL 9.
tests=$(find . -maxdepth 2 -name CTestTestfile.cmake -printf '%%h\n' | head -n 1)
ctest --test-dir "$tests" --output-on-failure %{?_smp_mflags} -L '^unit$'

%preun
# Removes the optional log files if the administrator installed them.
if [ "$1" = 0 ]; then
    %{_datadir}/%{name}/system-integration.sh remove --log --apparmor || :
fi

%files
%license LICENSE
%{_bindir}/linux-capture-studio
%{_datadir}/%{name}/
%{_mandir}/man1/%{name}.1*
%{_datadir}/applications/org.linuxcapture.Studio.desktop
%{_datadir}/metainfo/org.linuxcapture.Studio.metainfo.xml
%{_datadir}/icons/hicolor/*/apps/org.linuxcapture.Studio.*

%changelog
* Tue Dec 22 2026 Linux Capture Studio Developers <maintainers@example.invalid> - 1.0.0-1
- First release

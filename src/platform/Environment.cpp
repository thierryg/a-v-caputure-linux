// SPDX-License-Identifier: MIT
#include "platform/Environment.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/utsname.h>
#include <vector>

namespace lcs {
namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string unquote(std::string_view raw) {
    if (raw.size() >= 2 && (raw.front() == '"' || raw.front() == '\'') &&
        raw.back() == raw.front()) {
        raw = raw.substr(1, raw.size() - 2);
    }
    std::string out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            ++i;
        }
        out += raw[i];
    }
    return out;
}

std::vector<std::string> split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::istringstream stream(text);
    for (std::string part; std::getline(stream, part, separator);) {
        if (!part.empty()) {
            parts.push_back(part);
        }
    }
    return parts;
}

DistributionFamily familyOf(const std::string& id) {
    using F = DistributionFamily;
    struct Entry {
        std::string_view id;
        F family;
    };
    static constexpr std::array table{
        Entry{"debian", F::Debian},      Entry{"ubuntu", F::Debian},
        Entry{"linuxmint", F::Debian},   Entry{"fedora", F::RedHat},
        Entry{"rhel", F::RedHat},        Entry{"centos", F::RedHat},
        Entry{"rocky", F::RedHat},       Entry{"almalinux", F::RedHat},
        Entry{"suse", F::Suse},          Entry{"opensuse", F::Suse},
        Entry{"opensuse-leap", F::Suse}, Entry{"opensuse-tumbleweed", F::Suse},
        Entry{"sles", F::Suse},          Entry{"arch", F::Arch},
        Entry{"manjaro", F::Arch},       Entry{"gentoo", F::Gentoo},
        Entry{"alpine", F::Alpine},      Entry{"void", F::Void}};
    const auto it =
        std::find_if(table.begin(), table.end(), [&id](const Entry& e) { return e.id == id; });
    return it == table.end() ? F::Unknown : it->family;
}

} // namespace

std::string_view toString(SessionType v) noexcept {
    switch (v) {
    case SessionType::X11:
        return "X11";
    case SessionType::Wayland:
        return "Wayland";
    case SessionType::Unknown:
        return "Unknown";
    }
    return "Unknown";
}

std::string_view toString(DesktopEnvironment v) noexcept {
    switch (v) {
    case DesktopEnvironment::Gnome:
        return "GNOME";
    case DesktopEnvironment::Plasma:
        return "KDE Plasma";
    case DesktopEnvironment::Xfce:
        return "XFCE";
    case DesktopEnvironment::Lxde:
        return "LXDE";
    case DesktopEnvironment::Lxqt:
        return "LXQt";
    case DesktopEnvironment::Mate:
        return "MATE";
    case DesktopEnvironment::Cinnamon:
        return "Cinnamon";
    case DesktopEnvironment::Budgie:
        return "Budgie";
    case DesktopEnvironment::Sway:
        return "Sway";
    case DesktopEnvironment::Hyprland:
        return "Hyprland";
    case DesktopEnvironment::Other:
        return "Other";
    }
    return "Other";
}

std::string_view toString(DistributionFamily v) noexcept {
    switch (v) {
    case DistributionFamily::Debian:
        return "debian";
    case DistributionFamily::RedHat:
        return "redhat";
    case DistributionFamily::Suse:
        return "suse";
    case DistributionFamily::Arch:
        return "arch";
    case DistributionFamily::Gentoo:
        return "gentoo";
    case DistributionFamily::Alpine:
        return "alpine";
    case DistributionFamily::Void:
        return "void";
    case DistributionFamily::Unknown:
        return "unknown";
    }
    return "unknown";
}

Distribution parseOsRelease(std::string_view content) {
    Distribution d;
    std::istringstream stream{std::string(content)};
    for (std::string line; std::getline(stream, line);) {
        const auto equals = line.find('=');
        if (line.empty() || line.front() == '#' || equals == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, equals);
        const std::string value = unquote(std::string_view(line).substr(equals + 1));
        if (key == "ID")
            d.id = lower(value);
        else if (key == "ID_LIKE")
            d.idLike = lower(value);
        else if (key == "PRETTY_NAME")
            d.name = value;
        else if (key == "VERSION_ID")
            d.version = value;
        else if (key == "VERSION_CODENAME")
            d.codename = value;
    }
    d.family = familyOf(d.id);
    for (const auto& parent : split(d.idLike, ' ')) {
        if (d.family != DistributionFamily::Unknown) {
            break;
        }
        d.family = familyOf(parent);
    }
    return d;
}

DesktopEnvironment detectDesktop(const EnvironmentLookup& env) {
    using D = DesktopEnvironment;
    struct Entry {
        std::string_view token;
        D desktop;
    };
    // "Budgie:GNOME" and "X-Cinnamon" show why specific names are tested before GNOME.
    static constexpr std::array table{
        Entry{"budgie", D::Budgie},     Entry{"x-cinnamon", D::Cinnamon},
        Entry{"cinnamon", D::Cinnamon}, Entry{"kde", D::Plasma},
        Entry{"plasma", D::Plasma},     Entry{"xfce", D::Xfce},
        Entry{"lxqt", D::Lxqt},         Entry{"lxde", D::Lxde},
        Entry{"mate", D::Mate},         Entry{"sway", D::Sway},
        Entry{"hyprland", D::Hyprland}, Entry{"gnome", D::Gnome},
        Entry{"unity", D::Gnome}};
    for (const char* variable : {"XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION"}) {
        const auto names = split(lower(env(variable).value_or("")), ':');
        for (const auto& entry : table) {
            if (std::any_of(names.begin(), names.end(), [&entry](const std::string& name) {
                    return name.starts_with(entry.token);
                })) {
                return entry.desktop;
            }
        }
    }
    return D::Other;
}

SessionType detectSession(const EnvironmentLookup& env) {
    const std::string declared = lower(env("XDG_SESSION_TYPE").value_or(""));
    if (declared == "wayland" || !env("WAYLAND_DISPLAY").value_or("").empty()) {
        return SessionType::Wayland;
    }
    if (declared == "x11" || !env("DISPLAY").value_or("").empty()) {
        return SessionType::X11;
    }
    return SessionType::Unknown;
}

Environment detectEnvironment() {
    const EnvironmentLookup env = [](const char* name) -> std::optional<std::string> {
        const char* value = std::getenv(name);
        return value ? std::optional<std::string>(value) : std::nullopt;
    };
    Environment e;
    for (const char* path : {"/etc/os-release", "/usr/lib/os-release"}) {
        std::ifstream file(path);
        if (file) {
            std::ostringstream content;
            content << file.rdbuf();
            e.distribution = parseOsRelease(content.str());
            break;
        }
    }
    utsname name{};
    if (::uname(&name) == 0) {
        e.kernel = name.release;
        e.architecture = name.machine;
    }
    e.session = detectSession(env);
    e.xwayland = e.session == SessionType::Wayland && !env("DISPLAY").value_or("").empty();
    e.desktop = detectDesktop(env);
    e.desktopName = env("XDG_CURRENT_DESKTOP").value_or("");
    return e;
}

} // namespace lcs

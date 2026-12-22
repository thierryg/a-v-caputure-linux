// SPDX-License-Identifier: MIT
/// \file Environment.h
/// \brief Detection of the distribution, session, and desktop environment.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace lcs {

enum class SessionType { X11, Wayland, Unknown };
enum class DesktopEnvironment {
    Gnome,
    Plasma,
    Xfce,
    Lxde,
    Lxqt,
    Mate,
    Cinnamon,
    Budgie,
    Sway,
    Hyprland,
    Other
};
/// Package manager family; derivatives are mapped through ID_LIKE.
enum class DistributionFamily { Debian, RedHat, Suse, Arch, Gentoo, Alpine, Void, Unknown };

[[nodiscard]] std::string_view toString(SessionType v) noexcept;
[[nodiscard]] std::string_view toString(DesktopEnvironment v) noexcept;
[[nodiscard]] std::string_view toString(DistributionFamily v) noexcept;

struct Distribution {
    std::string id;
    std::string idLike;
    std::string name;
    std::string version;
    std::string codename;
    DistributionFamily family = DistributionFamily::Unknown;
};

struct Environment {
    Distribution distribution;
    std::string kernel;
    std::string architecture;
    SessionType session = SessionType::Unknown;
    bool xwayland = false; ///< An X server is reachable inside a Wayland session.
    DesktopEnvironment desktop = DesktopEnvironment::Other;
    std::string desktopName; ///< Raw $XDG_CURRENT_DESKTOP.
};

using EnvironmentLookup = std::function<std::optional<std::string>(const char*)>;

/// Parses the content of os-release(5). Values are unquoted; nothing is executed.
[[nodiscard]] Distribution parseOsRelease(std::string_view content);
[[nodiscard]] DesktopEnvironment detectDesktop(const EnvironmentLookup& env);
[[nodiscard]] SessionType detectSession(const EnvironmentLookup& env);

/// Detects everything from the running system.
[[nodiscard]] Environment detectEnvironment();

} // namespace lcs

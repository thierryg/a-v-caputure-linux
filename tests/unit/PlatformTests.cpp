// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "platform/BackendSelector.h"
#include "platform/Environment.h"

#include <map>

namespace lcs {
namespace {

struct OsCase {
    const char* name;
    const char* content;
    DistributionFamily family;
};
class OsRelease : public testing::TestWithParam<OsCase> {};
TEST_P(OsRelease, FindsTheFamily) {
    EXPECT_EQ(parseOsRelease(GetParam().content).family, GetParam().family);
}
using F = DistributionFamily;
INSTANTIATE_TEST_SUITE_P(
    Distributions, OsRelease,
    testing::Values(OsCase{"Debian", "ID=debian\n", F::Debian},
                    OsCase{"Ubuntu", "ID=ubuntu\nID_LIKE=debian\n", F::Debian},
                    OsCase{"Mint", "ID=linuxmint\nID_LIKE=\"ubuntu debian\"\n", F::Debian},
                    OsCase{"Pop", "ID=pop\nID_LIKE=\"ubuntu debian\"\n", F::Debian},
                    OsCase{"Fedora", "ID=fedora\n", F::RedHat},
                    OsCase{"RedHat", "ID=\"rhel\"\nID_LIKE=\"fedora\"\n", F::RedHat},
                    OsCase{"Rocky", "ID=\"rocky\"\nID_LIKE=\"rhel centos fedora\"\n", F::RedHat},
                    OsCase{"Leap", "ID=\"opensuse-leap\"\nID_LIKE=\"suse opensuse\"\n", F::Suse},
                    OsCase{"Arch", "ID=arch\n", F::Arch},
                    OsCase{"Manjaro", "ID=manjaro\nID_LIKE=arch\n", F::Arch},
                    OsCase{"Gentoo", "ID='gentoo'\n", F::Gentoo},
                    OsCase{"Alpine", "ID=alpine\n", F::Alpine},
                    OsCase{"Void", "ID=\"void\"\n", F::Void},
                    OsCase{"Unknown", "ID=plan9\n", F::Unknown}, OsCase{"Empty", "", F::Unknown}),
    [](const auto& tested) { return std::string(tested.param.name); });

TEST(OsReleaseFile, ParsesQuotesAndComments) {
    const auto d = parseOsRelease(
        "# comment\nPRETTY_NAME=\"Ubuntu 22.04.5 "
        "LTS\"\nVERSION_ID='22.04'\nVERSION_CODENAME=jammy\nID=ubuntu\nbroken line\n");
    EXPECT_EQ(d.name, "Ubuntu 22.04.5 LTS");
    EXPECT_EQ(d.version, "22.04");
    EXPECT_EQ(d.codename, "jammy");
}

EnvironmentLookup lookup(std::map<std::string, std::string> values) {
    return [values = std::move(values)](const char* name) -> std::optional<std::string> {
        const auto it = values.find(name);
        return it == values.end() ? std::nullopt : std::optional(it->second);
    };
}

TEST(Desktop, IsDetectedFromXdgVariables) {
    using D = DesktopEnvironment;
    const std::map<std::string, D> cases{
        {"GNOME", D::Gnome}, {"ubuntu:GNOME", D::Gnome},  {"KDE", D::Plasma},
        {"XFCE", D::Xfce},   {"LXDE", D::Lxde},           {"LXQt", D::Lxqt},
        {"MATE", D::Mate},   {"X-Cinnamon", D::Cinnamon}, {"Budgie:GNOME", D::Budgie},
        {"sway", D::Sway},   {"Hyprland", D::Hyprland},   {"i3", D::Other}};
    for (const auto& [value, expected] : cases) {
        EXPECT_EQ(detectDesktop(lookup({{"XDG_CURRENT_DESKTOP", value}})), expected) << value;
    }
    EXPECT_EQ(detectDesktop(lookup({{"DESKTOP_SESSION", "xfce"}})), D::Xfce);
    EXPECT_EQ(detectDesktop(lookup({})), D::Other);
}

TEST(Session, WaylandWinsOverXwayland) {
    EXPECT_EQ(detectSession(lookup({{"WAYLAND_DISPLAY", "wayland-0"}, {"DISPLAY", ":0"}})),
              SessionType::Wayland);
    EXPECT_EQ(detectSession(lookup({{"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}})),
              SessionType::X11);
    EXPECT_EQ(detectSession(lookup({{"DISPLAY", ":0"}})), SessionType::X11);
    EXPECT_EQ(detectSession(lookup({{"XDG_SESSION_TYPE", "tty"}})), SessionType::Unknown);
}

class StubBackend final : public ICaptureBackend {
public:
    explicit StubBackend(std::string name) : name_(std::move(name)) {}
    std::string name() const override { return name_; }
    CapabilityMatrix capabilities() const override { return {}; }
    std::unique_ptr<IImageCapture> createImageCapture() override { return nullptr; }
    std::unique_ptr<IVideoCapture> createVideoCapture() override { return nullptr; }
    IMonitorProvider& monitorProvider() override { std::abort(); }
    IWindowProvider* windowProvider() override { return nullptr; }
    Result<Rect> desktopBounds() override { return Rect{}; }

private:
    std::string name_;
};

/// \return factories of which only those named in \p usable succeed.
BackendFactories factories(std::string usable, std::vector<std::string>& tried) {
    const auto make = [usable, &tried](const std::string& name) {
        return [=, &tried]() -> Result<std::unique_ptr<ICaptureBackend>> {
            tried.push_back(name);
            if (usable.find(name) == std::string::npos)
                return Error(ErrorCode::UnsupportedDisplay, "no " + name);
            return std::unique_ptr<ICaptureBackend>(std::make_unique<StubBackend>(name));
        };
    };
    return {make("x11"), make("portal"), make("native"), make("nested")};
}
using Tried = std::vector<std::string>;

TEST(BackendSelector, AutomaticOrderDependsOnTheSession) {
    const auto run = [](SessionType session, const std::string& usable, const Tried& expected) {
        Tried tried;
        EXPECT_TRUE(selectBackend(session, BackendPreference::Automatic, factories(usable, tried)));
        EXPECT_EQ(tried, expected);
    };
    run(SessionType::X11, "x11 portal", {"x11"});
    run(SessionType::X11, "portal", {"x11", "portal"});
    run(SessionType::Wayland, "portal native", {"portal"});
    run(SessionType::Wayland, "native", {"portal", "native"});
}

TEST(BackendSelector, NeverPicksXwaylandSilently) {
    Tried tried;
    const auto result = selectBackend(SessionType::Wayland, BackendPreference::Automatic,
                                      factories("x11 nested", tried));
    ASSERT_FALSE(result);
    EXPECT_EQ(tried, (Tried{"portal", "native"}));
    EXPECT_NE(result.error().message().find("no portal"), std::string::npos);
    EXPECT_NE(result.error().message().find("no native"), std::string::npos);
}

TEST(BackendSelector, ExplicitChoiceHasNoFallback) {
    const std::map<BackendPreference, std::string> cases{
        {BackendPreference::X11, "x11"},
        {BackendPreference::Portal, "portal"},
        {BackendPreference::WaylandNative, "native"},
        {BackendPreference::XWayland, "nested"}};
    for (const auto& [preference, name] : cases) {
        Tried tried;
        const auto chosen = selectBackend(SessionType::Wayland, preference, factories(name, tried));
        ASSERT_TRUE(chosen);
        EXPECT_EQ((*chosen)->name(), name);
        tried.clear();
        EXPECT_FALSE(selectBackend(SessionType::X11, preference, factories("", tried)));
        EXPECT_EQ(tried.size(), 1U);
    }
}

} // namespace
} // namespace lcs

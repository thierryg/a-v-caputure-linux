// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "encoding/video/EncoderSelector.h"
#include "encoding/video/GpuDetector.h"

#include <fstream>
#include <set>

namespace lcs {
namespace {

using namespace test;
namespace fs = std::filesystem;

/// A computer made of files.
struct Gpus : testing::Test {
    TempDir dir;
    fs::path root = dir / "root";

    void write(const fs::path& file, const std::string& text) const {
        fs::create_directories((root / file).parent_path());
        std::ofstream(root / file) << text << '\n';
    }
    void link(const fs::path& from, const std::string& target) const {
        fs::create_directories((root / from).parent_path());
        fs::create_symlink(target, root / from);
    }
    void pci(const std::string& address, const char* vendor, const char* device, const char* driver,
             const std::string& node, bool primary, const char* type = "0x030000") const {
        const fs::path base = fs::path("sys/bus/pci/devices") / address;
        write(base / "class", type);
        write(base / "vendor", vendor);
        write(base / "device", device);
        write(base / "boot_vga", primary ? "1" : "0");
        link(base / "driver", std::string("../../../bus/pci/drivers/") + driver);
        if (!node.empty()) {
            fs::create_directories(root / base / "drm" / node);
            write(fs::path("dev/dri") / node, "");
        }
    }
    void hybridLaptop() const {
        pci("0000:01:00.0", "0x10de", "0x25bb", "nvidia", "renderD129", false, "0x030200");
        write("proc/driver/nvidia/gpus/0000:01:00.0/information", "Model: \t\t NVIDIA RTX A500");
        pci("0000:02:00.0", "0x8086", "0xa7a0", "i915", "renderD128", true);
        pci("0000:03:00.0", "0x8086", "0x1234", "e1000e", "", false, "0x020000"); // Network card.
        write("usr/share/misc/pci.ids", "# comment\n1002  AMD\n\ta7a0  Wrong vendor\n8086  Intel "
                                        "Corporation\n\ta7a0  Raptor Lake-P [Iris Xe Graphics]\n"
                                        "\t\t1028 0c02  Subsystem");
    }
};

TEST_F(Gpus, FindsBothGpusOfAHybridLaptop) {
    hybridLaptop();
    const auto found = detectGraphics(root);
    EXPECT_TRUE(found.known);
    ASSERT_EQ(found.gpus.size(), 2U);
    const auto& intel = found.gpus[0];
    EXPECT_TRUE(intel.primary) << "the GPU of the display comes first";
    EXPECT_EQ(intel.vendor, GpuVendor::Intel);
    EXPECT_EQ(intel.name, "Intel Iris Xe Graphics");
    EXPECT_EQ(intel.driver, "i915");
    EXPECT_EQ(intel.renderNode, root / "dev/dri/renderD128");
    EXPECT_TRUE(intel.accessible);
    const auto& nvidia = found.gpus[1];
    EXPECT_EQ(nvidia.vendor, GpuVendor::Nvidia);
    EXPECT_EQ(nvidia.name, "NVIDIA RTX A500");
    EXPECT_EQ(nvidia.id, "0000:01:00.0");
}

TEST_F(Gpus, MapsTechnologiesToHardware) {
    hybridLaptop();
    const auto found = detectGraphics(root);
    using enum HardwareMode;
    for (const auto usable : {Automatic, SoftwareOnly, VaApi, Nvenc, QuickSync, Vulkan})
        EXPECT_FALSE(whyUnusable(usable, found, {})) << toString(usable);
    for (const auto absent : {Amf, V4l2, RockchipMpp, Jetson, OpenMax})
        EXPECT_TRUE(whyUnusable(absent, found, {})) << toString(absent);
    ASSERT_EQ(gpusFor(VaApi, found, {}).size(), 1U) << "not the NVIDIA driver";
    EXPECT_EQ(gpusFor(Vulkan, found, {}).size(), 2U);
}

TEST_F(Gpus, HonorsAndForgivesTheChoiceOfTheUser) {
    hybridLaptop();
    const auto found = detectGraphics(root);
    using enum HardwareMode;
    const std::string nvidia = "0000:01:00.0";
    EXPECT_FALSE(whyUnusable(Nvenc, found, nvidia));
    const auto reason = whyUnusable(VaApi, found, nvidia);
    ASSERT_TRUE(reason);
    EXPECT_NE(reason->find("another GPU was chosen"), std::string::npos);
    ASSERT_EQ(gpusFor(Vulkan, found, nvidia).size(), 1U);
    EXPECT_FALSE(whyUnusable(VaApi, found, "0000:99:00.0")) << "an unplugged GPU is ignored";
}

TEST_F(Gpus, KnowsAmdAndOpenNvidiaDrivers) {
    pci("0000:0a:00.0", "0x1002", "0x744c", "amdgpu", "renderD128", true);
    pci("0000:0b:00.0", "0x10de", "0x1234", "nouveau", "renderD129", false);
    const auto found = detectGraphics(root);
    using enum HardwareMode;
    EXPECT_EQ(found.gpus[0].name, "AMD GPU 0x744c") << "works without a name database";
    EXPECT_FALSE(whyUnusable(Amf, found, {}));
    EXPECT_FALSE(whyUnusable(VaApi, found, {}));
    EXPECT_TRUE(whyUnusable(Nvenc, found, {})) << "NVENC needs the NVIDIA driver";
    EXPECT_EQ(gpusFor(VaApi, found, {}).size(), 2U);
}

TEST_F(Gpus, ExplainsMissingPermissions) {
    if (::geteuid() == 0)
        GTEST_SKIP() << "root ignores permissions";
    pci("0000:0a:00.0", "0x1002", "0x744c", "amdgpu", "renderD128", true);
    fs::permissions(root / "dev/dri/renderD128", fs::perms::none);
    const auto reason = whyUnusable(HardwareMode::VaApi, detectGraphics(root), {});
    ASSERT_TRUE(reason);
    EXPECT_NE(reason->find("group 'render'"), std::string::npos);
}

TEST_F(Gpus, FindsBoardsButNeverTakesACameraForACodec) {
    fs::create_directories(root / "sys/class/drm/renderD128");
    link("sys/class/drm/renderD128/device/driver", "../../bus/platform/drivers/v3d");
    write("dev/dri/renderD128", "");
    write("sys/class/video4linux/video0/name", "Integrated Camera: UVC");
    auto found = detectGraphics(root);
    ASSERT_EQ(found.gpus.size(), 1U);
    EXPECT_EQ(found.gpus[0].name, "v3d");
    EXPECT_FALSE(found.v4l2Codec);
    write("sys/class/video4linux/video11/name", "bcm2835-codec-encode");
    write("dev/mpp_service", "");
    write("dev/vchiq", "");
    write("etc/nv_tegra_release", "");
    found = detectGraphics(root);
    using enum HardwareMode;
    for (const auto usable : {V4l2, RockchipMpp, Jetson, OpenMax})
        EXPECT_FALSE(whyUnusable(usable, found, {})) << toString(usable);
}

TEST_F(Gpus, ExcludesNothingWithoutInformation) {
    const auto found = detectGraphics(root);
    EXPECT_FALSE(found.known);
    for (const auto technology : allValues<HardwareMode>())
        EXPECT_FALSE(whyUnusable(technology, found, {}));
}

TEST_F(Gpus, SelectorTestsOnlyWhatTheComputerHas) {
    hybridLaptop();
    std::set<std::string> tested;
    const EncoderSelector selector(
        [&tested](const EncoderCandidate& c, const VideoEncodingOptions&, Size) -> Status {
            tested.insert(c.name);
            return c.name == "libx264" ? Status{} : Error(ErrorCode::EncoderInitFailed, "no");
        },
        detectGraphics(root));
    const auto selection = selector.select({}, {640, 480});
    ASSERT_TRUE(selection);
    EXPECT_EQ(tested, (std::set<std::string>{"h264_vaapi", "h264_nvenc", "h264_qsv", "h264_vulkan",
                                             "libx264"}));
    EXPECT_EQ(selection->attempts[3].reason, "no AMD GPU");
}

} // namespace
} // namespace lcs

// SPDX-License-Identifier: MIT
#include "encoding/video/GpuDetector.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace lcs {
namespace {

std::string readLine(const fs::path& file) {
    std::ifstream stream(file);
    std::string line;
    std::getline(stream, line);
    return line;
}

std::string linkName(const fs::path& link) {
    std::error_code ec;
    const auto target = fs::read_symlink(link, ec);
    return ec ? std::string() : target.filename().string();
}

std::vector<fs::path> entries(const fs::path& directory) {
    std::vector<fs::path> result;
    std::error_code ec;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        result.push_back(it->path());
    }
    std::ranges::sort(result);
    return result;
}

GpuVendor vendorOf(const std::string& pciVendor) {
    if (pciVendor == "0x8086")
        return GpuVendor::Intel;
    if (pciVendor == "0x1002" || pciVendor == "0x1022")
        return GpuVendor::Amd;
    if (pciVendor == "0x10de")
        return GpuVendor::Nvidia;
    return GpuVendor::Other;
}

std::string vendorName(GpuVendor vendor) {
    switch (vendor) {
    case GpuVendor::Intel:
        return "Intel";
    case GpuVendor::Amd:
        return "AMD";
    case GpuVendor::Nvidia:
        return "NVIDIA";
    case GpuVendor::Other:
        break;
    }
    return {};
}

/// Looks the device up in the database of the distribution ("\tDEVICE  NAME" below "VENDOR").
std::string pciName(const fs::path& root, const std::string& vendor, const std::string& device) {
    if (vendor.size() < 6 || device.size() < 6)
        return {};
    for (const char* file : {"usr/share/hwdata/pci.ids", "usr/share/misc/pci.ids"}) {
        std::ifstream stream(root / file);
        bool inVendor = false;
        for (std::string line; std::getline(stream, line);) {
            if (line.empty() || line[0] == '#')
                continue;
            if (line[0] != '\t') {
                if (inVendor)
                    break;
                inVendor = line.starts_with(vendor.substr(2));
            } else if (inVendor && line[1] != '\t' && line.compare(1, 4, device, 2, 4) == 0) {
                std::string name = line.substr(std::min<std::size_t>(7, line.size()));
                // "TU117M [GeForce GTX 1650 Mobile]": the marketing name is in brackets.
                const auto open = name.find('[');
                const auto close = name.rfind(']');
                if (open != std::string::npos && close != std::string::npos && close > open)
                    name = name.substr(open + 1, close - open - 1);
                return name;
            }
        }
    }
    return {};
}

std::string nvidiaName(const fs::path& root, const std::string& address) {
    std::ifstream stream(root / "proc/driver/nvidia/gpus" / address / "information");
    for (std::string line; std::getline(stream, line);) {
        if (line.starts_with("Model:")) {
            const auto start = line.find_first_not_of(" \t", 6);
            return start == std::string::npos ? std::string() : line.substr(start);
        }
    }
    return {};
}

void setRenderNode(GpuDevice& gpu, const fs::path& root, const std::string& node) {
    gpu.renderNode = root / "dev/dri" / node;
    gpu.accessible = ::access(gpu.renderNode.c_str(), R_OK | W_OK) == 0;
}

std::optional<GpuDevice> pciGpu(const fs::path& root, const fs::path& device) {
    if (!readLine(device / "class").starts_with("0x03")) // Display controllers.
        return std::nullopt;
    GpuDevice gpu;
    const std::string vendor = readLine(device / "vendor");
    const std::string model = readLine(device / "device");
    gpu.id = device.filename().string();
    gpu.vendor = vendorOf(vendor);
    gpu.driver = linkName(device / "driver");
    gpu.primary = readLine(device / "boot_vga") == "1";
    if (gpu.vendor == GpuVendor::Nvidia)
        gpu.name = nvidiaName(root, gpu.id);
    if (gpu.name.empty()) {
        const std::string name = pciName(root, vendor, model);
        gpu.name = vendorName(gpu.vendor);
        if (!name.empty() || gpu.name.empty())
            gpu.name +=
                (gpu.name.empty() ? "" : " ") + (name.empty() ? vendor + ":" + model : name);
        else
            gpu.name += " GPU " + model;
    }
    for (const auto& entry : entries(device / "drm")) {
        if (entry.filename().string().starts_with("renderD"))
            setRenderNode(gpu, root, entry.filename().string());
    }
    return gpu;
}

/// Kernel drivers of stateful codecs. Cameras (uvcvideo and others) must never match: FFmpeg
/// opens every /dev/video* while it looks for an encoder.
bool isCodecName(std::string name) {
    std::ranges::transform(name, name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    constexpr std::array<std::string_view, 10> kMarks{"codec", "encode", "venc", "-enc", "s5p-mfc",
                                                      "wave5", "venus",  "iris", "coda", "hantro"};
    return std::ranges::any_of(
        kMarks, [&name](std::string_view mark) { return name.find(mark) != std::string::npos; });
}

bool matches(HardwareMode technology, const GpuDevice& gpu) {
    switch (technology) {
    case HardwareMode::VaApi:
        // The proprietary NVIDIA driver has no VA-API encoder.
        return !gpu.renderNode.empty() && gpu.driver != "nvidia";
    case HardwareMode::Nvenc:
        return gpu.vendor == GpuVendor::Nvidia && gpu.driver == "nvidia";
    case HardwareMode::QuickSync:
        return gpu.vendor == GpuVendor::Intel && !gpu.renderNode.empty();
    case HardwareMode::Amf:
        return gpu.vendor == GpuVendor::Amd;
    case HardwareMode::Vulkan:
        return !gpu.renderNode.empty();
    default:
        return false;
    }
}

} // namespace

const GpuDevice* GraphicsInventory::find(const std::string& id) const {
    const auto it = std::ranges::find(gpus, id, &GpuDevice::id);
    return id.empty() || it == gpus.end() ? nullptr : &*it;
}

GraphicsInventory detectGraphics(const fs::path& root) {
    GraphicsInventory inventory;
    std::error_code ec;
    const fs::path pci = root / "sys/bus/pci/devices";
    const fs::path drm = root / "sys/class/drm";
    inventory.known = fs::is_directory(pci, ec) || fs::is_directory(drm, ec);
    for (const auto& device : entries(pci)) {
        if (auto gpu = pciGpu(root, device))
            inventory.gpus.push_back(std::move(*gpu));
    }
    // Systems-on-chip: a render node whose device is not on the PCI bus.
    for (const auto& entry : entries(drm)) {
        const std::string node = entry.filename().string();
        if (!node.starts_with("renderD") ||
            std::ranges::any_of(inventory.gpus, [&node](const GpuDevice& gpu) {
                return gpu.renderNode.filename() == node;
            }))
            continue;
        GpuDevice gpu;
        gpu.id = node;
        gpu.driver = linkName(entry / "device/driver");
        gpu.name = gpu.driver.empty() ? node : gpu.driver;
        setRenderNode(gpu, root, node);
        inventory.gpus.push_back(std::move(gpu));
    }
    std::stable_partition(inventory.gpus.begin(), inventory.gpus.end(),
                          [](const GpuDevice& gpu) { return gpu.primary; });
    for (const auto& device : entries(root / "sys/class/video4linux")) {
        inventory.v4l2Codec = inventory.v4l2Codec || isCodecName(readLine(device / "name"));
    }
    inventory.rockchipMpp = fs::exists(root / "dev/mpp_service", ec);
    inventory.tegra = fs::exists(root / "dev/nvhost-msenc", ec) ||
                      fs::exists(root / "dev/v4l2-nvenc", ec) ||
                      fs::exists(root / "etc/nv_tegra_release", ec);
    inventory.videoCore = fs::exists(root / "dev/vchiq", ec);
    return inventory;
}

std::vector<GpuDevice> gpusFor(HardwareMode technology, const GraphicsInventory& inventory,
                               const std::string& gpu) {
    std::vector<GpuDevice> result;
    const GpuDevice* chosen = inventory.find(gpu);
    for (const auto& device : inventory.gpus) {
        if ((!chosen || chosen->id == device.id) && matches(technology, device))
            result.push_back(device);
    }
    return result;
}

std::optional<std::string> whyUnusable(HardwareMode technology, const GraphicsInventory& inventory,
                                       const std::string& gpu) {
    if (!inventory.known)
        return std::nullopt;
    const auto unless = [](bool present, const char* reason) {
        return present ? std::nullopt : std::optional<std::string>(reason);
    };
    const char* missing = "";
    switch (technology) {
    case HardwareMode::Automatic:
    case HardwareMode::SoftwareOnly:
        return std::nullopt;
    case HardwareMode::V4l2:
        return unless(inventory.v4l2Codec, "no V4L2 video codec device");
    case HardwareMode::RockchipMpp:
        return unless(inventory.rockchipMpp, "no Rockchip video engine");
    case HardwareMode::Jetson:
        return unless(inventory.tegra, "not an NVIDIA Jetson");
    case HardwareMode::OpenMax:
        return unless(inventory.videoCore, "no OpenMAX video engine");
    case HardwareMode::VaApi:
        missing = "no GPU with a VA-API encoder";
        break;
    case HardwareMode::Nvenc:
        missing = "no NVIDIA GPU with the NVIDIA driver";
        break;
    case HardwareMode::QuickSync:
        missing = "no Intel GPU";
        break;
    case HardwareMode::Amf:
        missing = "no AMD GPU";
        break;
    case HardwareMode::Vulkan:
        missing = "no GPU with a Vulkan driver";
        break;
    }
    const auto gpus = gpusFor(technology, inventory, gpu);
    if (gpus.empty())
        return inventory.find(gpu) ? std::string(missing) + " (another GPU was chosen)" : missing;
    if (technology != HardwareMode::Nvenc &&
        std::ranges::none_of(gpus, [](const GpuDevice& d) { return d.accessible; }) &&
        !gpus.front().renderNode.empty()) {
        return "no permission to use " + gpus.front().renderNode.string() +
               "; add the user to the group 'render'";
    }
    return std::nullopt;
}

} // namespace lcs

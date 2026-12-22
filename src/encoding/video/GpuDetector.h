// SPDX-License-Identifier: MIT
/// \file GpuDetector.h
/// \brief Finds graphics processors and video engines from sysfs, without opening any device.
#pragma once

#include "domain/MediaFormats.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace lcs {

enum class GpuVendor { Intel, Amd, Nvidia, Other };

struct GpuDevice {
    GpuVendor vendor = GpuVendor::Other;
    std::string id;   ///< PCI address, or the render node name of a system-on-chip GPU.
    std::string name; ///< For display, e.g. "NVIDIA RTX A500 Laptop GPU".
    std::string driver;
    std::filesystem::path renderNode; ///< Empty if the driver offers none.
    bool accessible = false;          ///< The user may open renderNode.
    bool primary = false;             ///< The firmware started the display on this GPU.
};

/// What this computer has at the moment. Cheap enough to be collected again for each recording,
/// so that an external GPU or a changed driver is noticed.
struct GraphicsInventory {
    bool known = false;          ///< false if sysfs cannot be read; nothing is excluded then.
    std::vector<GpuDevice> gpus; ///< The primary GPU comes first.
    bool v4l2Codec = false;      ///< A memory-to-memory codec, as on ARM boards (not a camera).
    bool rockchipMpp = false;
    bool tegra = false;
    bool videoCore = false; ///< Raspberry Pi firmware interface for OpenMAX.

    [[nodiscard]] const GpuDevice* find(const std::string& id) const;
};

/// \param root prefix of /sys, /dev, /proc, and /usr/share; tests use a fake tree
[[nodiscard]] GraphicsInventory detectGraphics(const std::filesystem::path& root = "/");

/// \return why \p technology cannot work here, or nothing if a test encode is worthwhile.
/// \param gpu identifier chosen by the user; empty or unknown means any GPU
[[nodiscard]] std::optional<std::string>
whyUnusable(HardwareMode technology, const GraphicsInventory& inventory, const std::string& gpu);

/// Devices to try for \p technology, best first.
[[nodiscard]] std::vector<GpuDevice>
gpusFor(HardwareMode technology, const GraphicsInventory& inventory, const std::string& gpu);

} // namespace lcs

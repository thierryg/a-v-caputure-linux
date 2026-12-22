// SPDX-License-Identifier: MIT
#include "encoding/image/Encoders.h"

namespace lcs::detail {
namespace {

constexpr std::uint32_t kFileHeaderBytes = 14;
constexpr std::uint32_t kInfoHeaderBytes = 40;
constexpr std::uint32_t kPixelsPerMeter = 3780; // 96 DPI.

void put(ByteBuffer& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

/// Writes 24-bit bottom-up BMP, the variant every reader supports.
class BmpEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image, const ImageEncodingOptions&) const override {
        const auto width = static_cast<std::uint32_t>(image.size().width);
        const auto height = static_cast<std::uint32_t>(image.size().height);
        const std::uint32_t rowBytes = (width * 3 + 3) & ~3U;
        const std::uint64_t pixelBytes = std::uint64_t{rowBytes} * height;
        constexpr std::uint32_t header = kFileHeaderBytes + kInfoHeaderBytes;
        if (pixelBytes > UINT32_MAX - header) {
            return Error(ErrorCode::UnsupportedFormat, "the image exceeds the BMP size limit");
        }
        const ByteBuffer rgb = toRgb(image);
        ByteBuffer out;
        out.reserve(header + pixelBytes);
        out.push_back('B');
        out.push_back('M');
        put(out, header + static_cast<std::uint32_t>(pixelBytes), 4);
        put(out, 0, 4);
        put(out, header, 4);
        put(out, kInfoHeaderBytes, 4);
        put(out, width, 4);
        put(out, height, 4);
        put(out, 1, 2);  // Planes.
        put(out, 24, 2); // Bits per pixel.
        put(out, 0, 4);  // BI_RGB.
        put(out, static_cast<std::uint32_t>(pixelBytes), 4);
        put(out, kPixelsPerMeter, 4);
        put(out, kPixelsPerMeter, 4);
        put(out, 0, 4);
        put(out, 0, 4);
        for (std::uint32_t y = height; y-- > 0;) {
            const std::uint8_t* row = rgb.data() + std::size_t{y} * width * 3;
            for (std::uint32_t x = 0; x < width; ++x, row += 3) {
                out.push_back(row[2]);
                out.push_back(row[1]);
                out.push_back(row[0]);
            }
            out.resize(out.size() + rowBytes - width * 3);
        }
        return out;
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makeBmpEncoder() {
    return std::make_unique<BmpEncoder>();
}

} // namespace lcs::detail

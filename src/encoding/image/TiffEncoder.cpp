// SPDX-License-Identifier: MIT
#include "core/Handle.h"
#include "core/ProjectInfo.h"
#include "encoding/image/Encoders.h"

#include <cstring>
#include <ctime>
#include <tiffio.h>

namespace lcs::detail {
namespace {

/// Seekable in-memory file for the libtiff client I/O interface.
struct MemoryFile {
    ByteBuffer bytes;
    std::size_t position = 0;
};

MemoryFile& file(thandle_t handle) {
    return *static_cast<MemoryFile*>(handle);
}

tmsize_t readProc(thandle_t handle, void* out, tmsize_t size) {
    auto& f = file(handle);
    const std::size_t available = f.position < f.bytes.size() ? f.bytes.size() - f.position : 0;
    const std::size_t count = std::min(available, static_cast<std::size_t>(size));
    std::memcpy(out, f.bytes.data() + f.position, count);
    f.position += count;
    return static_cast<tmsize_t>(count);
}
tmsize_t writeProc(thandle_t handle, void* in, tmsize_t size) {
    auto& f = file(handle);
    const auto count = static_cast<std::size_t>(size);
    if (f.position + count > f.bytes.size()) {
        f.bytes.resize(f.position + count);
    }
    std::memcpy(f.bytes.data() + f.position, in, count);
    f.position += count;
    return size;
}
toff_t seekProc(thandle_t handle, toff_t offset, int whence) {
    auto& f = file(handle);
    const std::size_t base = whence == SEEK_SET   ? 0
                             : whence == SEEK_CUR ? f.position
                                                  : f.bytes.size();
    f.position = base + static_cast<std::size_t>(offset);
    return f.position;
}
int closeProc(thandle_t) {
    return 0;
}
toff_t sizeProc(thandle_t handle) {
    return file(handle).bytes.size();
}

int tiffCompression(TiffCompression mode) {
    switch (mode) {
    case TiffCompression::None:
        return COMPRESSION_NONE;
    case TiffCompression::Lzw:
        return COMPRESSION_LZW;
    case TiffCompression::Deflate:
        return COMPRESSION_ADOBE_DEFLATE;
    }
    return COMPRESSION_NONE;
}

class TiffEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image,
                              const ImageEncodingOptions& options) const override {
        MemoryFile memory;
        {
            const CHandle<TIFF, TIFFClose> tiff(TIFFClientOpen("memory", "w", &memory, readProc,
                                                               writeProc, seekProc, closeProc,
                                                               sizeProc, nullptr, nullptr));
            if (!tiff) {
                return Error(ErrorCode::EncoderInitFailed, "libtiff initialization failed");
            }
            TIFF* t = tiff.get();
            TIFFSetField(t, TIFFTAG_IMAGEWIDTH, static_cast<uint32_t>(image.size().width));
            TIFFSetField(t, TIFFTAG_IMAGELENGTH, static_cast<uint32_t>(image.size().height));
            TIFFSetField(t, TIFFTAG_BITSPERSAMPLE, 8);
            TIFFSetField(t, TIFFTAG_SAMPLESPERPIXEL, 3);
            TIFFSetField(t, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
            TIFFSetField(t, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
            TIFFSetField(t, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
            TIFFSetField(t, TIFFTAG_COMPRESSION, tiffCompression(options.tiffCompression));
            if (options.tiffCompression != TiffCompression::None) {
                TIFFSetField(t, TIFFTAG_PREDICTOR, PREDICTOR_HORIZONTAL);
            }
            TIFFSetField(t, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(t, 0));
            if (options.embedMetadata) {
                TIFFSetField(t, TIFFTAG_SOFTWARE, project::kName);
            }
            ByteBuffer rgb = toRgb(image);
            const std::size_t stride = static_cast<std::size_t>(image.size().width) * 3;
            for (int y = 0; y < image.size().height; ++y) {
                if (TIFFWriteScanline(t, rgb.data() + static_cast<std::size_t>(y) * stride,
                                      static_cast<uint32_t>(y), 0) != 1) {
                    return Error(ErrorCode::EncodingFailed, "libtiff failed to write a scanline");
                }
            }
            if (TIFFFlush(t) != 1) {
                return Error(ErrorCode::EncodingFailed, "libtiff failed to flush the image");
            }
        }
        return std::move(memory.bytes);
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makeTiffEncoder() {
    return std::make_unique<TiffEncoder>();
}

} // namespace lcs::detail

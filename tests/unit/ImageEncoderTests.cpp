// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "encoding/image/ImageEncoder.h"

#include <QImage>
#include <cstring>
#include <tiffio.h>
#ifdef LCS_HAVE_WEBP
#include <webp/decode.h>
#endif
#ifdef LCS_HAVE_AVIF
#include <avif/avif.h>
#endif

namespace lcs {
namespace {

using namespace test;

/// Decodes with an implementation that is independent of the encoder under test
/// where possible. \return an empty image if the bytes are not valid.
Image decode(const ByteBuffer& bytes, ImageFormat format) {
    switch (format) {
    case ImageFormat::Png:
    case ImageFormat::Jpeg:
    case ImageFormat::Bmp: {
        const QImage image = QImage::fromData(bytes.data(), static_cast<int>(bytes.size()), nullptr)
                                 .convertToFormat(QImage::Format_RGBA8888);
        if (image.isNull())
            return {};
        return Image::fromView({image.constBits(),
                                {image.width(), image.height()},
                                static_cast<std::size_t>(image.bytesPerLine()),
                                PixelFormat::RGBA,
                                {}});
    }
    case ImageFormat::Tiff: {
        const TempDir dir;
        writeFile(dir / "x.tiff", {bytes.begin(), bytes.end()});
        TIFF* tiff = TIFFOpen((dir / "x.tiff").c_str(), "r");
        if (!tiff)
            return {};
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        TIFFGetField(tiff, TIFFTAG_IMAGEWIDTH, &width);
        TIFFGetField(tiff, TIFFTAG_IMAGELENGTH, &height);
        Image image({static_cast<int>(width), static_cast<int>(height)}, PixelFormat::RGBA);
        const int ok = TIFFReadRGBAImageOriented(tiff, width, height,
                                                 reinterpret_cast<std::uint32_t*>(image.data()),
                                                 ORIENTATION_TOPLEFT, 0);
        TIFFClose(tiff);
        return ok ? std::move(image) : Image();
    }
#ifdef LCS_HAVE_WEBP
    case ImageFormat::WebP: {
        int width = 0;
        int height = 0;
        std::uint8_t* pixels = WebPDecodeRGBA(bytes.data(), bytes.size(), &width, &height);
        if (!pixels)
            return {};
        Image image = Image::fromView(
            {pixels, {width, height}, static_cast<std::size_t>(width) * 4, PixelFormat::RGBA, {}});
        WebPFree(pixels);
        return image;
    }
#endif
#ifdef LCS_HAVE_AVIF
    case ImageFormat::Avif: {
        avifDecoder* decoder = avifDecoderCreate();
        avifImage* picture = avifImageCreateEmpty();
        Image image;
        if (avifDecoderReadMemory(decoder, picture, bytes.data(), bytes.size()) == AVIF_RESULT_OK) {
            avifRGBImage rgb;
            avifRGBImageSetDefaults(&rgb, picture);
            rgb.depth = 8;
            rgb.format = AVIF_RGB_FORMAT_RGBA;
            image = Image({static_cast<int>(picture->width), static_cast<int>(picture->height)},
                          PixelFormat::RGBA);
            rgb.pixels = image.data();
            rgb.rowBytes = static_cast<std::uint32_t>(image.stride());
            avifImageYUVToRGB(picture, &rgb);
        }
        avifImageDestroy(picture);
        avifDecoderDestroy(decoder);
        return image;
    }
#endif
    default:
        return {};
    }
}

class EveryFormat : public testing::TestWithParam<ImageFormat> {};

TEST_P(EveryFormat, PreservesSizeAndColors) {
    ImageEncodingOptions options;
    options.format = GetParam();
    // Odd dimensions catch stride and chroma rounding mistakes.
    Image image = solid({37, 23}, {200, 40, 90}, PixelFormat::BGRx);
    for (int x = 0; x < 37; ++x) {
        for (int y = 12; y < 23; ++y)
            setPixel(image, x, y, {20, 180, 60});
    }
    const auto bytes = encodeImage(image, options);
    ASSERT_TRUE(bytes) << bytes.error().describe();
    const Image decoded = decode(*bytes, options.format);
    ASSERT_EQ(decoded.size(), image.size());
    const auto near = [&](int x, int y, Rgba expected) {
        const Rgba actual = pixelAt(decoded.view(), x, y);
        constexpr int kTolerance = 12;
        EXPECT_NEAR(actual.r, expected.r, kTolerance);
        EXPECT_NEAR(actual.g, expected.g, kTolerance);
        EXPECT_NEAR(actual.b, expected.b, kTolerance);
        EXPECT_EQ(actual.a, 255);
    };
    near(2, 2, {200, 40, 90});
    near(35, 21, {20, 180, 60});
}

TEST_P(EveryFormat, EncodesASinglePixel) {
    ImageEncodingOptions options;
    options.format = GetParam();
    const auto bytes = encodeImage(solid({1, 1}, {255, 255, 255}), options);
    ASSERT_TRUE(bytes) << bytes.error().describe();
    EXPECT_EQ(decode(*bytes, options.format).size(), (Size{1, 1}));
}

TEST_P(EveryFormat, RejectsAnEmptyImage) {
    ImageEncodingOptions options;
    options.format = GetParam();
    EXPECT_FALSE(encodeImage(Image(), options));
}

INSTANTIATE_TEST_SUITE_P(Available, EveryFormat, testing::ValuesIn(availableImageFormats()),
                         [](const auto& tested) { return std::string(toString(tested.param)); });

TEST(ImageEncoder, BasicFormatsAreAlwaysAvailable) {
    for (const auto format :
         {ImageFormat::Png, ImageFormat::Jpeg, ImageFormat::Bmp, ImageFormat::Tiff}) {
        EXPECT_TRUE(isAvailable(format));
        EXPECT_TRUE(createImageEncoder(format));
    }
}

TEST(ImageEncoder, RejectsInvalidOptions) {
    ImageEncodingOptions options;
    options.pngCompression = 42;
    EXPECT_EQ(encodeImage(solid({2, 2}, {}), options).error().code(), ErrorCode::InvalidArgument);
}

TEST(PngEncoder, IsLosslessForEveryStrategy) {
    const Image image = gradient({64, 48});
    for (const auto strategy : allValues<PngStrategy>()) {
        for (const int level : {0, 6, 9}) {
            ImageEncodingOptions options;
            options.pngStrategy = strategy;
            options.pngCompression = level;
            const auto bytes = encodeImage(image, options);
            ASSERT_TRUE(bytes);
            const Image decoded = decode(*bytes, ImageFormat::Png);
            ASSERT_EQ(decoded.size(), image.size());
            EXPECT_EQ(std::memcmp(decoded.data(), image.data(), image.stride() * 48), 0);
        }
    }
}

TEST(PngEncoder, KeepsTransparency) {
    Image image = solid({2, 1}, {10, 20, 30});
    setPixel(image, 1, 0, {100, 110, 120, 77});
    const auto bytes = encodeImage(image, {});
    ASSERT_TRUE(bytes);
    EXPECT_EQ(pixelAt(decode(*bytes, ImageFormat::Png).view(), 1, 0), (Rgba{100, 110, 120, 77}));
}

TEST(PngEncoder, MetadataIsOptional) {
    const auto contains = [](const ByteBuffer& bytes, std::string_view text) {
        return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size())
                   .find(text) != std::string_view::npos;
    };
    ImageEncodingOptions options;
    EXPECT_TRUE(contains(*encodeImage(solid({2, 2}, {}), options), "Software"));
    options.embedMetadata = false;
    const auto bare = encodeImage(solid({2, 2}, {}), options);
    EXPECT_FALSE(contains(*bare, "Software"));
    EXPECT_FALSE(contains(*bare, "tIME"));
}

TEST(JpegEncoder, QualityControlsTheSize) {
    ImageEncodingOptions options;
    options.format = ImageFormat::Jpeg;
    const Image image = gradient({200, 200});
    options.jpegQuality = 20;
    const auto small = encodeImage(image, options);
    options.jpegQuality = 98;
    const auto large = encodeImage(image, options);
    ASSERT_TRUE(small && large);
    EXPECT_LT(small->size(), large->size());
}

TEST(JpegEncoder, SupportsSubsamplingAndProgressiveMode) {
    ImageEncodingOptions options;
    options.format = ImageFormat::Jpeg;
    options.jpegProgressive = true;
    for (const auto subsampling : allValues<ChromaSubsampling>()) {
        options.jpegSubsampling = subsampling;
        const auto bytes = encodeImage(gradient({33, 17}), options);
        ASSERT_TRUE(bytes);
        EXPECT_EQ(decode(*bytes, ImageFormat::Jpeg).size(), (Size{33, 17}));
    }
}

TEST(TiffEncoder, IsLosslessForEveryCompression) {
    ImageEncodingOptions options;
    options.format = ImageFormat::Tiff;
    const Image image = gradient({31, 19});
    for (const auto compression : allValues<TiffCompression>()) {
        options.tiffCompression = compression;
        const auto bytes = encodeImage(image, options);
        ASSERT_TRUE(bytes);
        const Image decoded = decode(*bytes, ImageFormat::Tiff);
        ASSERT_EQ(decoded.size(), image.size());
        EXPECT_EQ(pixelAt(decoded.view(), 30, 18), pixelAt(image.view(), 30, 18));
        EXPECT_EQ(pixelAt(decoded.view(), 7, 3), pixelAt(image.view(), 7, 3));
    }
}

#ifdef LCS_HAVE_WEBP
TEST(WebpEncoder, LosslessModeIsExact) {
    ImageEncodingOptions options;
    options.format = ImageFormat::WebP;
    options.webpLossless = true;
    const Image image = gradient({40, 30});
    const auto bytes = encodeImage(image, options);
    ASSERT_TRUE(bytes);
    const Image decoded = decode(*bytes, ImageFormat::WebP);
    ASSERT_EQ(decoded.size(), image.size());
    EXPECT_EQ(std::memcmp(decoded.data(), image.data(), image.stride() * 30), 0);
}
#endif

} // namespace
} // namespace lcs

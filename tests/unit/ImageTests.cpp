// SPDX-License-Identifier: MIT
#include "TestSupport.h"

namespace lcs {
namespace {

using namespace test;

TEST(Image, StartsZeroedWithTightStride) {
    const Image image({3, 2}, PixelFormat::BGRA);
    EXPECT_EQ(image.stride(), 12U);
    EXPECT_EQ(pixelAt(image.view(), 2, 1), (Rgba{0, 0, 0, 0}));
    EXPECT_TRUE(Image().empty());
}

TEST(Image, AssignRemovesPadding) {
    // Two rows with 4 bytes of padding each.
    const std::vector<std::uint8_t> raw{1, 2, 3, 4, 9, 9, 9, 9, 5, 6, 7, 8, 9, 9, 9, 9};
    const Image image = Image::fromView({raw.data(), {1, 2}, 8, PixelFormat::RGBA, {}});
    EXPECT_EQ(pixelAt(image.view(), 0, 0), (Rgba{1, 2, 3, 4}));
    EXPECT_EQ(pixelAt(image.view(), 0, 1), (Rgba{5, 6, 7, 8}));
}

TEST(Image, CropSelectsPixelsAndRejectsOutside) {
    const Image image = gradient({8, 8});
    const auto crop = image.cropped({2, 3, 4, 2});
    ASSERT_TRUE(crop);
    EXPECT_EQ(crop->size(), (Size{4, 2}));
    EXPECT_EQ(pixelAt(crop->view(), 0, 0), pixelAt(image.view(), 2, 3));
    EXPECT_EQ(pixelAt(crop->view(), 3, 1), pixelAt(image.view(), 5, 4));
    EXPECT_FALSE(image.cropped({20, 20, 5, 5}));
}

TEST(Image, ConvertToRgbaSwapsChannelsAndMakesOpaque) {
    Image image({1, 1}, PixelFormat::BGRx);
    setPixel(image, 0, 0, {200, 100, 50, 0});
    image.convertToRgba();
    EXPECT_EQ(image.format(), PixelFormat::RGBA);
    EXPECT_EQ(pixelAt(image.view(), 0, 0), (Rgba{200, 100, 50, 255}));
}

TEST(Image, UnpremultiplyRestoresColor) {
    Image image({3, 1}, PixelFormat::RGBA);
    setPixel(image, 0, 0, {64, 32, 0, 128});
    setPixel(image, 1, 0, {10, 20, 30, 255});
    setPixel(image, 2, 0, {0, 0, 0, 0});
    image.unpremultiply();
    const Rgba half = pixelAt(image.view(), 0, 0);
    EXPECT_NEAR(half.r, 128, 1);
    EXPECT_NEAR(half.g, 64, 1);
    EXPECT_EQ(half.a, 128);
    EXPECT_EQ(pixelAt(image.view(), 1, 0), (Rgba{10, 20, 30, 255}));
    EXPECT_EQ(pixelAt(image.view(), 2, 0), (Rgba{0, 0, 0, 0}));
}

TEST(Image, CloneIsIndependent) {
    Image image = solid({2, 2}, {1, 2, 3});
    const Image copy = image.clone();
    setPixel(image, 0, 0, {9, 9, 9});
    EXPECT_EQ(pixelAt(copy.view(), 0, 0), (Rgba{1, 2, 3}));
}

TEST(Blend, CompositesAndClips) {
    Image image = solid({4, 4}, {100, 100, 100}, PixelFormat::BGRx);
    // Premultiplied ARGB: opaque red, transparent, 50% white, opaque blue.
    const std::vector<std::uint32_t> sprite{0xffff0000, 0x00000000, 0x80808080, 0xff0000ff};
    blendPremultiplied(image.canvas(), sprite.data(), {2, 2}, {1, 1});
    EXPECT_EQ(pixelAt(image.view(), 1, 1), (Rgba{255, 0, 0}));
    EXPECT_EQ(pixelAt(image.view(), 2, 1), (Rgba{100, 100, 100}));
    EXPECT_NEAR(pixelAt(image.view(), 1, 2).r, 178, 2);
    EXPECT_EQ(pixelAt(image.view(), 2, 2), (Rgba{0, 0, 255}));
    // Partly and completely outside: must not write out of bounds (checked by ASan).
    blendPremultiplied(image.canvas(), sprite.data(), {2, 2}, {-1, -1});
    EXPECT_EQ(pixelAt(image.view(), 0, 0), (Rgba{0, 0, 255}));
    blendPremultiplied(image.canvas(), sprite.data(), {2, 2}, {50, 50});
}

TEST(DrawRing, StaysInsideTheCanvas) {
    Image image = solid({40, 40}, {0, 0, 0}, PixelFormat::BGRx);
    drawRing(image.canvas(), {20, 20}, 10, 3, 255, 200, 0);
    EXPECT_EQ(pixelAt(image.view(), 20, 20), (Rgba{0, 0, 0})) << "the center stays visible";
    EXPECT_GT(pixelAt(image.view(), 29, 20).r, 0);
    drawRing(image.canvas(), {0, 0}, 30, 5, 255, 0, 0);
}

TEST(Blit, ConvertsFormatsAndForcesOpacity) {
    const Image source = solid({2, 2}, {10, 20, 30, 0}, PixelFormat::RGBx);
    Image target({4, 4}, PixelFormat::BGRA);
    blit(target.canvas(), source.view(), Transform::Normal, {1, 1, 2, 2});
    EXPECT_EQ(pixelAt(target.view(), 1, 1), (Rgba{10, 20, 30, 255}));
    EXPECT_EQ(pixelAt(target.view(), 0, 0), (Rgba{0, 0, 0, 0}));
}

TEST(Blit, ScalesAndClips) {
    Image source = solid({2, 1}, {255, 0, 0});
    setPixel(source, 1, 0, {0, 0, 255});
    Image target({6, 2}, PixelFormat::RGBA);
    blit(target.canvas(), source.view(), Transform::Normal, {-2, 0, 8, 2});
    EXPECT_EQ(pixelAt(target.view(), 0, 0), (Rgba{255, 0, 0}));
    EXPECT_EQ(pixelAt(target.view(), 1, 1), (Rgba{255, 0, 0}));
    EXPECT_EQ(pixelAt(target.view(), 2, 0), (Rgba{0, 0, 255}));
    EXPECT_EQ(pixelAt(target.view(), 5, 1), (Rgba{0, 0, 255}));
}

/// Where the top-left pixel of the buffer appears in the upright picture.
struct TransformCase {
    Transform transform;
    Size upright;
    Point origin;
};
class BlitTransform : public testing::TestWithParam<TransformCase> {};

TEST_P(BlitTransform, PlacesTheBufferOrigin) {
    const auto& [transform, upright, origin] = GetParam();
    Image source = solid({3, 2}, {0, 0, 0});
    setPixel(source, 0, 0, {255, 0, 0});
    ASSERT_EQ(uprightSize(source.size(), transform), upright);
    Image target(upright, PixelFormat::RGBA);
    blit(target.canvas(), source.view(), transform, {0, 0, upright.width, upright.height});
    for (int y = 0; y < upright.height; ++y) {
        for (int x = 0; x < upright.width; ++x) {
            EXPECT_EQ(pixelAt(target.view(), x, y).r == 255, (Point{x, y} == origin))
                << x << ',' << y;
        }
    }
}
// Expected positions follow the wl_output.transform definition: the buffer is the
// upright picture after a counter-clockwise rotation, optionally preceded by a flip.
INSTANTIATE_TEST_SUITE_P(All, BlitTransform,
                         testing::Values(TransformCase{Transform::Normal, {3, 2}, {0, 0}},
                                         TransformCase{Transform::Rotated90, {2, 3}, {0, 2}},
                                         TransformCase{Transform::Rotated180, {3, 2}, {2, 1}},
                                         TransformCase{Transform::Rotated270, {2, 3}, {1, 0}},
                                         TransformCase{Transform::Flipped, {3, 2}, {2, 0}},
                                         TransformCase{Transform::Flipped90, {2, 3}, {0, 0}},
                                         TransformCase{Transform::Flipped180, {3, 2}, {0, 1}},
                                         TransformCase{Transform::Flipped270, {2, 3}, {1, 2}}));

} // namespace
} // namespace lcs

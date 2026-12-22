// SPDX-License-Identifier: MIT
#include "domain/Geometry.h"

#include <gtest/gtest.h>

namespace lcs {
namespace {

TEST(Rect, EdgesAreExclusive) {
    constexpr Rect r{10, 20, 30, 40};
    EXPECT_EQ(r.right(), 40);
    EXPECT_EQ(r.bottom(), 60);
    EXPECT_TRUE(r.contains({10, 20}));
    EXPECT_TRUE(r.contains({39, 59}));
    EXPECT_FALSE(r.contains({40, 20}));
    EXPECT_FALSE(r.contains({10, 60}));
}

TEST(Rect, Emptiness) {
    EXPECT_TRUE(Rect{}.empty());
    EXPECT_TRUE((Rect{0, 0, -1, 5}).empty());
    EXPECT_FALSE((Rect{-5, -5, 1, 1}).empty());
}

TEST(Rect, Intersection) {
    const Rect a{0, 0, 100, 100};
    EXPECT_EQ(a.intersected({50, 60, 100, 100}), (Rect{50, 60, 50, 40}));
    EXPECT_EQ(a.intersected({-10, -10, 20, 20}), (Rect{0, 0, 10, 10}));
    EXPECT_TRUE(a.intersected({100, 0, 10, 10}).empty()) << "touching edges do not overlap";
    EXPECT_EQ(a.intersected(a), a);
}

TEST(Rect, UnionIgnoresEmptyOperands) {
    const Rect a{1920, 0, 1920, 1080};
    EXPECT_EQ(Rect{}.united(a), a);
    EXPECT_EQ(a.united({}), a);
    EXPECT_EQ(a.united({0, 200, 1920, 1200}), (Rect{0, 0, 3840, 1400}));
}

TEST(Rect, TranslationAndText) {
    EXPECT_EQ((Rect{1, 2, 3, 4}).translated(-5, 5), (Rect{-4, 7, 3, 4}));
    EXPECT_EQ(toString(Rect{10, -20, 640, 480}), "640x480+10-20");
}

TEST(Size, EvenSizeRoundsDown) {
    EXPECT_EQ(evenSize({1921, 1081}), (Size{1920, 1080}));
    EXPECT_EQ(evenSize({2, 4}), (Size{2, 4}));
    EXPECT_TRUE(evenSize({1, 1}).empty());
}

TEST(MapRect, ScalesBetweenCoordinateSystems) {
    // Logical desktop at 1.5x to physical pixels.
    EXPECT_EQ(mapRect({100, 100, 200, 50}, {0, 0, 1280, 720}, {0, 0, 1920, 1080}),
              (Rect{150, 150, 300, 75}));
    EXPECT_EQ(mapRect({1300, 10, 20, 20}, {1280, 0, 800, 600}, {0, 0, 800, 600}),
              (Rect{20, 10, 20, 20}));
}

TEST(MapRect, AdjacentAreasStayAdjacent) {
    const Rect from{0, 0, 1000, 1000};
    const Rect to{0, 0, 1333, 1333};
    for (int x = 1; x < 1000; x += 37) {
        EXPECT_EQ(mapRect({0, 0, x, 10}, from, to).right(),
                  mapRect({x, 0, 1000 - x, 10}, from, to).x);
    }
}

TEST(MapRect, ClipsAndHandlesEmptyInput) {
    EXPECT_EQ(mapRect({-50, -50, 100, 100}, {0, 0, 100, 100}, {0, 0, 100, 100}),
              (Rect{0, 0, 50, 50}));
    EXPECT_TRUE(mapRect({0, 0, 1, 1}, {}, {0, 0, 1, 1}).empty());
}

} // namespace
} // namespace lcs

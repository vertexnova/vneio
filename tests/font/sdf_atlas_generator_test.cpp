/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file sdf_atlas_generator_test.cpp
 * @brief generateSdfAtlas() and generateSdfAtlasFromFile(): glyph layout, distance values, options and broken fonts.
 */

#include "test_support.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::font;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;

namespace {

std::vector<std::uint8_t> readKarlaFont() {
    std::ifstream f(getTestdataPath("fonts/Karla-Regular.ttf"), std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

void writeBigEndian32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    b[at] = static_cast<std::uint8_t>(v >> 24U);
    b[at + 1] = static_cast<std::uint8_t>(v >> 16U);
    b[at + 2] = static_cast<std::uint8_t>(v >> 8U);
    b[at + 3] = static_cast<std::uint8_t>(v);
}

}  // namespace

TEST(SdfAtlasGeneratorTest, GeneratesPrintableAsciiFromKarla) {
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"));
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontAtlas& a = r.value;
    EXPECT_TRUE(a.isValid());
    EXPECT_EQ(a.type, FontAtlasType::eSdf);
    EXPECT_EQ(a.channels, 1);
    EXPECT_EQ(a.width, 1024);
    EXPECT_LE(a.height, 2048);
    EXPECT_EQ(a.height & (a.height - 1), 0) << "height " << a.height << " is not a power of two";
    EXPECT_EQ(a.distance_range, 12.0f);  // 2 * default padding of 6
    EXPECT_EQ(a.glyphs.size(), 95U);
    EXPECT_EQ(a.glyphs.front().codepoint, 32U);
    EXPECT_EQ(a.glyphs.back().codepoint, 126U);

    EXPECT_GT(a.metrics.line_height, 0.5f);
    EXPECT_GT(a.metrics.ascender, 0.0f);
    EXPECT_LT(a.metrics.descender, 0.0f);
    EXPECT_GT(a.metrics.cap_height, 0.3f);
    EXPECT_EQ(a.metrics.em_size_px, 44.0f);

    const FontGlyph* space = a.findGlyph(' ');
    ASSERT_NE(space, nullptr);
    EXPECT_FALSE(space->hasBitmap());
    EXPECT_GT(space->advance, 0.0f);

    const FontGlyph* big_a = a.findGlyph('A');
    ASSERT_NE(big_a, nullptr);
    ASSERT_TRUE(big_a->hasBitmap());
    EXPECT_GT(big_a->advance, 0.3f);
    EXPECT_GT(big_a->plane_top, big_a->plane_bottom) << "plane bounds are y up";
    EXPECT_GT(big_a->plane_top, 0.4f) << "a capital reaches well above the baseline";
}

TEST(SdfAtlasGeneratorTest, DistanceFieldHasInsideAndOutsideValues) {
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"));
    ASSERT_TRUE(r.ok());
    const FontAtlas& a = r.value;
    const FontGlyph* g = a.findGlyph('I');
    ASSERT_NE(g, nullptr);
    ASSERT_TRUE(g->hasBitmap());
    std::uint8_t lo = 255;
    std::uint8_t hi = 0;
    for (int y = static_cast<int>(g->atlas_top); y < static_cast<int>(g->atlas_bottom); ++y) {
        for (int x = static_cast<int>(g->atlas_left); x < static_cast<int>(g->atlas_right); ++x) {
            const std::uint8_t v =
                a.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(a.width) + static_cast<std::size_t>(x)];
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    }
    // 128 is the outline. A thin stem is only a few pixels wide, so its deepest interior value stays modest, but it
    // must clearly exceed the outline value, and the margin around the glyph must fall clearly below it.
    EXPECT_LT(lo, 100) << "far outside the glyph the field falls below the outline value (128)";
    EXPECT_GT(hi, 140) << "inside the stem the field rises above the outline value";
}

TEST(SdfAtlasGeneratorTest, GlyphRectanglesDoNotOverlap) {
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"));
    ASSERT_TRUE(r.ok());
    const auto& g = r.value.glyphs;
    for (std::size_t i = 0; i < g.size(); ++i) {
        for (std::size_t j = i + 1; j < g.size(); ++j) {
            if (!g[i].hasBitmap() || !g[j].hasBitmap()) {
                continue;
            }
            const bool apart = g[i].atlas_right <= g[j].atlas_left || g[j].atlas_right <= g[i].atlas_left
                               || g[i].atlas_bottom <= g[j].atlas_top || g[j].atlas_bottom <= g[i].atlas_top;
            EXPECT_TRUE(apart) << g[i].codepoint << " overlaps " << g[j].codepoint;
        }
    }
}

TEST(SdfAtlasGeneratorTest, KerningIsSortedAndQueryable) {
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"));
    ASSERT_TRUE(r.ok());
    const auto& k = r.value.kerning;
    EXPECT_TRUE(std::is_sorted(k.begin(), k.end(), [](const KerningPair& a, const KerningPair& b) {
        return std::pair{a.first, a.second} < std::pair{b.first, b.second};
    }));
    for (const KerningPair& pair : k) {
        EXPECT_EQ(r.value.kerningBetween(pair.first, pair.second), pair.advance);
    }
    SdfAtlasOptions off;
    off.should_include_kerning = false;
    const auto none = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), off);
    ASSERT_TRUE(none.ok());
    EXPECT_TRUE(none.value.kerning.empty());
}

TEST(SdfAtlasGeneratorTest, OptionsAreHonoured) {
    SdfAtlasOptions o;
    o.em_pixels = 24.0f;
    o.padding = 3;
    o.ranges = {{'A', 'Z'}, {'0', '9'}, {'A', 'C'}};  // overlapping ranges collapse
    o.atlas_width = 256;
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), o);
    ASSERT_TRUE(r.ok()) << r.status.message;
    EXPECT_EQ(r.value.glyphs.size(), 36U);
    EXPECT_EQ(r.value.width, 256);
    EXPECT_EQ(r.value.distance_range, 6.0f);
    EXPECT_EQ(r.value.metrics.em_size_px, 24.0f);
    EXPECT_TRUE(r.value.isValid());
}

TEST(SdfAtlasGeneratorTest, CodepointsTheFontLacksStillAdvanceButDrawNothing) {
    SdfAtlasOptions o;
    o.ranges = {{'A', 'A'}, {0x4E2D, 0x4E2D}};  // a CJK ideograph Karla does not contain
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), o);
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontGlyph* cjk = r.value.findGlyph(0x4E2D);
    ASSERT_NE(cjk, nullptr);
    EXPECT_FALSE(cjk->hasBitmap());
    EXPECT_GT(cjk->advance, 0.0f);
}

TEST(SdfAtlasGeneratorTest, RejectsBadOptions) {
    const std::vector<std::uint8_t> font = readKarlaFont();
    ASSERT_GT(font.size(), 1000U);
    auto code = [&](auto&& edit) {
        SdfAtlasOptions o;
        edit(o);
        return generateSdfAtlas(font, o).status.code;
    };
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.em_pixels = 0.0f; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.em_pixels = 100000.0f; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.em_pixels = std::numeric_limits<float>::quiet_NaN(); }),
              ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.padding = 0; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.padding = 1000; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.atlas_width = 8; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.ranges.clear(); }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.ranges = {{10, 5}}; }), ErrorCode::eInvalidArgument);
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.ranges = {{0, 0x110000}}; }), ErrorCode::eInvalidArgument);
    // More than 20000 codepoints.
    EXPECT_EQ(code([](SdfAtlasOptions& o) { o.ranges = {{0, 30000}}; }), ErrorCode::eInvalidArgument);
}

TEST(SdfAtlasGeneratorTest, AtlasTooSmallForTheGlyphsIsReported) {
    SdfAtlasOptions o;
    o.atlas_width = 64;
    o.max_atlas_height = 64;
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), o);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(r.value.glyphs.empty());
}

TEST(SdfAtlasGeneratorTest, RejectsStructurallyBrokenFonts) {
    const std::vector<std::uint8_t> font = readKarlaFont();
    ASSERT_GT(font.size(), 1000U);

    EXPECT_EQ(generateSdfAtlas({}).status.code, ErrorCode::eParseError);
    EXPECT_EQ(generateSdfAtlas(std::vector<std::uint8_t>(11, 0)).status.code, ErrorCode::eParseError);
    EXPECT_EQ(generateSdfAtlas(std::vector<std::uint8_t>(4096, 0x41)).status.code,
              ErrorCode::eParseError);  // not a font

    // Cut in the middle: tables now run past the end.
    std::vector<std::uint8_t> half(font.begin(), font.begin() + static_cast<std::ptrdiff_t>(font.size() / 2));
    EXPECT_EQ(generateSdfAtlas(half).status.code, ErrorCode::eDataTruncated);

    // Header only: directory past the end.
    std::vector<std::uint8_t> header_only(font.begin(), font.begin() + 20);
    EXPECT_EQ(generateSdfAtlas(header_only).status.code, ErrorCode::eDataTruncated);

    // Absurd table count.
    std::vector<std::uint8_t> many = font;
    many[4] = 0xFF;
    many[5] = 0xFF;
    EXPECT_EQ(generateSdfAtlas(many).status.code, ErrorCode::eParseError);

    // First table points far past the end of the file.
    std::vector<std::uint8_t> far = font;
    writeBigEndian32(far, 12 + 8, 0x7FFFFFF0U);
    EXPECT_EQ(generateSdfAtlas(far).status.code, ErrorCode::eDataTruncated);

    // Font collection whose first entry points outside the file.
    std::vector<std::uint8_t> ttc(32, 0);
    writeBigEndian32(ttc, 0, 0x74746366U);  // 'ttcf'
    writeBigEndian32(ttc, 12, 0x00FFFFFFU);
    EXPECT_EQ(generateSdfAtlas(ttc).status.code, ErrorCode::eDataTruncated);
}

TEST(SdfAtlasGeneratorTest, MissingFileIsReported) {
    EXPECT_EQ(generateSdfAtlasFromFile(getTestdataPath("fonts/nope.ttf")).status.code, ErrorCode::eFileNotFound);
}

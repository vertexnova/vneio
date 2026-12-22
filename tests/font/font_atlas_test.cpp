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
 * @file font_atlas_test.cpp
 * @brief FontAtlas: glyph and kerning lookup, consistency checks and conversion to an Image.
 */

#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/image/image.h"

#include <cstdint>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::font;

namespace {

/** A valid 8x4 single-channel atlas with glyphs 'A' (drawn) and ' ' (no bitmap) and one kerning pair. */
FontAtlas createSmallAtlas() {
    FontAtlas atlas;
    atlas.type = FontAtlasType::eSdf;
    atlas.width = 8;
    atlas.height = 4;
    atlas.channels = 1;
    atlas.pixels.assign(32, 0);
    for (std::size_t i = 0; i < atlas.pixels.size(); ++i) {
        atlas.pixels[i] = static_cast<std::uint8_t>(i * 8);
    }
    FontGlyph space;
    space.codepoint = ' ';
    space.advance = 0.25f;
    FontGlyph a;
    a.codepoint = 'A';
    a.advance = 0.6f;
    a.atlas_left = 1.0f;
    a.atlas_top = 0.0f;
    a.atlas_right = 5.0f;
    a.atlas_bottom = 4.0f;
    atlas.glyphs = {space, a};  // sorted by codepoint: 32 < 65
    atlas.kerning = {KerningPair{'A', 'V', -0.08f}, KerningPair{'V', 'A', -0.07f}};
    return atlas;
}

}  // namespace

TEST(FontAtlasTest, FindGlyphReturnsTheGlyphOrNull) {
    const FontAtlas atlas = createSmallAtlas();
    const FontGlyph* a = atlas.findGlyph('A');
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->advance, 0.6f);
    EXPECT_TRUE(a->hasBitmap());
    const FontGlyph* space = atlas.findGlyph(' ');
    ASSERT_NE(space, nullptr);
    EXPECT_FALSE(space->hasBitmap());
    EXPECT_EQ(atlas.findGlyph('B'), nullptr);
    EXPECT_EQ(FontAtlas{}.findGlyph('A'), nullptr);
}

TEST(FontAtlasTest, KerningIsOrderedAndZeroWhenAbsent) {
    const FontAtlas atlas = createSmallAtlas();
    EXPECT_FLOAT_EQ(atlas.kerningBetween('A', 'V'), -0.08f);
    EXPECT_FLOAT_EQ(atlas.kerningBetween('V', 'A'), -0.07f);
    EXPECT_EQ(atlas.kerningBetween('A', 'A'), 0.0f);
    EXPECT_EQ(FontAtlas{}.kerningBetween('A', 'V'), 0.0f);
}

TEST(FontAtlasTest, ValidAtlasPassesTheConsistencyCheck) {
    EXPECT_TRUE(createSmallAtlas().isValid());
    EXPECT_FALSE(FontAtlas{}.isValid());
}

TEST(FontAtlasTest, InconsistentAtlasesAreInvalid) {
    FontAtlas short_pixels = createSmallAtlas();
    short_pixels.pixels.pop_back();
    EXPECT_FALSE(short_pixels.isValid());

    FontAtlas bad_channels = createSmallAtlas();
    bad_channels.channels = 5;
    EXPECT_FALSE(bad_channels.isValid());

    FontAtlas unsorted = createSmallAtlas();
    std::swap(unsorted.glyphs[0], unsorted.glyphs[1]);
    EXPECT_FALSE(unsorted.isValid());

    FontAtlas duplicate = createSmallAtlas();
    duplicate.glyphs[0].codepoint = 'A';
    EXPECT_FALSE(duplicate.isValid());

    FontAtlas outside = createSmallAtlas();
    outside.glyphs[1].atlas_right = 9.0f;  // the atlas is 8 wide
    EXPECT_FALSE(outside.isValid());

    FontAtlas no_glyphs = createSmallAtlas();
    no_glyphs.glyphs.clear();
    EXPECT_FALSE(no_glyphs.isValid());
}

TEST(FontAtlasTest, ToImageCopiesThePixels) {
    const FontAtlas atlas = createSmallAtlas();
    const vne::io::image::Image image = atlas.toImage();
    ASSERT_FALSE(image.isEmpty());
    EXPECT_EQ(image.getWidth(), 8);
    EXPECT_EQ(image.getHeight(), 4);
    EXPECT_EQ(image.getChannels(), 1);
    EXPECT_EQ(std::vector<std::uint8_t>(image.getData(), image.getData() + 32), atlas.pixels);
}

TEST(FontAtlasTest, ToImageOfAnInvalidAtlasIsEmpty) {
    FontAtlas atlas = createSmallAtlas();
    atlas.pixels.clear();
    EXPECT_TRUE(atlas.toImage().isEmpty());
}

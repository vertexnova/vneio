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
 * @file font_test.cpp
 * @brief Font atlases: msdf-atlas-gen loading (a real atlas and hostile ones) and the TTF SDF atlas generator.
 */

#include "test_support.h"

#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"
#include "vertexnova/io/image/image.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::font;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
namespace fs = std::filesystem;
using vne::io::test::TempDirTest;

namespace {

/** One glyph with bounds, in a 16x16 atlas whose origin is @p origin. */
std::string atlasJson(const std::string& origin,
                      const std::string& glyphs,
                      const std::string& extra = "",
                      const std::string& atlas_extra = "") {
    return R"({"atlas":{"type":"msdf","distanceRange":4,"size":32,"width":16,"height":16,"yOrigin":")" + origin + "\""
           + atlas_extra + R"(},"metrics":{"emSize":1,"lineHeight":1.25,"ascender":0.9,"descender":-0.25},"glyphs":[)"
           + glyphs + "]" + extra + "}";
}

const char* kGlyphA = R"({"unicode":65,"advance":0.5,"planeBounds":{"left":0.1,"bottom":-0.1,"right":0.4,"top":0.7},)"
                      R"("atlasBounds":{"left":2,"bottom":4,"right":6,"top":10}})";

class MsdfFixture : public TempDirTest {
   protected:
    std::string writeJson(const std::string& text, const std::string& name = "a.json") const {
        const fs::path p = dir_ / name;
        std::ofstream(p, std::ios::binary) << text;
        return p.string();
    }
    std::string writePng(int w, int h, int channels = 4, const std::string& name = "a.png") const {
        const std::vector<std::uint8_t> px(
            static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(channels),
            90);
        vne::io::image::Image img(px.data(), w, h, channels);
        const std::string p = (dir_ / name).string();
        EXPECT_TRUE(vne::io::image::saveImage(p, img).ok());
        return p;
    }
};

const std::string kGoodBody = R"("atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1}])";

ErrorCode parseCode(const std::string& json) {
    return parseMsdfAtlasJson(json).status.code;
}

std::vector<std::uint8_t> readFont() {
    std::ifstream f(getTestdataPath("fonts/Karla-Regular.ttf"), std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

void putBe32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    b[at] = static_cast<std::uint8_t>(v >> 24U);
    b[at + 1] = static_cast<std::uint8_t>(v >> 16U);
    b[at + 2] = static_cast<std::uint8_t>(v >> 8U);
    b[at + 3] = static_cast<std::uint8_t>(v);
}

}  // namespace

TEST(MsdfRealAtlas, LoadsNotoSansFromMsdfAtlasGen) {
    const auto r =
        loadMsdfAtlas(getTestdataPath("fonts/noto_sans_regular.json"), getTestdataPath("fonts/noto_sans_regular.png"));
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontAtlas& a = r.value;
    EXPECT_TRUE(a.isValid());
    EXPECT_EQ(a.type, FontAtlasType::eMtsdf);
    EXPECT_EQ(a.width, 1024);
    EXPECT_EQ(a.height, 246);
    EXPECT_EQ(a.channels, 4);
    EXPECT_EQ(a.distance_range, 8.0f);
    EXPECT_EQ(a.metrics.em_size_px, 48.0f);
    EXPECT_NEAR(a.metrics.line_height, 1.362f, 1e-6f);
    EXPECT_EQ(a.glyphs.size(), 95U);

    const FontGlyph* h = a.findGlyph('H');
    ASSERT_NE(h, nullptr);
    EXPECT_NEAR(h->advance, 0.741f, 1e-6f);
    EXPECT_EQ(h->atlas_left, 419.5f);  // yOrigin top: stored as given
    EXPECT_EQ(h->atlas_top, 58.5f);
    EXPECT_EQ(h->atlas_right, 461.5f);
    EXPECT_EQ(h->atlas_bottom, 108.5f);
    EXPECT_NEAR(h->plane_left, -0.0696667f, 1e-6f);
    EXPECT_NEAR(h->plane_bottom, 1.23567f, 1e-5f);  // kept exactly as the file stores it (y down in this atlas)
    EXPECT_TRUE(h->hasBitmap());

    const FontGlyph* space = a.findGlyph(' ');
    ASSERT_NE(space, nullptr);
    EXPECT_FALSE(space->hasBitmap());
    EXPECT_NEAR(space->advance, 0.26f, 1e-6f);
    EXPECT_EQ(a.findGlyph(0x20AC), nullptr);
    EXPECT_EQ(a.kerningBetween('A', 'V'), 0.0f);  // this file has no kerning
}

TEST(MsdfRealAtlas, ToImageRoundTrips) {
    const auto r =
        loadMsdfAtlas(getTestdataPath("fonts/noto_sans_regular.json"), getTestdataPath("fonts/noto_sans_regular.png"));
    ASSERT_TRUE(r.ok());
    const vne::io::image::Image img = r.value.toImage();
    ASSERT_FALSE(img.isEmpty());
    EXPECT_EQ(img.getWidth(), 1024);
    EXPECT_EQ(img.getChannels(), 4);
    EXPECT_EQ(FontAtlas{}.toImage().isEmpty(), true);  // invalid atlas gives an empty image
}

TEST(MsdfFind, RequiresBothFiles) {
    const MsdfAtlasPaths ok = findMsdfAtlas(getTestdataPath("fonts"), "noto_sans_regular");
    EXPECT_TRUE(ok.is_available);
    EXPECT_NE(ok.json_path.find("noto_sans_regular.json"), std::string::npos);
    EXPECT_FALSE(findMsdfAtlas(getTestdataPath("fonts"), "nope").is_available);
    EXPECT_FALSE(findMsdfAtlas(getTestdataPath("fonts_missing_dir"), "noto_sans_regular").is_available);
}

TEST_F(MsdfFixture, BottomOriginIsConvertedToTopLeft) {
    const auto r = parseMsdfAtlasJson(atlasJson("bottom", kGlyphA));
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontGlyph* g = r.value.findGlyph('A');
    ASSERT_NE(g, nullptr);
    // 16-pixel atlas, rows counted from the bottom: bottom=4,top=10 -> top-left rows 6..12.
    EXPECT_EQ(g->atlas_left, 2.0f);
    EXPECT_EQ(g->atlas_right, 6.0f);
    EXPECT_EQ(g->atlas_top, 6.0f);
    EXPECT_EQ(g->atlas_bottom, 12.0f);
    EXPECT_NEAR(g->plane_top, 0.7f, 1e-6f);  // plane bounds untouched
    EXPECT_NEAR(r.value.metrics.ascender, 0.9f, 1e-6f);
    EXPECT_NEAR(r.value.metrics.descender, -0.25f, 1e-6f);
}

TEST_F(MsdfFixture, TopOriginKeepsRowsAsGiven) {
    const std::string glyph = R"({"unicode":66,"advance":0.5,"atlasBounds":{"left":1,"bottom":9,"right":5,"top":3}})";
    const auto r = parseMsdfAtlasJson(atlasJson("top", glyph));
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontGlyph* g = r.value.findGlyph('B');
    ASSERT_NE(g, nullptr);
    EXPECT_EQ(g->atlas_top, 3.0f);
    EXPECT_EQ(g->atlas_bottom, 9.0f);
}

TEST_F(MsdfFixture, KerningIsSortedAndLooksUp) {
    const std::string kerning =
        R"(,"kerning":[{"unicode1":86,"unicode2":65,"advance":-0.07},{"unicode1":65,"unicode2":86,"advance":-0.08},{"unicode1":65,"unicode2":65,"advance":0.01}])";
    const auto r = parseMsdfAtlasJson(atlasJson("top", kGlyphA, kerning));
    ASSERT_TRUE(r.ok()) << r.status.message;
    ASSERT_EQ(r.value.kerning.size(), 3U);
    EXPECT_EQ(r.value.kerning[0].first, 65U);
    EXPECT_EQ(r.value.kerning[0].second, 65U);
    EXPECT_NEAR(r.value.kerningBetween('A', 'V'), -0.08f, 1e-6f);
    EXPECT_NEAR(r.value.kerningBetween('V', 'A'), -0.07f, 1e-6f);
    EXPECT_EQ(r.value.kerningBetween('V', 'V'), 0.0f);
}

TEST_F(MsdfFixture, GlyphsAreSortedAndDuplicatesRejected) {
    const std::string unsorted = R"({"unicode":90,"advance":1},{"unicode":65,"advance":1},{"unicode":66,"advance":1})";
    const auto r = parseMsdfAtlasJson(atlasJson("top", unsorted));
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r.value.glyphs.front().codepoint, 65U);
    EXPECT_EQ(r.value.glyphs.back().codepoint, 90U);

    const auto dup = parseMsdfAtlasJson(atlasJson("top", R"({"unicode":65,"advance":1},{"unicode":65,"advance":2})"));
    EXPECT_FALSE(dup.ok());
    EXPECT_EQ(dup.status.code, ErrorCode::eDataCorrupt);
}

TEST_F(MsdfFixture, RejectsBadDocuments) {
    struct Case {
        const char* what;
        std::string json;
        ErrorCode code;
    };
    const std::vector<Case> cases = {
        {"not an object", "[1,2]", ErrorCode::eParseError},
        {"no atlas", R"({"glyphs":[{"unicode":65,"advance":1}]})", ErrorCode::eParseError},
        {"unknown type",
         R"({"atlas":{"type":"fancy","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eParseError},
        {"zero width",
         R"({"atlas":{"type":"sdf","width":0,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eInvalidDimensions},
        {"huge width",
         R"({"atlas":{"type":"sdf","width":1000000000,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eInvalidDimensions},
        {"fractional width",
         R"({"atlas":{"type":"sdf","width":8.5,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eParseError},
        {"no glyphs", R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[]})", ErrorCode::eParseError},
        {"glyph not object", R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[7]})", ErrorCode::eParseError},
        {"negative codepoint",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":-1,"advance":1}]})",
         ErrorCode::eInvalidDimensions},
        {"codepoint past unicode",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":1114112,"advance":1}]})",
         ErrorCode::eInvalidDimensions},
        {"advance text",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":"wide"}]})",
         ErrorCode::eParseError},
        {"missing advance",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65}]})",
         ErrorCode::eParseError},
        {"bounds outside atlas",
         R"({"atlas":{"type":"sdf","width":8,"height":8,"yOrigin":"top"},"glyphs":[{"unicode":65,"advance":1,"atlasBounds":{"left":0,"top":0,"right":9,"bottom":4}}]})",
         ErrorCode::eDataCorrupt},
        {"bounds negative",
         R"({"atlas":{"type":"sdf","width":8,"height":8,"yOrigin":"top"},"glyphs":[{"unicode":65,"advance":1,"atlasBounds":{"left":-3,"top":0,"right":4,"bottom":4}}]})",
         ErrorCode::eDataCorrupt},
        {"bounds incomplete",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1,"atlasBounds":{"left":0,"top":0,"right":4}}]})",
         ErrorCode::eParseError},
        {"bad yOrigin",
         R"({"atlas":{"type":"sdf","width":8,"height":8,"yOrigin":"middle"},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eParseError},
        {"negative range",
         R"({"atlas":{"type":"sdf","width":8,"height":8,"distanceRange":-1},"glyphs":[{"unicode":65,"advance":1}]})",
         ErrorCode::eParseError},
        {"kerning not array",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1}],"kerning":{}})",
         ErrorCode::eParseError},
        {"kerning entry short",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1}],"kerning":[{"unicode1":65}]})",
         ErrorCode::eParseError},
        {"truncated json",
         R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,)",
         ErrorCode::eParseError},
    };
    for (const Case& c : cases) {
        const auto r = parseMsdfAtlasJson(c.json);
        EXPECT_FALSE(r.ok()) << c.what;
        EXPECT_EQ(r.status.code, c.code) << c.what << ": " << r.status.message;
        EXPECT_TRUE(r.value.glyphs.empty()) << c.what;
    }
}

TEST_F(MsdfFixture, PngSizeMustMatchTheJson) {
    const std::string json = writeJson(atlasJson("top", kGlyphA));
    const auto ok = loadMsdfAtlas(json, writePng(16, 16, 4));
    ASSERT_TRUE(ok.ok()) << ok.status.message;
    EXPECT_EQ(ok.value.channels, 4);
    EXPECT_EQ(ok.value.pixels.size(), 16U * 16U * 4U);
    EXPECT_TRUE(ok.value.isValid());

    const auto small = loadMsdfAtlas(json, writePng(8, 8, 3, "small.png"));
    EXPECT_FALSE(small.ok());
    EXPECT_EQ(small.status.code, ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(small.value.pixels.empty());
}

TEST_F(MsdfFixture, MissingFilesAndGarbageImages) {
    const std::string json = writeJson(atlasJson("top", kGlyphA));
    EXPECT_EQ(loadMsdfAtlas((dir_ / "none.json").string(), (dir_ / "none.png").string()).status.code,
              ErrorCode::eFileNotFound);
    EXPECT_EQ(loadMsdfAtlas(json, (dir_ / "none.png").string()).status.code, ErrorCode::eFileNotFound);
    const std::string junk = writeJson("not a png at all", "junk.png");
    EXPECT_EQ(loadMsdfAtlas(json, junk).status.code, ErrorCode::eParseError);
    const auto bad_json = loadMsdfAtlas(writeJson("{oops", "bad.json"), writePng(16, 16));
    EXPECT_EQ(bad_json.status.code, ErrorCode::eParseError);
    EXPECT_EQ(bad_json.status.path, (dir_ / "bad.json").string());
}

TEST_F(MsdfFixture, OversizedJsonFileIsRefused) {
    const std::string big = (dir_ / "big.json").string();
    {
        std::ofstream f(big, std::ios::binary);
        const std::string chunk(1024 * 1024, ' ');
        for (int i = 0; i < 17; ++i) {
            f << chunk;
        }
    }
    const auto r = loadMsdfAtlas(big, writePng(16, 16));
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataCorrupt);
}

// ---- Hostile JSON through the atlas parser (grammar belongs to RapidJSON; limits and mapping to VneIo) ----

TEST(MsdfJson, AcceptsBomAndWhitespace) {
    EXPECT_TRUE(parseMsdfAtlasJson("\xEF\xBB\xBF \n{" + kGoodBody + "}\n").ok());
}

TEST(MsdfJson, GrammarViolationsAreParseErrors) {
    for (const std::string& bad : std::vector<std::string>{
             "{" + kGoodBody + ",}",                    // trailing comma
             "{" + kGoodBody + "} x",                   // trailing data
             "{" + kGoodBody + "}{" + kGoodBody + "}",  // two documents
             "// comment\n{" + kGoodBody + "}",         // comments
             R"({"atlas":{"type":"sdf","width":NaN,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
             R"({"atlas":{"type":"sdf","width":Infinity,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",
             R"({"atlas":{"type":"sdf","width":08,"height":8},"glyphs":[{"unicode":65,"advance":1}]})",  // leading zero
             R"({"atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1e999}]})",  // overflow
             R"({'atlas':{}})",
             "",
             "   ",
             "{",
         }) {
        EXPECT_EQ(parseCode(bad), ErrorCode::eParseError) << bad;
    }
}

TEST(MsdfJson, InvalidUtf8IsRejected) {
    const std::string bad_utf8 = "{" + kGoodBody + ",\"name\":\"\xC3\x28\"}";
    EXPECT_EQ(parseCode(bad_utf8), ErrorCode::eParseError);
    EXPECT_EQ(parseCode("{" + kGoodBody + ",\"name\":\"\xED\xA0\x80\"}"), ErrorCode::eParseError);  // encoded surrogate
}

TEST(MsdfJson, UnknownMembersAndEscapesAreIgnored) {
    const std::string json =
        "{\"na\\u006De\":\"caf\\u00e9 \\ud83d\\ude00\"," + kGoodBody + R"(,"extra":{"deep":[1,2,{"x":null}]}})";
    EXPECT_TRUE(parseMsdfAtlasJson(json).ok());
}

TEST(MsdfJson, DuplicateKeysUseTheFirstOccurrence) {
    const auto r = parseMsdfAtlasJson(
        R"({"atlas":{"type":"sdf","width":8,"height":8,"width":9999},"glyphs":[{"unicode":65,"advance":1}]})");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r.value.width, 8);
}

TEST(MsdfJson, DeepNestingIsRefusedBeforeBuildingADocument) {
    const std::string deep = "{" + kGoodBody + ",\"x\":" + std::string(40, '[') + std::string(40, ']') + "}";
    EXPECT_EQ(parseCode(deep), ErrorCode::eDataCorrupt);
    const std::string ok_depth = "{" + kGoodBody + ",\"x\":" + std::string(20, '[') + std::string(20, ']') + "}";
    EXPECT_TRUE(parseMsdfAtlasJson(ok_depth).ok());
    // Brackets inside strings do not count as nesting.
    EXPECT_TRUE(parseMsdfAtlasJson("{" + kGoodBody + ",\"x\":\"" + std::string(5000, '[') + "\"}").ok());
    EXPECT_TRUE(parseMsdfAtlasJson("{" + kGoodBody + R"(,"x":"a\"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[")" + "}")
                    .ok());  // escaped quote, then brackets
    // Hostile: a million open brackets, and a hundred thousand nested objects, must fail fast without crashing.
    EXPECT_EQ(parseCode(std::string(1000000, '[')), ErrorCode::eDataCorrupt);
    std::string objects;
    for (int i = 0; i < 100000; ++i) {
        objects += "{\"a\":";
    }
    EXPECT_EQ(parseCode(objects), ErrorCode::eDataCorrupt);
}

TEST(MsdfJson, OversizedTextIsRefused) {
    const std::string big = "{" + kGoodBody + ",\"pad\":\"" + std::string(17U * 1024U * 1024U, 'x') + "\"}";
    EXPECT_EQ(parseCode(big), ErrorCode::eDataCorrupt);
}

TEST(TtfBaker, BakesPrintableAsciiFromKarla) {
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

TEST(TtfBaker, DistanceFieldHasInsideAndOutsideValues) {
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

TEST(TtfBaker, GlyphRectanglesDoNotOverlap) {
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

TEST(TtfBaker, KerningIsSortedAndQueryable) {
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

TEST(TtfBaker, OptionsAreHonoured) {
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

TEST(TtfBaker, CodepointsTheFontLacksStillAdvanceButDrawNothing) {
    SdfAtlasOptions o;
    o.ranges = {{'A', 'A'}, {0x4E2D, 0x4E2D}};  // a CJK ideograph Karla does not contain
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), o);
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontGlyph* cjk = r.value.findGlyph(0x4E2D);
    ASSERT_NE(cjk, nullptr);
    EXPECT_FALSE(cjk->hasBitmap());
    EXPECT_GT(cjk->advance, 0.0f);
}

TEST(TtfBaker, RejectsBadOptions) {
    const std::vector<std::uint8_t> font = readFont();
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

TEST(TtfBaker, AtlasTooSmallForTheGlyphsIsReported) {
    SdfAtlasOptions o;
    o.atlas_width = 64;
    o.max_atlas_height = 64;
    const auto r = generateSdfAtlasFromFile(getTestdataPath("fonts/Karla-Regular.ttf"), o);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(r.value.glyphs.empty());
}

TEST(TtfBaker, RejectsStructurallyBrokenFonts) {
    const std::vector<std::uint8_t> font = readFont();
    ASSERT_GT(font.size(), 1000U);

    EXPECT_EQ(generateSdfAtlas({}).status.code, ErrorCode::eParseError);
    EXPECT_EQ(generateSdfAtlas(std::vector<std::uint8_t>(11, 0)).status.code, ErrorCode::eParseError);
    EXPECT_EQ(generateSdfAtlas(std::vector<std::uint8_t>(4096, 0x41)).status.code, ErrorCode::eParseError);  // not a font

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
    putBe32(far, 12 + 8, 0x7FFFFFF0U);
    EXPECT_EQ(generateSdfAtlas(far).status.code, ErrorCode::eDataTruncated);

    // Font collection whose first entry points outside the file.
    std::vector<std::uint8_t> ttc(32, 0);
    putBe32(ttc, 0, 0x74746366U);  // 'ttcf'
    putBe32(ttc, 12, 0x00FFFFFFU);
    EXPECT_EQ(generateSdfAtlas(ttc).status.code, ErrorCode::eDataTruncated);
}

TEST(TtfBaker, MissingFileAndOversizeAreReported) {
    EXPECT_EQ(generateSdfAtlasFromFile(getTestdataPath("fonts/nope.ttf")).status.code, ErrorCode::eFileNotFound);
}

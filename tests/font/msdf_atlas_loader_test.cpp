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
 * @file msdf_atlas_loader_test.cpp
 * @brief findMsdfAtlas(), parseMsdfAtlasJson() and loadMsdfAtlas(): a real msdf-atlas-gen atlas and hostile JSON.
 */

#include "test_support.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/image/image.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::font;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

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

const std::string kGoodBody = R"("atlas":{"type":"sdf","width":8,"height":8},"glyphs":[{"unicode":65,"advance":1}])";

ErrorCode parseCode(const std::string& json) {
    return parseMsdfAtlasJson(json).status.code;
}

class MsdfAtlasLoaderTest : public TempDirTest {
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

}  // namespace

TEST_F(MsdfAtlasLoaderTest, LoadsNotoSansFromMsdfAtlasGen) {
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

TEST_F(MsdfAtlasLoaderTest, ToImageRoundTrips) {
    const auto r =
        loadMsdfAtlas(getTestdataPath("fonts/noto_sans_regular.json"), getTestdataPath("fonts/noto_sans_regular.png"));
    ASSERT_TRUE(r.ok());
    const vne::io::image::Image img = r.value.toImage();
    ASSERT_FALSE(img.isEmpty());
    EXPECT_EQ(img.getWidth(), 1024);
    EXPECT_EQ(img.getChannels(), 4);
    EXPECT_EQ(FontAtlas{}.toImage().isEmpty(), true);  // invalid atlas gives an empty image
}

TEST_F(MsdfAtlasLoaderTest, RequiresBothFiles) {
    const MsdfAtlasPaths ok = findMsdfAtlas(getTestdataPath("fonts"), "noto_sans_regular");
    EXPECT_TRUE(ok.is_available);
    EXPECT_NE(ok.json_path.find("noto_sans_regular.json"), std::string::npos);
    EXPECT_FALSE(findMsdfAtlas(getTestdataPath("fonts"), "nope").is_available);
    EXPECT_FALSE(findMsdfAtlas(getTestdataPath("fonts_missing_dir"), "noto_sans_regular").is_available);
}

TEST_F(MsdfAtlasLoaderTest, BottomOriginIsConvertedToTopLeft) {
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

TEST_F(MsdfAtlasLoaderTest, TopOriginKeepsRowsAsGiven) {
    const std::string glyph = R"({"unicode":66,"advance":0.5,"atlasBounds":{"left":1,"bottom":9,"right":5,"top":3}})";
    const auto r = parseMsdfAtlasJson(atlasJson("top", glyph));
    ASSERT_TRUE(r.ok()) << r.status.message;
    const FontGlyph* g = r.value.findGlyph('B');
    ASSERT_NE(g, nullptr);
    EXPECT_EQ(g->atlas_top, 3.0f);
    EXPECT_EQ(g->atlas_bottom, 9.0f);
}

TEST_F(MsdfAtlasLoaderTest, KerningIsSortedAndLooksUp) {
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

TEST_F(MsdfAtlasLoaderTest, GlyphsAreSortedAndDuplicatesRejected) {
    const std::string unsorted = R"({"unicode":90,"advance":1},{"unicode":65,"advance":1},{"unicode":66,"advance":1})";
    const auto r = parseMsdfAtlasJson(atlasJson("top", unsorted));
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r.value.glyphs.front().codepoint, 65U);
    EXPECT_EQ(r.value.glyphs.back().codepoint, 90U);

    const auto dup = parseMsdfAtlasJson(atlasJson("top", R"({"unicode":65,"advance":1},{"unicode":65,"advance":2})"));
    EXPECT_FALSE(dup.ok());
    EXPECT_EQ(dup.status.code, ErrorCode::eDataCorrupt);
}

TEST_F(MsdfAtlasLoaderTest, RejectsBadDocuments) {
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

TEST_F(MsdfAtlasLoaderTest, PngSizeMustMatchTheJson) {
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

TEST_F(MsdfAtlasLoaderTest, MissingFilesAndGarbageImages) {
    const std::string json = writeJson(atlasJson("top", kGlyphA));
    EXPECT_EQ(loadMsdfAtlas((dir_ / "none.json").string(), (dir_ / "none.png").string()).status.code,
              ErrorCode::eFileNotFound);
    EXPECT_EQ(loadMsdfAtlas(json, (dir_ / "none.png").string()).status.code, ErrorCode::eFileNotFound);
    const std::string junk = writeJson("not a png at all", "junk.png");
    // The image loader's own status comes through, so a corrupt PNG and running out of memory stay distinct.
    const auto garbage = loadMsdfAtlas(json, junk);
    EXPECT_EQ(garbage.status.code, ErrorCode::eParseError);
    EXPECT_EQ(garbage.status.path, junk);
    EXPECT_TRUE(garbage->pixels.empty());
    const auto bad_json = loadMsdfAtlas(writeJson("{oops", "bad.json"), writePng(16, 16));
    EXPECT_EQ(bad_json.status.code, ErrorCode::eParseError);
    EXPECT_EQ(bad_json.status.path, (dir_ / "bad.json").string());
}

TEST_F(MsdfAtlasLoaderTest, OversizedJsonFileIsRefused) {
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

TEST_F(MsdfAtlasLoaderTest, AcceptsBomAndWhitespace) {
    EXPECT_TRUE(parseMsdfAtlasJson("\xEF\xBB\xBF \n{" + kGoodBody + "}\n").ok());
}

TEST_F(MsdfAtlasLoaderTest, GrammarViolationsAreParseErrors) {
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

TEST_F(MsdfAtlasLoaderTest, InvalidUtf8IsRejected) {
    const std::string bad_utf8 = "{" + kGoodBody + ",\"name\":\"\xC3\x28\"}";
    EXPECT_EQ(parseCode(bad_utf8), ErrorCode::eParseError);
    EXPECT_EQ(parseCode("{" + kGoodBody + ",\"name\":\"\xED\xA0\x80\"}"), ErrorCode::eParseError);  // encoded surrogate
}

TEST_F(MsdfAtlasLoaderTest, UnknownMembersAndEscapesAreIgnored) {
    const std::string json =
        "{\"na\\u006De\":\"caf\\u00e9 \\ud83d\\ude00\"," + kGoodBody + R"(,"extra":{"deep":[1,2,{"x":null}]}})";
    EXPECT_TRUE(parseMsdfAtlasJson(json).ok());
}

TEST_F(MsdfAtlasLoaderTest, DuplicateKeysUseTheFirstOccurrence) {
    const auto r = parseMsdfAtlasJson(
        R"({"atlas":{"type":"sdf","width":8,"height":8,"width":9999},"glyphs":[{"unicode":65,"advance":1}]})");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r.value.width, 8);
}

TEST_F(MsdfAtlasLoaderTest, DeepNestingIsRefusedBeforeBuildingADocument) {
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

TEST_F(MsdfAtlasLoaderTest, OversizedTextIsRefused) {
    const std::string big = "{" + kGoodBody + ",\"pad\":\"" + std::string(17U * 1024U * 1024U, 'x') + "\"}";
    EXPECT_EQ(parseCode(big), ErrorCode::eDataCorrupt);
}

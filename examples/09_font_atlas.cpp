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
 * @file 10_font_atlas.cpp
 * @brief Example 10: bake an SDF atlas from a TTF and load an msdf-atlas-gen atlas.
 */

#include "example_utils.h"

#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"

#include <string>

namespace vne::io::examples {

int runFontAtlasExample();

int runFontAtlasExample() {
    LoggingGuard logging_guard;
    const std::string fonts = std::string(VNEIO_TESTDATA_DIR) + "/fonts";

    printSection("Bake a signed distance field atlas from a TTF (trusted fonts only)");
    font::SdfAtlasOptions options;
    options.em_pixels = 40.0f;
    options.padding = 5;
    const auto baked = font::generateSdfAtlasFromFile(fonts + "/Karla-Regular.ttf", options);
    if (!check(baked.ok(), "bake Karla-Regular.ttf")) {
        printStatus(baked.status);
        return 1;
    }
    const font::FontAtlas& atlas = baked.value;
    VNE_LOG_INFO << "  atlas " << atlas.width << "x" << atlas.height << ", " << atlas.glyphs.size() << " glyphs, "
                 << atlas.kerning.size() << " kerning pairs, distance range " << atlas.distance_range << " px";
    VNE_LOG_INFO << "  line height " << atlas.metrics.line_height << " em, ascender " << atlas.metrics.ascender
                 << ", descender " << atlas.metrics.descender << ", cap height " << atlas.metrics.cap_height;
    const font::FontGlyph* a = atlas.findGlyph('A');
    if (!check(a != nullptr && a->hasBitmap(), "glyph 'A' has a bitmap")) {
        return 1;
    }
    VNE_LOG_INFO << "  'A': advance " << a->advance << " em, atlas box (" << a->atlas_left << "," << a->atlas_top
                 << ")-(" << a->atlas_right << "," << a->atlas_bottom << ")";
    VNE_LOG_INFO << "  kerning 'A','V' = " << atlas.kerningBetween('A', 'V') << " em";

    const std::string png = tmpPath("font_atlas_sdf.png");
    vne::io::image::Image image = atlas.toImage();
    if (!check(!image.isEmpty() && image.saveToFile(png, "png"), ("wrote " + png).c_str())) {
        return 1;
    }

    printSection("Load an atlas generated offline by msdf-atlas-gen");
    const auto loaded = font::loadMsdfAtlas(fonts + "/noto_sans_regular.json", fonts + "/noto_sans_regular.png");
    if (!check(loaded.ok(), "load noto_sans_regular")) {
        printStatus(loaded.status);
        return 1;
    }
    const font::FontAtlas& noto = loaded.value;
    VNE_LOG_INFO << "  type " << static_cast<int>(noto.type) << " (5 = mtsdf), " << noto.width << "x" << noto.height
                 << " px, " << noto.channels << " channels, " << noto.glyphs.size() << " glyphs, distance range "
                 << noto.distance_range;
    const font::FontGlyph* h = noto.findGlyph('H');
    if (!check(h != nullptr, "glyph 'H' present")) {
        return 1;
    }
    VNE_LOG_INFO << "  'H': advance " << h->advance << " em, atlas box (" << h->atlas_left << "," << h->atlas_top
                 << ")-(" << h->atlas_right << "," << h->atlas_bottom << ")";
    const font::MsdfAtlasPaths paths = font::findMsdfAtlas(fonts, "noto_sans_regular");
    return check(paths.is_available, "findMsdfAtlas sees both files") ? 0 : 1;
}

}  // namespace vne::io::examples

int main() {
    return vne::io::examples::runFontAtlasExample();
}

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
 * @file 09_font_atlas.cpp
 * @brief Example 09: generate an SDF atlas from a TTF at run time, and load an atlas made offline by msdf-atlas-gen.
 *
 * Usage: 09_FontAtlas [font.ttf]   (default: testdata/fonts/Karla-Regular.ttf; use trusted fonts only)
 */

#include "example_utils.h"

#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"
#include "vertexnova/io/image/image.h"

#include <string>

namespace {

void printGlyph(const vne::io::font::FontAtlas& atlas, char character) {
    if (const vne::io::font::FontGlyph* g = atlas.findGlyph(static_cast<unsigned char>(character))) {
        VNE_LOG_INFO << "  '" << character << "': advance " << g->advance << " em, atlas box (" << g->atlas_left << ", "
                     << g->atlas_top << ") - (" << g->atlas_right << ", " << g->atlas_bottom << ")";
    } else {
        VNE_LOG_INFO << "  '" << character << "': not in the atlas";
    }
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;
    const std::string ttf = examples::inputPath(argc, argv, "fonts/Karla-Regular.ttf");

    examples::printSection("Generate a signed distance field atlas from a TTF");
    font::SdfAtlasOptions options;
    options.em_pixels = 40.0f;
    options.padding = 5;
    const auto generated = font::generateSdfAtlasFromFile(ttf, options);
    if (!examples::succeeded(generated.status, "generateSdfAtlasFromFile " + ttf)) {
        return 1;
    }
    const font::FontAtlas& sdf = *generated;
    VNE_LOG_INFO << "  " << sdf.width << " x " << sdf.height << " px, " << sdf.glyphs.size() << " glyphs, "
                 << sdf.kerning.size() << " kerning pairs, line height " << sdf.metrics.line_height << " em";
    printGlyph(sdf, 'A');
    VNE_LOG_INFO << "  kerning between 'A' and 'V': " << sdf.kerningBetween('A', 'V') << " em";
    const std::string png = examples::outputPath("font_atlas_sdf.png");
    if (!examples::succeeded(image::saveImage(png, sdf.toImage()), "saveImage " + png)) {
        return 1;
    }

    examples::printSection("Load an msdf-atlas-gen atlas (JSON layout + PNG bitmap)");
    const font::MsdfAtlasPaths paths = font::findMsdfAtlas(examples::testdataPath("fonts"), "noto_sans_regular");
    if (!examples::check(paths.is_available, "noto_sans_regular.json and .png exist")) {
        return 1;
    }
    const auto loaded = font::loadMsdfAtlas(paths.json_path, paths.png_path);
    if (!examples::succeeded(loaded.status, "loadMsdfAtlas")) {
        return 1;
    }
    VNE_LOG_INFO << "  " << loaded->width << " x " << loaded->height << " px, " << loaded->channels << " channels, "
                 << loaded->glyphs.size() << " glyphs, distance range " << loaded->distance_range << " px";
    printGlyph(*loaded, 'H');
    return 0;
}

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
 * @file probe_font.cpp
 * @brief Package consumer: exercises vne::io::font.
 */

#include "probes.h"

#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"

#include <string>

bool probeFont(const std::string& testdata, std::string& report) {
    const auto atlas = vne::io::font::generateSdfAtlasFromFile(testdata + "/fonts/Karla-Regular.ttf");
    const auto loaded = vne::io::font::loadMsdfAtlas(testdata + "/fonts/noto_sans_regular.json",
                                                     testdata + "/fonts/noto_sans_regular.png");
    report = "font: baked " + std::to_string(atlas.value.glyphs.size()) + " glyphs, loaded "
             + std::to_string(loaded.value.glyphs.size());
    return atlas.ok() && loaded.ok();
}

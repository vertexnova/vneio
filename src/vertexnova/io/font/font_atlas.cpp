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
 * @file font_atlas.cpp
 * @brief FontAtlas lookups and validation.
 */

#include "vertexnova/io/font/font_atlas.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace vne::io::font {

const FontGlyph* FontAtlas::findGlyph(std::uint32_t codepoint) const noexcept {
    const auto it = std::lower_bound(glyphs.begin(), glyphs.end(), codepoint, [](const FontGlyph& g, std::uint32_t cp) {
        return g.codepoint < cp;
    });
    return (it != glyphs.end() && it->codepoint == codepoint) ? &*it : nullptr;
}

float FontAtlas::kerningBetween(std::uint32_t first, std::uint32_t second) const noexcept {
    const auto it = std::lower_bound(kerning.begin(),
                                     kerning.end(),
                                     std::pair{first, second},
                                     [](const KerningPair& k, const std::pair<std::uint32_t, std::uint32_t>& key) {
                                         return std::pair{k.first, k.second} < key;
                                     });
    return (it != kerning.end() && it->first == first && it->second == second) ? it->advance : 0.0f;
}

bool FontAtlas::isValid() const noexcept {
    if (width <= 0 || height <= 0 || channels < 1 || channels > 4 || glyphs.empty()) {
        return false;
    }
    const std::size_t expected =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * static_cast<std::size_t>(channels);
    if (pixels.size() != expected) {
        return false;
    }
    for (std::size_t i = 1; i < glyphs.size(); ++i) {
        if (glyphs[i - 1].codepoint >= glyphs[i].codepoint) {
            return false;  // not strictly ascending: unsorted or duplicate
        }
    }
    const auto w = static_cast<float>(width);
    const auto h = static_cast<float>(height);
    return std::all_of(glyphs.begin(), glyphs.end(), [&](const FontGlyph& g) {
        return !g.hasBitmap()
               || (g.atlas_left >= 0.0f && g.atlas_top >= 0.0f && g.atlas_right <= w && g.atlas_bottom <= h);
    });
}

vne::io::image::Image FontAtlas::toImage() const {
    if (!isValid()) {
        return {};
    }
    return {pixels.data(), width, height, channels};
}

}  // namespace vne::io::font

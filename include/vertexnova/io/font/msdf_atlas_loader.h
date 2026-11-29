#pragma once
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
 * @file msdf_atlas_loader.h
 * @brief Loads a glyph atlas written by msdf-atlas-gen (JSON layout + PNG bitmap).
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/load_request.h"

#include <string>
#include <string_view>

namespace vne::io::font {

/** @brief JSON and PNG file names of an atlas that were both found on disk. */
struct MsdfAtlasPaths {
    std::string json_path;
    std::string png_path;
    bool is_available = false;
};

/**
 * @brief Looks for "<dir>/<basename>.json" and "<dir>/<basename>.png".
 * @return Both paths and @c is_available = true only when both files exist.
 */
[[nodiscard]] VNEIO_API MsdfAtlasPaths findMsdfAtlas(const std::string& dir, const std::string& basename);

/**
 * @brief Parses msdf-atlas-gen JSON text into a FontAtlas without pixels (width/height come from the JSON).
 *
 * Accepts `atlas{type,distanceRange,size,width,height,yOrigin}`, `metrics{emSize,lineHeight,ascender,descender,
 * underlineY,underlineThickness}`, `glyphs[]{unicode,advance,planeBounds,atlasBounds}` and `kerning[]{unicode1,
 * unicode2,advance}`. Missing optional fields are 0. A bottom-left atlas (@c yOrigin "bottom") is converted to the
 * top-left convention of FontGlyph. Everything is checked: sizes up to 16384, finite numbers, atlas bounds inside the
 * atlas, unique codepoints, at most 200000 glyphs and 4,000,000 kerning pairs. Errors: eParseError (malformed JSON
 * or a wrong field), eInvalidDimensions, eDataCorrupt (limits, duplicate codepoints, bounds outside the atlas).
 */
[[nodiscard]] VNEIO_API vne::io::LoadResult<FontAtlas> parseMsdfAtlasJson(std::string_view json_text);

/**
 * @brief Loads the JSON layout and the PNG bitmap, and checks that the PNG matches the size the JSON declares.
 *
 * Errors: eFileNotFound, eDataCorrupt (file larger than 16 MiB), the parse errors above, and eInvalidDimensions when
 * the PNG size differs from the JSON's.
 * @note Thread safety: the function holds no state; call it from any thread.
 */
[[nodiscard]] VNEIO_API vne::io::LoadResult<FontAtlas> loadMsdfAtlas(const std::string& json_path,
                                                                     const std::string& png_path);

}  // namespace vne::io::font

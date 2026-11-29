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
 * @file ttf_sdf_baker.h
 * @brief Rasterizes a TrueType/OpenType font into a single-channel signed distance field atlas at run time.
 *
 * Uses stb_truetype. **Trusted fonts only**: stb_truetype does no range checking of the offsets inside a font file,
 * so a malicious font can make it read memory it should not. VneIo checks the table directory, sizes and glyph counts
 * up front, which rejects truncated and inconsistent files, but that is not a security guarantee. Do not bake fonts
 * you did not ship or vet.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/load_request.h"

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace vne::io::font {

/** @brief Inclusive codepoint range. */
struct CodepointRange {
    std::uint32_t first = 0;
    std::uint32_t last = 0;
};

/** @brief Bake settings; the defaults give a 1024-wide atlas of printable ASCII at 44 px per em. */
struct SdfBakeOptions {
    float em_pixels = 44.0f;  //!< Glyph size, 4 to 512.
    int padding = 6;          //!< Distance-field margin around each glyph in pixels, 1 to 32.
    std::vector<CodepointRange> ranges = {{32U, 126U}};  //!< Codepoints to bake (at most 20000 in total).
    int atlas_width = 1024;                              //!< 64 to 8192.
    int max_atlas_height = 2048;                         //!< The atlas height is the next power of two that fits.
    bool include_kerning = true;                         //!< Fill FontAtlas::kerning from the font's kern table.
};

/**
 * @brief Bakes the glyphs of @p ttf into an atlas of type FontAtlasType::eSdf (1 channel, 128 on the outline).
 *
 * Plane bounds are y up (top above bottom), in em. Codepoints the font lacks get the font's "missing glyph" metrics
 * and no bitmap, so they still advance the pen.
 * Errors: eInvalidArgument (bad options), eParseError (not a font, or an inconsistent table directory),
 * eDataTruncated (a table runs past the end), eOutOfMemory, eInvalidDimensions (glyphs do not fit
 * @c max_atlas_height).
 */
[[nodiscard]] VNEIO_API vne::io::LoadResult<FontAtlas> bakeSdfAtlas(std::span<const std::uint8_t> ttf,
                                                                    const SdfBakeOptions& options = {});

/** @brief Reads @p path (at most 64 MiB) and bakes it. Adds eFileNotFound to the errors above. */
[[nodiscard]] VNEIO_API vne::io::LoadResult<FontAtlas> loadTtfSdfAtlas(const std::string& path,
                                                                       const SdfBakeOptions& options = {});

}  // namespace vne::io::font

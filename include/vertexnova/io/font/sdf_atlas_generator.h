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
 * @file sdf_atlas_generator.h
 * @brief Rasterizes a TrueType font into a single-channel signed distance field atlas at run time.
 *
 * **Trusted fonts only**: stb_truetype does no range checking of the offsets inside a font file, so a malicious font
 * can make it read memory it should not. VneIo checks the table directory, sizes and glyph counts up front, which
 * rejects truncated and inconsistent files, but that is not a security guarantee.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/font/font_atlas.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vne::io::font {

/** @brief Inclusive codepoint range. */
struct CodepointRange {
    std::uint32_t first = 0;
    std::uint32_t last = 0;
};

/** @name SdfAtlasOptions defaults */
///@{
inline constexpr float kDefaultSdfEmPixels = 44.0f;
inline constexpr int kDefaultSdfPadding = 6;
inline constexpr std::uint32_t kFirstPrintableAscii = 32U;
inline constexpr std::uint32_t kLastPrintableAscii = 126U;
inline constexpr int kDefaultAtlasWidth = 1024;
inline constexpr int kDefaultMaxAtlasHeight = 2048;
///@}

/** @brief Generation settings; the defaults give a 1024-wide atlas of printable ASCII at 44 px per em. */
struct SdfAtlasOptions {
    float em_pixels = kDefaultSdfEmPixels;  //!< Glyph size, 4 to 512.
    int padding = kDefaultSdfPadding;       //!< Distance-field margin around each glyph in pixels, 1 to 32.
    std::vector<CodepointRange> ranges = {{kFirstPrintableAscii, kLastPrintableAscii}};  //!< At most 20000 in total.
    int atlas_width = kDefaultAtlasWidth;                                                //!< 64 to 8192.
    int max_atlas_height = kDefaultMaxAtlasHeight;  //!< The atlas height is the next power of two that fits.
    bool should_include_kerning = true;             //!< Fill FontAtlas::kerning from the font's kern table.
};

/**
 * @brief Rasterizes the glyphs of @p ttf into an atlas of type FontAtlasType::eSdf (1 channel, 128 on the outline).
 *
 * Plane bounds are y up (top above bottom), in em. Codepoints the font lacks get the font's "missing glyph" metrics
 * and no bitmap, so they still advance the pen.
 * Errors: eInvalidArgument (bad options), eParseError (not a font, or an inconsistent table directory),
 * eDataTruncated (a table runs past the end), eOutOfMemory, eInvalidDimensions (glyphs do not fit
 * @c max_atlas_height).
 */
[[nodiscard]] VNEIO_API vne::io::Result<FontAtlas> generateSdfAtlas(std::span<const std::uint8_t> ttf,
                                                                    const SdfAtlasOptions& options = {});

/** @brief Reads the TTF file at @p path (at most 64 MiB) and calls generateSdfAtlas(). Adds eFileNotFound. */
[[nodiscard]] VNEIO_API vne::io::Result<FontAtlas> generateSdfAtlasFromFile(const std::string& path,
                                                                            const SdfAtlasOptions& options = {});

}  // namespace vne::io::font

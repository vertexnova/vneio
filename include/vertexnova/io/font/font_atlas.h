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
 * @file font_atlas.h
 * @brief Glyph atlases: the data model (FontAtlas), a loader for msdf-atlas-gen output and a TTF signed-distance baker.
 *
 * A FontAtlas is plain CPU data (no GPU types). It is produced either by loading an atlas generated offline with
 * msdf-atlas-gen (loadMsdfAtlas) or by rasterizing a TTF at run time (bakeSdfAtlas, **trusted fonts only**:
 * stb_truetype does no range checking of the offsets inside a font file, so a malicious font can make it read memory
 * it should not. VneIo checks the table directory, sizes and glyph counts up front, which rejects truncated and
 * inconsistent files, but that is not a security guarantee).
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/load_request.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vne::io::font {

// ---- data model ------------------------------------------------------------------------------------------

/** @brief How glyph shapes are encoded in the atlas pixels (the values msdf-atlas-gen writes in `atlas.type`). */
enum class FontAtlasType : std::uint8_t {
    eHardMask = 0,  //!< Binary coverage.
    eSoftMask = 1,  //!< Anti-aliased coverage.
    eSdf = 2,       //!< Single-channel signed distance field (128 on the outline).
    ePsdf = 3,      //!< Perpendicular distance field.
    eMsdf = 4,      //!< Multi-channel (RGB) distance field.
    eMtsdf = 5,     //!< Multi-channel plus true distance in alpha.
};

/**
 * @brief One glyph.
 *
 * Plane bounds are in em units relative to the pen position and baseline and are stored exactly as the file gives
 * them (msdf-atlas-gen writes y up, @c top above @c bottom; some generators write y down). Atlas bounds are in atlas
 * pixels with the origin at the top-left (@c top <= @c bottom), whatever the file's @c yOrigin was.
 */
struct FontGlyph {
    std::uint32_t codepoint = 0;  //!< Unicode scalar value.
    float advance = 0.0f;         //!< Pen advance in em.
    float plane_left = 0.0f;
    float plane_bottom = 0.0f;
    float plane_right = 0.0f;
    float plane_top = 0.0f;
    float atlas_left = 0.0f;
    float atlas_top = 0.0f;
    float atlas_right = 0.0f;
    float atlas_bottom = 0.0f;

    /** @brief False for glyphs that draw nothing (space). */
    [[nodiscard]] bool hasBitmap() const noexcept { return atlas_right > atlas_left && atlas_bottom > atlas_top; }
};

/** @brief Vertical metrics, in em unless noted. Fields a file does not provide stay 0. */
struct FontMetrics {
    float em_size_px = 0.0f;  //!< Atlas pixels per em.
    float line_height = 0.0f;
    float ascender = 0.0f;
    float descender = 0.0f;  //!< Negative below the baseline.
    float underline_y = 0.0f;
    float underline_thickness = 0.0f;
    float cap_height = 0.0f;  //!< Height of a capital letter (0 when unknown).
};

/** @brief Extra advance (em) applied between two codepoints. */
struct KerningPair {
    std::uint32_t first = 0;
    std::uint32_t second = 0;
    float advance = 0.0f;
};

/** @brief Glyph atlas. Pixels are row-major, top row first, @c channels bytes per pixel. */
struct VNEIO_API FontAtlas {
    FontAtlasType type = FontAtlasType::eSdf;
    float distance_range = 0.0f;  //!< Atlas pixels the distance field spans edge to edge.
    int width = 0;
    int height = 0;
    int channels = 0;
    std::vector<std::uint8_t> pixels;
    FontMetrics metrics;
    std::vector<FontGlyph> glyphs;     //!< Sorted by codepoint, no duplicates.
    std::vector<KerningPair> kerning;  //!< Sorted by (first, second).

    /** @brief The glyph for @p codepoint, or nullptr. */
    [[nodiscard]] const FontGlyph* findGlyph(std::uint32_t codepoint) const noexcept;

    /** @brief Kerning advance between two codepoints in em (0 when there is no pair). */
    [[nodiscard]] float kerningBetween(std::uint32_t first, std::uint32_t second) const noexcept;

    /** @brief Size, pixel buffer and glyph table are consistent (see parseMsdfAtlasJson for what is checked). */
    [[nodiscard]] bool isValid() const noexcept;

    /** @brief Copy of the pixels as an Image (for saving as PNG or converting channels). Empty if invalid. */
    [[nodiscard]] vne::io::image::Image toImage() const;
};

// ---- msdf-atlas-gen loader -------------------------------------------------------------------------------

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
 * @threadsafe The function holds no state; call it from any thread.
 */
[[nodiscard]] VNEIO_API vne::io::LoadResult<FontAtlas> loadMsdfAtlas(const std::string& json_path,
                                                                     const std::string& png_path);

// ---- TTF to SDF baker ------------------------------------------------------------------------------------

/** @brief Inclusive codepoint range. */
struct CodepointRange {
    std::uint32_t first = 0;
    std::uint32_t last = 0;
};

/** @name SdfBakeOptions defaults */
///@{
inline constexpr float kDefaultSdfEmPixels = 44.0f;
inline constexpr int kDefaultSdfPadding = 6;
inline constexpr std::uint32_t kFirstPrintableAscii = 32U;
inline constexpr std::uint32_t kLastPrintableAscii = 126U;
inline constexpr int kDefaultAtlasWidth = 1024;
inline constexpr int kDefaultMaxAtlasHeight = 2048;
///@}

/** @brief Bake settings; the defaults give a 1024-wide atlas of printable ASCII at 44 px per em. */
struct SdfBakeOptions {
    float em_pixels = kDefaultSdfEmPixels;  //!< Glyph size, 4 to 512.
    int padding = kDefaultSdfPadding;       //!< Distance-field margin around each glyph in pixels, 1 to 32.
    std::vector<CodepointRange> ranges = {{kFirstPrintableAscii, kLastPrintableAscii}};  //!< At most 20000 in total.
    int atlas_width = kDefaultAtlasWidth;                                                //!< 64 to 8192.
    int max_atlas_height = kDefaultMaxAtlasHeight;  //!< The atlas height is the next power of two that fits.
    bool should_include_kerning = true;             //!< Fill FontAtlas::kerning from the font's kern table.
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

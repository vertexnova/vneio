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
 * @brief Glyph atlas data model: signed-distance-field glyph bitmaps plus the metrics to place them.
 *
 * A FontAtlas is plain CPU data (no GPU types). It is produced either by loading an atlas generated offline with
 * msdf-atlas-gen (loadMsdfAtlas) or by rasterizing a TTF at run time (bakeSdfAtlas).
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/image/image.h"

#include <cstdint>
#include <vector>

namespace vne::io::font {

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

    /** @brief Size, pixel buffer and glyph table are consistent (see msdf_atlas_loader.h for what is checked). */
    [[nodiscard]] bool isValid() const noexcept;

    /** @brief Copy of the pixels as an Image (for saving as PNG or converting channels). Empty if invalid. */
    [[nodiscard]] vne::image::Image toImage() const;
};

}  // namespace vne::io::font

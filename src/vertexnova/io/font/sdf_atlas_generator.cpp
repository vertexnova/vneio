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
 * @file sdf_atlas_generator.cpp
 * @brief TTF/OTF to signed distance field atlas, using stb_truetype.
 *
 * STBTT_STATIC gives every stbtt_* function internal linkage in this translation unit, so VneIo's copy cannot
 * clash with another copy of stb_truetype in the same program.
 */

#include "vertexnova/io/font/sdf_atlas_generator.h"

#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/status.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <limits>
#include <new>
#include <system_error>
#include <utility>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace {

using vne::io::font::FontGlyph;
using vne::io::font::SdfAtlasOptions;

constexpr std::size_t kMaxFontBytes = 64U * 1024U * 1024U;
constexpr std::size_t kMaxCodepoints = 20000U;
constexpr std::uint32_t kMaxCodepoint = 0x10FFFFU;
constexpr int kMaxGlyphSide = 4096;
constexpr std::size_t kMaxKerningGlyphs = 1024U;  // pair lookups grow with the square
constexpr int kOnEdgeValue = 128;

// Big-endian field decoding and the sfnt table directory layout (OpenType spec, "Organization of an OpenType Font").
constexpr unsigned kByteBits = 8U;
constexpr std::size_t kTagBytes = 4U;
constexpr std::uint64_t kSfntHeaderBytes = 12U;
constexpr std::uint64_t kCollectionHeaderBytes = 16U;
constexpr std::uint64_t kCollectionFirstFontField = 12U;
constexpr std::uint64_t kTableRecordBytes = 16U;
constexpr std::uint64_t kRecordOffsetField = 8U;
constexpr std::uint64_t kRecordLengthField = 12U;
constexpr std::uint32_t kMaxTables = 128U;
constexpr std::uint32_t kTrueTypeVersion = 0x00010000U;
constexpr std::uint64_t kHeadMinBytes = 54U;
constexpr std::uint64_t kHheaMinBytes = 36U;
constexpr std::uint64_t kMaxpMinBytes = 6U;
constexpr std::uint64_t kCmapMinBytes = 4U;

// Option limits.
constexpr float kMinEmPixels = 4.0f;
constexpr float kMaxEmPixels = 512.0f;
constexpr int kMaxPadding = 32;
constexpr int kMinAtlasSide = 64;
constexpr int kMaxAtlasWidth = 8192;
constexpr int kMaxAtlasHeight = 16384;

using vne::io::ErrorCode;

[[nodiscard]] vne::io::Status fail(ErrorCode code, std::string message) {
    return vne::io::Status::create(code, std::move(message), {}, "SdfAtlasGenerator");
}

[[nodiscard]] std::uint32_t be16(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << kByteBits) | p[1];
}

[[nodiscard]] std::uint32_t be32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << (3U * kByteBits))
           | (static_cast<std::uint32_t>(p[1]) << (2U * kByteBits)) | (static_cast<std::uint32_t>(p[2]) << kByteBits)
           | p[3];
}

[[nodiscard]] std::uint32_t tag(const char (&t)[kTagBytes + 1U]) noexcept {
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(t[0])) << (3U * kByteBits))
           | (static_cast<std::uint32_t>(static_cast<unsigned char>(t[1])) << (2U * kByteBits))
           | (static_cast<std::uint32_t>(static_cast<unsigned char>(t[2])) << kByteBits)
           | static_cast<std::uint32_t>(static_cast<unsigned char>(t[3]));
}

struct Table {
    std::uint64_t offset = 0;
    std::uint64_t length = 0;
    bool is_present = false;
};

/**
 * Checks the first font's table directory before stb_truetype sees it: known sfnt version, directory inside the
 * file, every table inside the file, and the tables stb_truetype needs present with their minimum sizes. Returns
 * the font's start offset in @p font_offset.
 */
[[nodiscard]] vne::io::Status validateSfnt(std::span<const std::uint8_t> data, std::uint32_t& font_offset) {
    if (data.size() < kSfntHeaderBytes) {
        return fail(ErrorCode::eParseError, "too small to be a font");
    }
    const std::uint8_t* d = data.data();
    std::uint64_t base = 0;
    if (be32(d) == tag("ttcf")) {
        if (data.size() < kCollectionHeaderBytes) {
            return fail(ErrorCode::eDataTruncated, "font collection header is truncated");
        }
        base = be32(d + kCollectionFirstFontField);  // first font of the collection
        if (base + kSfntHeaderBytes > data.size()) {
            return fail(ErrorCode::eDataTruncated, "font collection entry lies past the end of the file");
        }
    }
    const std::uint32_t version = be32(d + base);
    if (version != kTrueTypeVersion && version != tag("OTTO") && version != tag("true") && version != tag("typ1")) {
        return fail(ErrorCode::eParseError, "not a TrueType/OpenType font (unknown sfnt version)");
    }
    const std::uint32_t num_tables = be16(d + base + 4U);
    if (num_tables == 0U || num_tables > kMaxTables) {
        return fail(ErrorCode::eParseError, "implausible table count " + std::to_string(num_tables));
    }
    const std::uint64_t dir_end = base + kSfntHeaderBytes + kTableRecordBytes * num_tables;
    if (dir_end > data.size()) {
        return fail(ErrorCode::eDataTruncated, "table directory runs past the end of the file");
    }

    Table cmap, head, hhea, hmtx, maxp, glyf, loca, cff;
    for (std::uint32_t i = 0; i < num_tables; ++i) {
        const std::uint8_t* rec = d + base + kSfntHeaderBytes + kTableRecordBytes * i;
        const std::uint64_t offset = be32(rec + kRecordOffsetField);
        const std::uint64_t length = be32(rec + kRecordLengthField);
        if (offset + length > data.size()) {
            return fail(ErrorCode::eDataTruncated, "a font table runs past the end of the file");
        }
        const std::uint32_t t = be32(rec);
        Table* slot = t == tag("cmap")   ? &cmap
                      : t == tag("head") ? &head
                      : t == tag("hhea") ? &hhea
                      : t == tag("hmtx") ? &hmtx
                      : t == tag("maxp") ? &maxp
                      : t == tag("glyf") ? &glyf
                      : t == tag("loca") ? &loca
                      : t == tag("CFF ") ? &cff
                                         : nullptr;
        if (slot != nullptr) {
            *slot = Table{offset, length, true};
        }
    }
    if (!cmap.is_present || !head.is_present || !hhea.is_present || !hmtx.is_present || !maxp.is_present) {
        return fail(ErrorCode::eParseError, "font lacks a required table (cmap, head, hhea, hmtx or maxp)");
    }
    if (!(cff.is_present || (glyf.is_present && loca.is_present))) {
        return fail(ErrorCode::eParseError, "font has no glyph outlines (glyf+loca or CFF)");
    }
    if (head.length < kHeadMinBytes || hhea.length < kHheaMinBytes || maxp.length < kMaxpMinBytes
        || cmap.length < kCmapMinBytes) {
        return fail(ErrorCode::eDataTruncated, "a required font table is too short");
    }
    font_offset = static_cast<std::uint32_t>(base);
    return vne::io::Status::okStatus();
}

[[nodiscard]] vne::io::Status validateOptions(const SdfAtlasOptions& o) {
    if (!(o.em_pixels >= kMinEmPixels && o.em_pixels <= kMaxEmPixels)) {
        return fail(ErrorCode::eInvalidArgument, "em_pixels must be between 4 and 512");
    }
    if (o.padding < 1 || o.padding > kMaxPadding) {
        return fail(ErrorCode::eInvalidArgument, "padding must be between 1 and 32");
    }
    if (o.atlas_width < kMinAtlasSide || o.atlas_width > kMaxAtlasWidth || o.max_atlas_height < kMinAtlasSide
        || o.max_atlas_height > kMaxAtlasHeight) {
        return fail(ErrorCode::eInvalidArgument, "atlas size out of range (width 64-8192, max height 64-16384)");
    }
    if (o.ranges.empty()) {
        return fail(ErrorCode::eInvalidArgument, "no codepoint ranges");
    }
    return vne::io::Status::okStatus();
}

struct RasterizedGlyph {
    FontGlyph glyph;
    int glyph_index = 0;
    std::vector<std::uint8_t> field;
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
};

[[nodiscard]] std::uint32_t nextPowerOfTwo(std::uint32_t value) noexcept {
    std::uint32_t result = 1;
    while (result < value) {
        result <<= 1U;
    }
    return result;
}

}  // namespace

namespace vne::io::font {

vne::io::Result<FontAtlas> generateSdfAtlas(std::span<const std::uint8_t> ttf, const SdfAtlasOptions& options) {
    vne::io::Result<FontAtlas> result;
    try {
        if (vne::io::Status st = validateOptions(options); !st.ok()) {
            result.status = std::move(st);
            return result;
        }
        if (ttf.size() > kMaxFontBytes) {
            result.status = fail(ErrorCode::eDataCorrupt, "font larger than 64 MiB");
            return result;
        }
        // Collect the codepoints: sorted, unique, bounded.
        std::vector<std::uint32_t> codepoints;
        for (const CodepointRange& r : options.ranges) {
            if (r.first > r.last || r.last > kMaxCodepoint) {
                result.status = fail(ErrorCode::eInvalidArgument, "invalid codepoint range");
                return result;
            }
            if (static_cast<std::uint64_t>(r.last) - r.first + 1U + codepoints.size() > kMaxCodepoints) {
                result.status = fail(ErrorCode::eInvalidArgument, "more than 20000 codepoints requested");
                return result;
            }
            for (std::uint32_t cp = r.first; cp <= r.last; ++cp) {
                codepoints.push_back(cp);
            }
        }
        std::sort(codepoints.begin(), codepoints.end());
        codepoints.erase(std::unique(codepoints.begin(), codepoints.end()), codepoints.end());

        std::uint32_t font_offset = 0;
        if (vne::io::Status st = validateSfnt(ttf, font_offset); !st.ok()) {
            result.status = std::move(st);
            return result;
        }
        stbtt_fontinfo info{};
        if (stbtt_InitFont(&info, ttf.data(), static_cast<int>(font_offset)) == 0) {
            result.status = fail(ErrorCode::eParseError, "stb_truetype could not read the font");
            return result;
        }

        const float em = options.em_pixels;
        const float scale = stbtt_ScaleForMappingEmToPixels(&info, em);
        // The field spans 0..255 across 2 * padding pixels, with kOnEdgeValue on the outline.
        const float field_per_pixel = static_cast<float>(kOnEdgeValue) / static_cast<float>(options.padding);

        std::vector<RasterizedGlyph> rasterized_glyphs;
        rasterized_glyphs.reserve(codepoints.size());
        for (const std::uint32_t cp : codepoints) {
            RasterizedGlyph entry;
            entry.glyph.codepoint = cp;
            entry.glyph_index = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
            int advance = 0;
            int left_bearing = 0;
            stbtt_GetGlyphHMetrics(&info, entry.glyph_index, &advance, &left_bearing);
            entry.glyph.advance = static_cast<float>(advance) * scale / em;
            if (entry.glyph_index != 0) {  // codepoints the font lacks keep their advance but get no bitmap
                int w = 0;
                int h = 0;
                int x_offset = 0;
                int y_offset = 0;
                unsigned char* field = stbtt_GetGlyphSDF(&info,
                                                         scale,
                                                         entry.glyph_index,
                                                         options.padding,
                                                         static_cast<unsigned char>(kOnEdgeValue),
                                                         field_per_pixel,
                                                         &w,
                                                         &h,
                                                         &x_offset,
                                                         &y_offset);
                if (field != nullptr) {
                    if (w > 0 && h > 0 && w <= kMaxGlyphSide && h <= kMaxGlyphSide) {
                        entry.width = w;
                        entry.height = h;
                        entry.field.assign(field, field + static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
                        // stb offsets are y down from the baseline; plane bounds are y up.
                        entry.glyph.plane_left = static_cast<float>(x_offset) / em;
                        entry.glyph.plane_right = static_cast<float>(x_offset + w) / em;
                        entry.glyph.plane_top = -static_cast<float>(y_offset) / em;
                        entry.glyph.plane_bottom = -static_cast<float>(y_offset + h) / em;
                    }
                    stbtt_FreeSDF(field, nullptr);
                }
            }
            rasterized_glyphs.push_back(std::move(entry));
        }

        // Shelf packing with a 1 pixel gap, left to right, top to bottom.
        int pen_x = 0;
        int pen_y = 0;
        int row_height = 0;
        for (RasterizedGlyph& entry : rasterized_glyphs) {
            if (entry.width == 0) {
                continue;
            }
            if (entry.width > options.atlas_width) {
                result.status = fail(ErrorCode::eInvalidDimensions, "a glyph is wider than the atlas");
                return result;
            }
            if (pen_x + entry.width + 1 > options.atlas_width) {
                pen_x = 0;
                pen_y += row_height + 1;
                row_height = 0;
            }
            entry.x = pen_x;
            entry.y = pen_y;
            pen_x += entry.width + 1;
            row_height = std::max(row_height, entry.height);
        }
        const std::uint32_t needed = nextPowerOfTwo(static_cast<std::uint32_t>(pen_y + row_height + 1));
        if (needed > static_cast<std::uint32_t>(options.max_atlas_height)) {
            result.status = fail(ErrorCode::eInvalidDimensions, "glyphs do not fit max_atlas_height");
            return result;
        }

        FontAtlas atlas;
        atlas.type = FontAtlasType::eSdf;
        atlas.width = options.atlas_width;
        atlas.height = static_cast<int>(needed);
        atlas.channels = 1;
        atlas.metrics.em_size_px = em;
        atlas.distance_range = static_cast<float>(2 * options.padding);
        atlas.pixels.assign(static_cast<std::size_t>(atlas.width) * static_cast<std::size_t>(atlas.height), 0);
        for (RasterizedGlyph& entry : rasterized_glyphs) {
            if (entry.width > 0) {
                for (int row = 0; row < entry.height; ++row) {
                    std::memcpy(
                        atlas.pixels.data()
                            + static_cast<std::size_t>(entry.y + row) * static_cast<std::size_t>(atlas.width)
                            + static_cast<std::size_t>(entry.x),
                        entry.field.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(entry.width),
                        static_cast<std::size_t>(entry.width));
                }
                entry.glyph.atlas_left = static_cast<float>(entry.x);
                entry.glyph.atlas_top = static_cast<float>(entry.y);
                entry.glyph.atlas_right = static_cast<float>(entry.x + entry.width);
                entry.glyph.atlas_bottom = static_cast<float>(entry.y + entry.height);
            }
            atlas.glyphs.push_back(entry.glyph);
        }

        int ascent = 0;
        int descent = 0;
        int line_gap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
        atlas.metrics.ascender = static_cast<float>(ascent) * scale / em;
        atlas.metrics.descender = static_cast<float>(descent) * scale / em;
        atlas.metrics.line_height = static_cast<float>(ascent - descent + line_gap) * scale / em;
        int x0 = 0;
        int y0 = 0;
        int x1 = 0;
        int y1 = 0;
        if (stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1) != 0 && y1 > 0) {
            atlas.metrics.cap_height = static_cast<float>(y1) * scale / em;
        }

        if (options.should_include_kerning && rasterized_glyphs.size() <= kMaxKerningGlyphs) {
            for (const RasterizedGlyph& a : rasterized_glyphs) {
                if (a.glyph_index == 0) {
                    continue;
                }
                for (const RasterizedGlyph& b : rasterized_glyphs) {
                    if (b.glyph_index == 0) {
                        continue;
                    }
                    const int k = stbtt_GetGlyphKernAdvance(&info, a.glyph_index, b.glyph_index);
                    if (k != 0) {
                        atlas.kerning.push_back(
                            KerningPair{a.glyph.codepoint, b.glyph.codepoint, static_cast<float>(k) * scale / em});
                    }
                }
            }
        }

        result.value = std::move(atlas);
        result.status = vne::io::Status::okStatus();
        return result;
    } catch (const std::bad_alloc&) {
        result.value = FontAtlas{};
        result.status = fail(ErrorCode::eOutOfMemory, "out of memory");
        return result;
    } catch (const std::exception& e) {
        result.value = FontAtlas{};
        result.status = fail(ErrorCode::eUnknown, std::string("unexpected error: ") + e.what());
        return result;
    }
}

vne::io::Result<FontAtlas> generateSdfAtlasFromFile(const std::string& path, const SdfAtlasOptions& options) {
    vne::io::Result<FontAtlas> result;
    try {
        std::error_code ec;
        const std::uintmax_t size = std::filesystem::file_size(path, ec);
        if (!ec && size > kMaxFontBytes) {
            result.status =
                vne::io::Status::create(ErrorCode::eDataCorrupt, "font larger than 64 MiB", path, "SdfAtlasGenerator");
            return result;
        }
        std::vector<std::uint8_t> bytes;
        const vne::io::Status read = vne::io::binaryio::readFile(path, bytes);
        if (!read.ok()) {
            result.status = read;
            return result;
        }
        result = generateSdfAtlas(bytes, options);
        if (!result.ok()) {
            result.status.path = path;
        }
        return result;
    } catch (const std::bad_alloc&) {
        result.value = FontAtlas{};
        result.status = vne::io::Status::create(ErrorCode::eOutOfMemory, "out of memory", path, "SdfAtlasGenerator");
        return result;
    }
}

}  // namespace vne::io::font

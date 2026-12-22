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
 * @brief FontAtlas lookups and validation, and the msdf-atlas-gen JSON + PNG atlas loader.
 */

#include "vertexnova/io/font/font_atlas.h"

#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

namespace {

/** Largest magnitude below which every integer is exact in a double (2^53 is about 9.007e15). */
constexpr double kMaxExactInteger = 9.0e15;
constexpr std::array<unsigned char, 3> kUtf8Bom = {0xEF, 0xBB, 0xBF};
/** lineHeight, ascender, descender, underlineY, underlineThickness. */
constexpr std::size_t kMetricFieldCount = 5U;

using vne::io::font::FontAtlasType;

constexpr std::size_t kMaxFileBytes = 16U * 1024U * 1024U;
constexpr int kMaxAtlasSide = 16384;
constexpr std::size_t kMaxGlyphs = 200000U;
constexpr std::size_t kMaxKerningPairs = 4000000U;
constexpr std::uint32_t kMaxCodepoint = 0x10FFFFU;
/** Atlas bounds may stick out by half a pixel: msdf-atlas-gen places edges on pixel centres. */
constexpr double kBoundsTolerance = 0.5;

using JsonValue = rapidjson::Value;

/** Deepest array/object nesting accepted; the atlas schema needs 4. */
constexpr int kMaxJsonDepth = 32;

struct Failure {
    vne::io::ErrorCode code;
    std::string message;
};

[[nodiscard]] Failure bad(std::string message, vne::io::ErrorCode code = vne::io::ErrorCode::eParseError) {
    return Failure{code, std::move(message)};
}

/** Reads a finite number member; @p required controls whether a missing member is an error. */
[[nodiscard]] bool readNumber(const JsonValue& object, const char* key, bool required, double& out, Failure& err) {
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd()) {
        if (required) {
            err = bad(std::string("missing number \"") + key + "\"");
        }
        return !required;
    }
    if (!it->value.IsNumber() || !std::isfinite(it->value.GetDouble())) {
        err = bad(std::string("\"") + key + "\" must be a finite number");
        return false;
    }
    out = it->value.GetDouble();
    return true;
}

[[nodiscard]] bool readInt(
    const JsonValue& object, const char* key, std::int64_t lo, std::int64_t hi, std::int64_t& out, Failure& err) {
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsNumber()) {
        err = bad(std::string("\"") + key + "\" must be an integer");
        return false;
    }
    const double d = it->value.GetDouble();
    // Whole numbers only; the range check also keeps the cast below defined.
    if (!std::isfinite(d) || d != std::floor(d) || d < -kMaxExactInteger || d > kMaxExactInteger) {
        err = bad(std::string("\"") + key + "\" must be an integer");
        return false;
    }
    const auto value = static_cast<std::int64_t>(d);
    if (value < lo || value > hi) {
        err = bad(std::string("\"") + key + "\" out of range", vne::io::ErrorCode::eInvalidDimensions);
        return false;
    }
    out = value;
    return true;
}

struct Bounds {
    double left = 0, top = 0, right = 0, bottom = 0;
};

[[nodiscard]] bool readBounds(const JsonValue& glyph, const char* key, bool& present, Bounds& out, Failure& err) {
    const auto it = glyph.FindMember(key);
    present = it != glyph.MemberEnd();
    if (!present) {
        return true;
    }
    if (!it->value.IsObject()) {
        err = bad(std::string("\"") + key + "\" must be an object");
        return false;
    }
    return readNumber(it->value, "left", true, out.left, err) && readNumber(it->value, "top", true, out.top, err)
           && readNumber(it->value, "right", true, out.right, err)
           && readNumber(it->value, "bottom", true, out.bottom, err);
}

/** True when arrays/objects nest deeper than @p max_depth. Counts brackets outside strings only. */
[[nodiscard]] bool nestsDeeperThan(std::string_view text, int max_depth) {
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
        } else if (c == '"') {
            in_string = true;
        } else if (c == '[' || c == '{') {
            if (++depth > max_depth) {
                return true;
            }
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return false;
}

[[nodiscard]] bool parseType(const std::string& name, FontAtlasType& out) {
    static constexpr std::pair<const char*, FontAtlasType> kTypes[] = {
        {"hardmask", FontAtlasType::eHardMask},
        {"softmask", FontAtlasType::eSoftMask},
        {"sdf", FontAtlasType::eSdf},
        {"psdf", FontAtlasType::ePsdf},
        {"msdf", FontAtlasType::eMsdf},
        {"mtsdf", FontAtlasType::eMtsdf},
    };
    for (const auto& [label, type] : kTypes) {
        if (name == label) {
            out = type;
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::string readWholeFile(const std::string& path, vne::io::Status& status) {
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (!ec && size > kMaxFileBytes) {
        status =
            vne::io::Status::make(vne::io::ErrorCode::eDataCorrupt, "file larger than 16 MiB", path, "MsdfAtlasLoader");
        return {};
    }
    std::vector<std::uint8_t> bytes;
    status = vne::io::binaryio::readFile(path, bytes);
    if (!status.ok()) {
        return {};
    }
    return {bytes.begin(), bytes.end()};
}

}  // namespace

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

MsdfAtlasPaths findMsdfAtlas(const std::string& dir, const std::string& basename) {
    MsdfAtlasPaths paths;
    std::filesystem::path base(dir);
    paths.json_path = (base / (basename + ".json")).string();
    paths.png_path = (base / (basename + ".png")).string();
    std::error_code ec;
    paths.is_available =
        std::filesystem::is_regular_file(paths.json_path, ec) && std::filesystem::is_regular_file(paths.png_path, ec);
    return paths;
}

vne::io::Result<FontAtlas> parseMsdfAtlasJson(std::string_view json_text) {
    vne::io::Result<FontAtlas> result;
    Failure err{vne::io::ErrorCode::eParseError, {}};
    auto fail = [&](const Failure& f) {
        result.value = FontAtlas{};
        result.status = vne::io::Status::make(f.code, f.message, {}, "MsdfAtlasLoader");
        return result;
    };
    if (json_text.size() > kMaxFileBytes) {
        return fail(bad("JSON larger than 16 MiB", vne::io::ErrorCode::eDataCorrupt));
    }
    // Skip a UTF-8 byte order mark: some editors add one and RapidJSON's plain Parse() would reject it.
    if (json_text.size() >= kUtf8Bom.size() && static_cast<unsigned char>(json_text[0]) == kUtf8Bom[0]
        && static_cast<unsigned char>(json_text[1]) == kUtf8Bom[1]
        && static_cast<unsigned char>(json_text[2]) == kUtf8Bom[2]) {
        json_text.remove_prefix(kUtf8Bom.size());
    }
    // Destroying a very deeply nested document recurses, so refuse it before building one.
    if (nestsDeeperThan(json_text, kMaxJsonDepth)) {
        return fail(bad("JSON nests deeper than " + std::to_string(kMaxJsonDepth) + " levels",
                        vne::io::ErrorCode::eDataCorrupt));
    }
    rapidjson::Document doc;
    const std::string text(json_text);  // Parse() needs a terminating NUL
    doc.Parse<rapidjson::kParseValidateEncodingFlag>(text.c_str());
    if (doc.HasParseError()) {
        return fail(bad(std::string(rapidjson::GetParseError_En(doc.GetParseError())) + " at byte "
                        + std::to_string(doc.GetErrorOffset())));
    }
    const JsonValue& root = doc;
    if (!root.IsObject()) {
        return fail(bad("top level must be an object"));
    }

    FontAtlas atlas;
    const auto atlas_it = root.FindMember("atlas");
    if (atlas_it == root.MemberEnd() || !atlas_it->value.IsObject()) {
        return fail(bad("missing \"atlas\" object"));
    }
    const JsonValue* atlas_obj = &atlas_it->value;
    const auto type_it = atlas_obj->FindMember("type");
    if (type_it == atlas_obj->MemberEnd() || !type_it->value.IsString()
        || !parseType(type_it->value.GetString(), atlas.type)) {
        return fail(bad("\"atlas.type\" must be hardmask, softmask, sdf, psdf, msdf or mtsdf"));
    }
    std::int64_t width = 0;
    std::int64_t height = 0;
    if (!readInt(*atlas_obj, "width", 1, kMaxAtlasSide, width, err)
        || !readInt(*atlas_obj, "height", 1, kMaxAtlasSide, height, err)) {
        return fail(err);
    }
    atlas.width = static_cast<int>(width);
    atlas.height = static_cast<int>(height);
    double distance_range = 0.0;
    if (!readNumber(*atlas_obj, "distanceRange", false, distance_range, err) || distance_range < 0.0) {
        return fail(err.message.empty() ? bad("\"atlas.distanceRange\" must not be negative") : err);
    }
    atlas.distance_range = static_cast<float>(distance_range);
    double size = 0.0;
    if (!readNumber(*atlas_obj, "size", false, size, err) || size < 0.0) {
        return fail(err.message.empty() ? bad("\"atlas.size\" must not be negative") : err);
    }
    atlas.metrics.em_size_px = static_cast<float>(size);

    bool origin_bottom = false;
    if (const auto origin = atlas_obj->FindMember("yOrigin"); origin != atlas_obj->MemberEnd()) {
        const std::string_view value = origin->value.IsString() ? origin->value.GetString() : std::string_view{};
        if (value != "top" && value != "bottom") {
            return fail(bad("\"atlas.yOrigin\" must be \"top\" or \"bottom\""));
        }
        origin_bottom = value == "bottom";
    }

    if (const auto metrics_it = root.FindMember("metrics"); metrics_it != root.MemberEnd()) {
        const JsonValue* metrics = &metrics_it->value;
        if (!metrics->IsObject()) {
            return fail(bad("\"metrics\" must be an object"));
        }
        double v[kMetricFieldCount] = {};
        if (!readNumber(*metrics, "lineHeight", false, v[0], err) || !readNumber(*metrics, "ascender", false, v[1], err)
            || !readNumber(*metrics, "descender", false, v[2], err)
            || !readNumber(*metrics, "underlineY", false, v[3], err)
            || !readNumber(*metrics, "underlineThickness", false, v[4], err)) {
            return fail(err);
        }
        atlas.metrics.line_height = static_cast<float>(v[0]);
        atlas.metrics.ascender = static_cast<float>(v[1]);
        atlas.metrics.descender = static_cast<float>(v[2]);
        atlas.metrics.underline_y = static_cast<float>(v[3]);
        atlas.metrics.underline_thickness = static_cast<float>(v[4]);
    }

    const auto glyphs_it = root.FindMember("glyphs");
    if (glyphs_it == root.MemberEnd() || !glyphs_it->value.IsArray() || glyphs_it->value.Empty()) {
        return fail(bad("\"glyphs\" must be a non-empty array"));
    }
    const JsonValue* glyphs = &glyphs_it->value;
    if (glyphs->Size() > kMaxGlyphs) {
        return fail(bad("too many glyphs", vne::io::ErrorCode::eDataCorrupt));
    }
    atlas.glyphs.reserve(glyphs->Size());
    const auto w = static_cast<double>(atlas.width);
    const auto h = static_cast<double>(atlas.height);
    for (const JsonValue& g : glyphs->GetArray()) {
        if (!g.IsObject()) {
            return fail(bad("each glyph must be an object"));
        }
        std::int64_t unicode = 0;
        if (!readInt(g, "unicode", 0, kMaxCodepoint, unicode, err)) {
            return fail(err);
        }
        FontGlyph glyph;
        glyph.codepoint = static_cast<std::uint32_t>(unicode);
        double advance = 0.0;
        if (!readNumber(g, "advance", true, advance, err)) {
            return fail(err);
        }
        glyph.advance = static_cast<float>(advance);

        Bounds plane;
        Bounds atlas_b;
        bool has_plane = false;
        bool has_atlas = false;
        if (!readBounds(g, "planeBounds", has_plane, plane, err)
            || !readBounds(g, "atlasBounds", has_atlas, atlas_b, err)) {
            return fail(err);
        }
        if (has_plane) {
            glyph.plane_left = static_cast<float>(plane.left);
            glyph.plane_bottom = static_cast<float>(plane.bottom);
            glyph.plane_right = static_cast<float>(plane.right);
            glyph.plane_top = static_cast<float>(plane.top);
        }
        if (has_atlas) {
            // Normalise to a top-left origin: a bottom-origin file counts rows from the bottom edge.
            double top = atlas_b.top;
            double bottom = atlas_b.bottom;
            if (origin_bottom) {
                top = h - atlas_b.top;
                bottom = h - atlas_b.bottom;
            }
            if (top > bottom) {
                std::swap(top, bottom);
            }
            const double left = std::min(atlas_b.left, atlas_b.right);
            const double right = std::max(atlas_b.left, atlas_b.right);
            if (left < -kBoundsTolerance || top < -kBoundsTolerance || right > w + kBoundsTolerance
                || bottom > h + kBoundsTolerance) {
                return fail(bad("glyph " + std::to_string(unicode) + " atlas bounds lie outside the atlas",
                                vne::io::ErrorCode::eDataCorrupt));
            }
            glyph.atlas_left = static_cast<float>(left);
            glyph.atlas_top = static_cast<float>(top);
            glyph.atlas_right = static_cast<float>(right);
            glyph.atlas_bottom = static_cast<float>(bottom);
        }
        atlas.glyphs.push_back(glyph);
    }
    std::sort(atlas.glyphs.begin(), atlas.glyphs.end(), [](const FontGlyph& a, const FontGlyph& b) {
        return a.codepoint < b.codepoint;
    });
    for (std::size_t i = 1; i < atlas.glyphs.size(); ++i) {
        if (atlas.glyphs[i - 1].codepoint == atlas.glyphs[i].codepoint) {
            return fail(bad("duplicate glyph for codepoint " + std::to_string(atlas.glyphs[i].codepoint),
                            vne::io::ErrorCode::eDataCorrupt));
        }
    }

    if (const auto kerning_it = root.FindMember("kerning"); kerning_it != root.MemberEnd()) {
        const JsonValue* kerning = &kerning_it->value;
        if (!kerning->IsArray()) {
            return fail(bad("\"kerning\" must be an array"));
        }
        if (kerning->Size() > kMaxKerningPairs) {
            return fail(bad("too many kerning pairs", vne::io::ErrorCode::eDataCorrupt));
        }
        atlas.kerning.reserve(kerning->Size());
        for (const JsonValue& k : kerning->GetArray()) {
            std::int64_t a = 0;
            std::int64_t b = 0;
            double advance = 0.0;
            if (!k.IsObject() || !readInt(k, "unicode1", 0, kMaxCodepoint, a, err)
                || !readInt(k, "unicode2", 0, kMaxCodepoint, b, err) || !readNumber(k, "advance", true, advance, err)) {
                return fail(err.message.empty() ? bad("each kerning entry must be an object") : err);
            }
            atlas.kerning.push_back(
                KerningPair{static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b), static_cast<float>(advance)});
        }
        std::sort(atlas.kerning.begin(), atlas.kerning.end(), [](const KerningPair& x, const KerningPair& y) {
            return std::pair{x.first, x.second} < std::pair{y.first, y.second};
        });
    }

    result.value = std::move(atlas);
    result.status = vne::io::Status::okStatus();
    return result;
}

vne::io::Result<FontAtlas> loadMsdfAtlas(const std::string& json_path, const std::string& png_path) {
    vne::io::Result<FontAtlas> result;
    try {
        vne::io::Status status;
        const std::string text = readWholeFile(json_path, status);
        if (!status.ok()) {
            result.status = status;
            return result;
        }
        result = parseMsdfAtlasJson(text);
        if (!result.ok()) {
            result.status.path = json_path;
            return result;
        }

        std::error_code ec;
        if (!std::filesystem::exists(png_path, ec)) {
            result.value = FontAtlas{};
            result.status = vne::io::Status::make(vne::io::ErrorCode::eFileNotFound,
                                                  "atlas image not found",
                                                  png_path,
                                                  "MsdfAtlasLoader");
            return result;
        }
        const vne::io::Result<vne::io::image::Image> decoded = vne::io::image::loadImage(png_path);
        if (!decoded.ok()) {
            result.value = FontAtlas{};
            result.status = vne::io::Status::make(vne::io::ErrorCode::eParseError,
                                                  "cannot decode the atlas image",
                                                  png_path,
                                                  "MsdfAtlasLoader");
            return result;
        }
        const vne::io::image::Image& image = decoded.value;
        FontAtlas& atlas = result.value;
        if (image.getWidth() != atlas.width || image.getHeight() != atlas.height) {
            const std::string message = "atlas image is " + std::to_string(image.getWidth()) + "x"
                                        + std::to_string(image.getHeight()) + " but the JSON declares "
                                        + std::to_string(atlas.width) + "x" + std::to_string(atlas.height);
            result.value = FontAtlas{};
            result.status =
                vne::io::Status::make(vne::io::ErrorCode::eInvalidDimensions, message, png_path, "MsdfAtlasLoader");
            return result;
        }
        atlas.channels = image.getChannels();
        atlas.pixels.assign(image.getData(),
                            image.getData()
                                + static_cast<std::size_t>(atlas.width) * static_cast<std::size_t>(atlas.height)
                                      * static_cast<std::size_t>(atlas.channels));
        result.status = vne::io::Status::okStatus();
        return result;
    } catch (const std::bad_alloc&) {
        result.value = FontAtlas{};
        result.status =
            vne::io::Status::make(vne::io::ErrorCode::eOutOfMemory, "out of memory", json_path, "MsdfAtlasLoader");
        return result;
    } catch (const std::exception& e) {
        result.value = FontAtlas{};
        result.status = vne::io::Status::make(vne::io::ErrorCode::eUnknown,
                                              std::string("unexpected error: ") + e.what(),
                                              json_path,
                                              "MsdfAtlasLoader");
        return result;
    }
}

}  // namespace vne::io::font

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
 * @file volume_utils.cpp
 * @brief Value range, windowing, archive variant lookup and dataset presets for volumes.
 */

#include "vertexnova/io/volume/volume_utils.h"

#include "vertexnova/io/common/paths.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>
#include <system_error>
#include <type_traits>

namespace {

using vne::io::volume::TarSliceVolumeLayout;
using vne::io::volume::Volume;

// Stanford volume rendering datasets and BrainWeb T1 phantom: published, fixed sizes.
constexpr int kStanfordSliceSide = 256;
constexpr float kStanfordSliceSpacingZ = 2.0f;
constexpr int kStanfordCtHeadSlices = 113;
constexpr int kStanfordMrBrainSlices = 109;
constexpr int kBrainWebWidth = 180;
constexpr int kBrainWebHeight = 216;
constexpr int kBrainWebDepth = 180;
constexpr double kMaxByteValue = 255.0;
using vne::io::volume::VolumePixelType;

/** Calls @p fn(static_cast<T>*) for the volume's scalar type; returns false for an unknown type. */
template<typename Fn>
bool visitScalarType(VolumePixelType type, Fn&& fn) {
    switch (type) {
        case VolumePixelType::eUint8:
            fn(std::uint8_t{});
            return true;
        case VolumePixelType::eInt8:
            fn(std::int8_t{});
            return true;
        case VolumePixelType::eUint16:
            fn(std::uint16_t{});
            return true;
        case VolumePixelType::eInt16:
            fn(std::int16_t{});
            return true;
        case VolumePixelType::eUint32:
            fn(std::uint32_t{});
            return true;
        case VolumePixelType::eInt32:
            fn(std::int32_t{});
            return true;
        case VolumePixelType::eFloat32:
            fn(float{});
            return true;
        case VolumePixelType::eFloat64:
            fn(double{});
            return true;
        default:
            return false;
    }
}

[[nodiscard]] bool scannable(const Volume& v) {
    return v.components == 1 && v.hasExactBufferSize() && v.voxelCount() > 0U;
}

template<typename T>
double readAs(const Volume& v, std::size_t i) {
    T value{};
    std::memcpy(&value, v.data.data() + i * sizeof(T), sizeof(T));
    return static_cast<double>(value);
}

TarSliceVolumeLayout stanfordSlices(const char* prefix, int depth) {
    TarSliceVolumeLayout layout;
    layout.member_prefix = prefix;
    layout.first_slice_index = 1;  // CThead.1 ... CThead.113
    layout.width = kStanfordSliceSide;
    layout.height = kStanfordSliceSide;
    layout.depth = depth;
    layout.pixel_type = VolumePixelType::eUint16;
    layout.big_endian = true;
    layout.spacing[0] = 1.0f;
    layout.spacing[1] = 1.0f;
    layout.spacing[2] = kStanfordSliceSpacingZ;
    return layout;
}

}  // namespace

namespace vne::io::volume {

std::optional<ValueRange> computeValueRange(const Volume& volume) {
    if (!scannable(volume)) {
        return std::nullopt;
    }
    const std::size_t count = volume.voxelCount();
    ValueRange range{std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    const bool is_known_type = visitScalarType(volume.pixel_type, [&](auto tag) {
        using T = decltype(tag);
        for (std::size_t i = 0; i < count; ++i) {
            const double value = readAs<T>(volume, i);
            if (std::isnan(value)) {
                continue;
            }
            range.min = std::min(range.min, value);
            range.max = std::max(range.max, value);
        }
    });
    if (!is_known_type || range.min > range.max) {
        return std::nullopt;
    }
    return range;
}

std::vector<std::uint8_t> windowToUint8(const Volume& volume, double low, double high) {
    if (!scannable(volume) || !(high > low) || !std::isfinite(low) || !std::isfinite(high)) {
        return {};
    }
    const std::size_t count = volume.voxelCount();
    std::vector<std::uint8_t> out(count);
    const double range = high - low;
    const bool is_known_type = visitScalarType(volume.pixel_type, [&](auto tag) {
        using T = decltype(tag);
        for (std::size_t i = 0; i < count; ++i) {
            // Divide first: (v - low) / range is exactly 0 and 1 at the window ends, whereas multiplying by a
            // precomputed 255 / range can land just below 255 and truncate to 254.
            const double t = (readAs<T>(volume, i) - low) / range * kMaxByteValue;
            out[i] = static_cast<std::uint8_t>(std::isnan(t) ? 0.0 : std::clamp(t, 0.0, kMaxByteValue));
        }
    });
    if (!is_known_type) {
        return {};
    }
    return out;
}

std::vector<std::uint8_t> autoWindowToUint8(const Volume& volume) {
    const std::optional<ValueRange> range = computeValueRange(volume);
    if (!range) {
        return {};
    }
    if (!(range->max > range->min)) {
        std::vector<std::uint8_t> flat(volume.voxelCount(), 0U);  // constant volume: all black
        return flat;
    }
    return windowToUint8(volume, range->min, range->max);
}

std::string resolveVolumeArchiveVariant(const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(path, ec)) {
        return path;
    }
    using vne::io::endsWithIgnoreCase;
    std::string alternative;
    if (endsWithIgnoreCase(path, ".tar.gz")) {
        alternative = path.substr(0U, path.size() - 3U);
    } else if (endsWithIgnoreCase(path, ".tar")) {
        alternative = path + ".gz";
    }
    if (!alternative.empty() && fs::exists(alternative, ec)) {
        return alternative;
    }
    return path;
}

namespace volume_presets {

TarSliceVolumeLayout stanfordCTHead() {
    return stanfordSlices("CThead.", kStanfordCtHeadSlices);
}

TarSliceVolumeLayout stanfordMRBrain() {
    return stanfordSlices("MRbrain.", kStanfordMrBrainSlices);
}

FlatVolumeLayout brainWebT1() {
    FlatVolumeLayout layout;
    layout.width = kBrainWebWidth;
    layout.height = kBrainWebHeight;
    layout.depth = kBrainWebDepth;
    layout.pixel_type = VolumePixelType::eUint8;
    return layout;
}

}  // namespace volume_presets

}  // namespace vne::io::volume

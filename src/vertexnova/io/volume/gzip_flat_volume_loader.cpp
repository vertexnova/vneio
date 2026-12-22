/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file gzip_flat_volume_loader.cpp
 * @brief Gzip-flat (.bin-gz) volume loader implementation.
 */

#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "gzip_flat_volume_reader.h"
#include "vertexnova/io/common/paths.h"

#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <system_error>
#include <vector>

namespace {

CREATE_VNE_LOGGER_CATEGORY("vne.io.image.gzip_flat_volume_loader")

[[nodiscard]] bool endsWithBinGz(const std::string& path) {
    return vne::io::endsWithIgnoreCase(path, ".bin-gz");
}

[[nodiscard]] std::size_t flatBytesPerVoxel(const vne::io::volume::VolumePixelType type) {
    switch (type) {
        case vne::io::volume::VolumePixelType::eUint8:
            return 1U;
        case vne::io::volume::VolumePixelType::eUint16:
            return 2U;
        case vne::io::volume::VolumePixelType::eFloat32:
            return 4U;
        default:
            return 0U;
    }
}

[[nodiscard]] bool parseDimensions(const std::string& token, vne::io::volume::FlatVolumeLayout& out_layout) {
    const std::size_t x1 = token.find('x');
    if (x1 == std::string::npos) {
        return false;
    }
    const std::size_t x2 = token.find('x', x1 + 1U);
    if (x2 == std::string::npos) {
        return false;
    }
    char* end = nullptr;
    const long w = std::strtol(token.c_str(), &end, 10);
    if (end == token.c_str()) {
        return false;
    }
    const long h = std::strtol(token.c_str() + x1 + 1U, &end, 10);
    if (end == token.c_str() + x1 + 1U) {
        return false;
    }
    const long d = std::strtol(token.c_str() + x2 + 1U, &end, 10);
    if (end == token.c_str() + x2 + 1U) {
        return false;
    }
    if (w <= 0 || h <= 0 || d <= 0 || w > static_cast<long>(INT_MAX) || h > static_cast<long>(INT_MAX)
        || d > static_cast<long>(INT_MAX)) {
        return false;
    }
    out_layout.width = static_cast<int>(w);
    out_layout.height = static_cast<int>(h);
    out_layout.depth = static_cast<int>(d);
    return true;
}

[[nodiscard]] bool isGzipFlatPath(const std::string& path) {
    return endsWithBinGz(path);
}

[[nodiscard]] bool readGzipUncompressedSize(const std::string& path, std::uint64_t& out_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    if (file.tellg() < 4) {
        return false;
    }
    file.seekg(-4, std::ios::end);
    std::uint32_t isize = 0U;
    file.read(reinterpret_cast<char*>(&isize), static_cast<std::streamsize>(sizeof(isize)));
    if (!file) {
        return false;
    }
    out_size = static_cast<std::uint64_t>(isize);
    return true;
}

[[nodiscard]] bool parseDimensionsFromFilename(const std::string& path, vne::io::volume::FlatVolumeLayout& out_layout) {
    const std::size_t slash = path.find_last_of("/\\");
    const std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1U);

    bool has_dims = false;
    for (std::size_t i = 0; i + 2U < name.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
            continue;
        }
        const std::size_t x1 = name.find('x', i);
        if (x1 == std::string::npos) {
            continue;
        }
        const std::size_t x2 = name.find('x', x1 + 1U);
        if (x2 == std::string::npos) {
            continue;
        }
        std::size_t end = x2 + 1U;
        while (end < name.size() && std::isdigit(static_cast<unsigned char>(name[end]))) {
            ++end;
        }
        const std::string token = name.substr(i, end - i);
        vne::io::volume::FlatVolumeLayout candidate = out_layout;
        if (parseDimensions(token, candidate)) {
            out_layout.width = candidate.width;
            out_layout.height = candidate.height;
            out_layout.depth = candidate.depth;
            has_dims = true;
            break;
        }
    }

    const std::string lower_name = vne::io::toLower(name);
    if (lower_name.find("uint8") != std::string::npos || lower_name.find("_u8") != std::string::npos) {
        out_layout.pixel_type = vne::io::volume::VolumePixelType::eUint8;
    } else if (lower_name.find("uint16") != std::string::npos || lower_name.find("_u16") != std::string::npos) {
        out_layout.pixel_type = vne::io::volume::VolumePixelType::eUint16;
    } else if (lower_name.find("float32") != std::string::npos || lower_name.find("_f32") != std::string::npos) {
        out_layout.pixel_type = vne::io::volume::VolumePixelType::eFloat32;
    }

    return has_dims;
}

[[nodiscard]] bool inferPixelTypeFromSize(const vne::io::volume::FlatVolumeLayout& layout,
                                          const std::uint64_t uncompressed_bytes,
                                          vne::io::volume::VolumePixelType& inout_type) {
    auto matches = [&](const vne::io::volume::VolumePixelType type) {
        const std::size_t bpp = flatBytesPerVoxel(type);
        std::uint64_t bytes = 0U;
        return bpp != 0U
               && vne::io::volumeByteCount(layout.width,
                                           layout.height,
                                           layout.depth,
                                           static_cast<std::int64_t>(bpp),
                                           bytes)
               && bytes == uncompressed_bytes;
    };
    for (const auto candidate : {vne::io::volume::VolumePixelType::eUint8,
                                 vne::io::volume::VolumePixelType::eUint16,
                                 vne::io::volume::VolumePixelType::eFloat32}) {
        if (matches(candidate)) {
            inout_type = candidate;
            return true;
        }
    }
    return matches(inout_type);
}

}  // namespace

namespace vne::io::volume {

bool GzipFlatVolumeReader::parseLayoutHint(const std::string& hint_format, FlatVolumeLayout& out_layout) {
    if (hint_format.empty()) {
        return false;
    }
    std::string dims = hint_format;
    if (const std::size_t colon = hint_format.find(':'); colon != std::string::npos) {
        const std::string type_token = hint_format.substr(0, colon);
        dims = hint_format.substr(colon + 1U);
        if (type_token == "uint8" || type_token == "uchar") {
            out_layout.pixel_type = VolumePixelType::eUint8;
        } else if (type_token == "uint16" || type_token == "ushort") {
            out_layout.pixel_type = VolumePixelType::eUint16;
        } else if (type_token == "float32" || type_token == "float") {
            out_layout.pixel_type = VolumePixelType::eFloat32;
        } else {
            return false;
        }
    }
    return parseDimensions(dims, out_layout);
}

bool GzipFlatVolumeReader::isExtensionSupported(const std::string& path) const {
    return isGzipFlatPath(path);
}

bool GzipFlatVolumeReader::detectLayout(const std::string& path, FlatVolumeLayout& out_layout) const {
    if (!isExtensionSupported(path)) {
        return false;
    }

    FlatVolumeLayout detected = out_layout;
    const bool has_dims = parseDimensionsFromFilename(path, detected);

    std::uint64_t uncompressed_size = 0U;
    if (!readGzipUncompressedSize(path, uncompressed_size) || uncompressed_size == 0U) {
        // No usable size hint: trust the file name's dimensions; the load checks the real size exactly.
        if (has_dims && detected.width > 0 && detected.height > 0 && detected.depth > 0) {
            out_layout = detected;
            return true;
        }
        return false;
    }

    if (has_dims) {
        if (!inferPixelTypeFromSize(detected, uncompressed_size, detected.pixel_type)) {
            return false;
        }
        out_layout = detected;
        return true;
    }

    // No filename dimensions: try cubic-ish factorization for each pixel type.
    for (const auto candidate : {VolumePixelType::eUint8, VolumePixelType::eUint16, VolumePixelType::eFloat32}) {
        const std::size_t bpp = flatBytesPerVoxel(candidate);
        if (bpp == 0U || uncompressed_size % bpp != 0U) {
            continue;
        }
        const std::uint64_t voxels = uncompressed_size / bpp;
        const int side = static_cast<int>(std::cbrt(static_cast<double>(voxels)));
        if (side <= 0) {
            continue;
        }
        if (static_cast<std::uint64_t>(side) * static_cast<std::uint64_t>(side) * static_cast<std::uint64_t>(side)
            != voxels) {
            continue;
        }
        detected.width = side;
        detected.height = side;
        detected.depth = side;
        detected.pixel_type = candidate;
        out_layout = detected;
        return true;
    }

    return false;
}

bool GzipFlatVolumeReader::load(const std::string& path, Volume& out_volume) {
    FlatVolumeLayout layout;
    if (!detectLayout(path, layout)) {
        out_volume = Volume{};
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            return fail(vne::io::ErrorCode::eFileNotFound, "GzipFlatVolumeLoader: file not found");
        }
        return fail(vne::io::ErrorCode::eInvalidDimensions,
                    "GzipFlatVolumeLoader: failed to infer flat gzip layout (need WxHxD in filename or cubic size)");
    }
    return load(path, layout, out_volume);
}

bool GzipFlatVolumeReader::load(const std::string& path, const FlatVolumeLayout& layout, Volume& out_volume) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    out_volume = Volume{};
    try {
        if (loadImpl(path, layout, out_volume)) {
            return true;
        }
        out_volume = Volume{};
        return false;
    } catch (const std::bad_alloc&) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eOutOfMemory, "GzipFlatVolumeLoader: out of memory");
    } catch (const std::exception& e) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eUnknown, std::string("GzipFlatVolumeLoader: unexpected error: ") + e.what());
    }
}

bool GzipFlatVolumeReader::loadImpl(const std::string& path, const FlatVolumeLayout& layout, Volume& out_volume) {
    if (!isExtensionSupported(path)) {
        return fail(vne::io::ErrorCode::eUnsupportedFormat,
                    "GzipFlatVolumeLoader: expected .bin-gz (gzip-wrapped dense grid; bare .gz is ambiguous)");
    }
    const std::size_t bpp = flatBytesPerVoxel(layout.pixel_type);
    if (bpp == 0U) {
        return fail(vne::io::ErrorCode::eInvalidPixelType, "GzipFlatVolumeLoader: unsupported pixel type");
    }
    // The dimensions come from a file name or a hint: check the product before any allocation.
    std::uint64_t expected = 0U;
    if (!vne::io::volumeByteCount(layout.width,
                                  layout.height,
                                  layout.depth,
                                  static_cast<std::int64_t>(bpp),
                                  expected)) {
        return fail(vne::io::ErrorCode::eInvalidDimensions,
                    "GzipFlatVolumeLoader: invalid or too large volume dimensions " + std::to_string(layout.width) + "x"
                        + std::to_string(layout.height) + "x" + std::to_string(layout.depth));
    }

    std::vector<std::uint8_t> compressed;
    const vne::io::Status read_st = vne::io::binaryio::readFile(path, compressed);
    if (!read_st.ok()) {
        return fail(read_st.code, "GzipFlatVolumeLoader: " + read_st.message);
    }
    // Decompress straight into a buffer of the declared size: the gzip trailer's size field is not trusted,
    // and a stream that would produce more (or less) than the dimensions say is rejected.
    std::size_t expected_bytes = 0;
    if (!vne::io::toSizeT(expected, expected_bytes)) {
        return fail(vne::io::ErrorCode::eInvalidDimensions,
                    "GzipFlatVolumeLoader: invalid or too large volume dimensions " + std::to_string(layout.width) + "x"
                        + std::to_string(layout.height) + "x" + std::to_string(layout.depth));
    }
    vne::io::LoadResult<std::vector<std::uint8_t>> voxels =
        vne::io::compression::inflateExact(compressed, expected_bytes);
    if (!voxels.ok()) {
        return fail(voxels.status.code, "GzipFlatVolumeLoader: " + voxels.status.message);
    }

    out_volume.dims[0] = layout.width;
    out_volume.dims[1] = layout.height;
    out_volume.dims[2] = layout.depth;
    out_volume.spacing[0] = layout.spacing[0];
    out_volume.spacing[1] = layout.spacing[1];
    out_volume.spacing[2] = layout.spacing[2];
    out_volume.pixel_type = layout.pixel_type;
    out_volume.components = 1;
    out_volume.data = std::move(voxels.value);
    if (std::string reason; !out_volume.isMetadataValid(&reason)) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eInvalidArgument, "GzipFlatVolumeLoader: unusable layout: " + reason);
    }

    VNE_LOG_DEBUG << "GzipFlatVolumeLoader: loaded " << layout.width << "x" << layout.height << "x" << layout.depth
                  << " from '" << path << "'";
    return true;
}

bool GzipFlatVolumeReader::fail(vne::io::ErrorCode code, std::string message) {
    last_error_ = std::move(message);
    last_error_code_ = code;
    VNE_LOG_DEBUG << last_error_;
    return false;
}

vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path) {
    GzipFlatVolumeReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                      reader.getLastError(),
                                                                      path,
                                                                      "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path, const FlatVolumeLayout& layout) {
    GzipFlatVolumeReader reader;
    Volume value;
    if (!reader.load(path, layout, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                      reader.getLastError(),
                                                                      path,
                                                                      "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<FlatVolumeLayout> detectFlatLayout(const std::string& path, FlatVolumeLayout layout) {
    const GzipFlatVolumeReader reader;
    if (!reader.detectLayout(path, layout)) {
        return vne::io::Result<FlatVolumeLayout>::failure(
            vne::io::Status::create(vne::io::ErrorCode::eInvalidDimensions,
                                  "cannot determine the dimensions of the gzip dense grid",
                                  path,
                                  "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<FlatVolumeLayout>::success(std::move(layout));
}

bool parseFlatLayoutHint(const std::string& hint, FlatVolumeLayout& layout) {
    return GzipFlatVolumeReader::parseLayoutHint(hint, layout);
}

}  // namespace vne::io::volume

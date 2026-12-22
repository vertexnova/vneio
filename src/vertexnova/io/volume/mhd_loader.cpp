/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file mhd_loader.cpp
 * @brief MetaImage (.mhd/.mha) volume loader implementation.
 */

#include "vertexnova/io/volume/mhd_loader.h"
#include "mhd_reader.h"
#include "vertexnova/io/common/paths.h"
#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/referenced_path.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <new>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>

namespace {

CREATE_VNE_LOGGER_CATEGORY("vne.io.image.mhd_loader")

using vne::io::volume::kVolumeDirectionMatrixElements;
using vne::io::volume::kVolumeSpatialDim;

constexpr int mat3Index(int row, int col) noexcept {
    return row * kVolumeSpatialDim + col;
}

constexpr float kIdentityDirection3x3[kVolumeDirectionMatrixElements] = {
    1.0f,
    0.0f,
    0.0f,
    0.0f,
    1.0f,
    0.0f,
    0.0f,
    0.0f,
    1.0f,
};
/** Minimum axis length before treating a TransformMatrix row as degenerate. */
constexpr float kTransformAxisMinLength = 1e-20f;

std::string trim(const std::string& s) {
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end == std::string::npos ? std::string::npos : end - start + 1);
}

/** Parse a base-10 integer from the entire string (after trim). No exceptions. */
bool parseIntField(const std::string& value, int& out) {
    if (value.empty()) {
        return false;
    }
    const char* s = value.c_str();
    char* end = nullptr;
    errno = 0;
    const long v = std::strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0') {
        return false;
    }
    if (v > static_cast<long>(std::numeric_limits<int>::max())
        || v < static_cast<long>(std::numeric_limits<int>::min())) {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

bool parseDimSize(const std::string& value, int dims[3], int ndims) {
    std::istringstream iss(value);
    iss.imbue(std::locale::classic());
    for (int i = 0; i < ndims && iss; ++i) {
        if (!(iss >> dims[i]) || dims[i] <= 0) {
            return false;
        }
    }
    return true;
}

bool parseElementSpacing(const std::string& value, float spacing[3], int ndims) {
    std::istringstream iss(value);
    iss.imbue(std::locale::classic());
    for (int i = 0; i < ndims && i < 3; ++i) {
        if (!(iss >> spacing[i]) || !std::isfinite(spacing[i]) || spacing[i] <= 0.0f) {
            return false;
        }
    }
    return true;
}

/** MetaImage booleans: "True"/"False", any case; "1"/"0". */
bool parseBoolField(const std::string& value) {
    const std::string v = vne::io::toLower(value);
    return v == "true" || v == "1" || v == "yes";
}

bool parseThreeFloats(const std::string& value, float out[3]) {
    std::istringstream iss(value);
    iss.imbue(std::locale::classic());
    for (int i = 0; i < 3; ++i) {
        if (!(iss >> out[i]) || !std::isfinite(out[i])) {
            return false;
        }
    }
    return true;
}

bool parseNineFloats(const std::string& value, float m[kVolumeDirectionMatrixElements]) {
    std::istringstream iss(value);
    iss.imbue(std::locale::classic());
    for (int i = 0; i < kVolumeDirectionMatrixElements; ++i) {
        if (!(iss >> m[i]) || !std::isfinite(m[i])) {
            return false;
        }
    }
    return true;
}

void byteSwapVolumeData(vne::io::volume::Volume& vol, vne::io::volume::VolumePixelType pixel_type, bool is_msb) {
    if (!is_msb || vne::io::volume::bytesPerVoxel(pixel_type) <= 1) {
        return;
    }
    int b = vne::io::volume::bytesPerVoxel(pixel_type);
    size_t n = vol.voxelCount();
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = vol.data.data() + i * static_cast<size_t>(b);
        for (int j = 0; j < b / 2; ++j) {
            std::swap(p[j], p[b - 1 - j]);
        }
    }
}

float determinant3(const float d[kVolumeDirectionMatrixElements]) {
    return d[mat3Index(0, 0)] * (d[mat3Index(1, 1)] * d[mat3Index(2, 2)] - d[mat3Index(1, 2)] * d[mat3Index(2, 1)])
           - d[mat3Index(0, 1)] * (d[mat3Index(1, 0)] * d[mat3Index(2, 2)] - d[mat3Index(1, 2)] * d[mat3Index(2, 0)])
           + d[mat3Index(0, 2)] * (d[mat3Index(1, 0)] * d[mat3Index(2, 1)] - d[mat3Index(1, 1)] * d[mat3Index(2, 0)]);
}

/** Normalize rows of 3x3 row-major matrix in place; returns false if any row degenerate or |det| tiny. */
bool normalizeDirectionRows(float d[kVolumeDirectionMatrixElements], float min_det) {
    for (int row = 0; row < kVolumeSpatialDim; ++row) {
        const int b = row * kVolumeSpatialDim;
        float x = d[b + 0];
        float y = d[b + 1];
        float z = d[b + 2];
        float len = std::sqrt(x * x + y * y + z * z);
        if (!std::isfinite(len) || len < kTransformAxisMinLength) {
            return false;
        }
        d[b + 0] = x / len;
        d[b + 1] = y / len;
        d[b + 2] = z / len;
    }
    float det = determinant3(d);
    return std::isfinite(det) && std::fabs(det) >= min_det;
}

vne::io::volume::VolumePixelType parseElementType(const std::string& t) {
    std::string upper = t;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    using vne::io::volume::VolumePixelType;
    if (upper == "MET_UCHAR") {
        return VolumePixelType::eUint8;
    }
    if (upper == "MET_CHAR") {
        return VolumePixelType::eInt8;
    }
    if (upper == "MET_USHORT") {
        return VolumePixelType::eUint16;
    }
    if (upper == "MET_SHORT") {
        return VolumePixelType::eInt16;
    }
    if (upper == "MET_UINT") {
        return VolumePixelType::eUint32;
    }
    if (upper == "MET_INT") {
        return VolumePixelType::eInt32;
    }
    if (upper == "MET_FLOAT") {
        return VolumePixelType::eFloat32;
    }
    if (upper == "MET_DOUBLE") {
        return VolumePixelType::eFloat64;
    }
    return VolumePixelType::eUnknown;
}

}  // namespace

namespace vne::io::volume {

bool MhdReader::isExtensionSupported(const std::string& path) const {
    const std::string ext = vne::io::extensionLower(path);
    return ext == ".mhd" || ext == ".mha";
}

bool MhdReader::fail(vne::io::ErrorCode code, std::string message) {
    last_error_ = std::move(message);
    last_error_code_ = code;
    VNE_LOG_DEBUG << last_error_;
    return false;
}

bool MhdReader::load(const std::string& path, Volume& out_volume) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    out_volume = Volume{};
    // The public contract is "no exceptions": allocation failures and anything unexpected become errors.
    try {
        return loadImpl(path, out_volume);
    } catch (const std::bad_alloc&) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eOutOfMemory, "MhdLoader: out of memory loading \"" + path + "\"");
    } catch (const std::exception& e) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eUnknown, std::string("MhdLoader: unexpected error: ") + e.what());
    }
}

bool MhdReader::loadImpl(const std::string& path, Volume& out_volume) {
    using vne::io::ErrorCode;

    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            return fail(ErrorCode::eFileNotFound, "MhdLoader: file not found: " + path);
        }
        return fail(ErrorCode::eFileOpenFailed, "MhdLoader: cannot open file: " + path);
    }

    int ndims = 0;
    int dims[kVolumeSpatialDim] = {0, 0, 0};
    VolumePixelType pixel_type = VolumePixelType::eUnknown;
    float spacing[kVolumeSpatialDim] = {1.0f, 1.0f, 1.0f};
    std::string element_data_file;
    bool is_msb = false;
    bool is_compressed = false;
    std::string anatomical_orientation;
    std::string line;

    float origin_from_position[kVolumeSpatialDim] = {0, 0, 0};
    float origin_from_offset[kVolumeSpatialDim] = {0, 0, 0};
    bool has_position = false;
    bool has_offset = false;
    float transform_matrix[kVolumeDirectionMatrixElements] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    bool has_transform = false;
    int element_channels = 1;
    bool has_element_channels = false;

    std::streamoff data_start_offset = -1;

    std::string header;
    {
        std::streamoff off = 0;
        // Standard MetaImage ends the header with the ElementDataFile line: inline data (MHA) starts on the
        // next byte, there is no blank separator. A blank line also ends the header (older vneio output).
        auto st = vne::io::binaryio::readHeaderThroughKey(f, header, off, "ElementDataFile");
        if (!st) {
            return fail(st.code == ErrorCode::eDataCorrupt ? ErrorCode::eDataCorrupt : ErrorCode::eParseError,
                        "MhdLoader: " + st.message);
        }
        data_start_offset = off;
    }

    std::istringstream hs(header);
    hs.imbue(std::locale::classic());

    while (std::getline(hs, line)) {
        line = trim(line);
        if (line.empty()) {
            continue;
        }

        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });

        if (key == "NDIMS") {
            if (!parseIntField(val, ndims)) {
                return fail(ErrorCode::eParseError, "MhdLoader: invalid NDims: " + val);
            }
            if (ndims != 3) {
                return fail(ErrorCode::eUnsupportedFeature,
                            "MhdLoader: only NDims 3 is supported, got " + std::to_string(ndims));
            }
        } else if (key == "DIMSIZE") {
            if (!parseDimSize(val, dims, kVolumeSpatialDim)) {
                return fail(ErrorCode::eInvalidDimensions, "MhdLoader: invalid DimSize");
            }
        } else if (key == "ELEMENTTYPE") {
            pixel_type = parseElementType(val);
            if (pixel_type == VolumePixelType::eUnknown) {
                return fail(ErrorCode::eInvalidPixelType, "MhdLoader: unsupported ElementType: " + val);
            }
        } else if (key == "ELEMENTSPACING") {
            if (!parseElementSpacing(val, spacing, (ndims > 0) ? ndims : kVolumeSpatialDim)) {
                return fail(ErrorCode::eParseError,
                            "MhdLoader: invalid ElementSpacing (need finite values > 0): " + val);
            }
        } else if (key == "ELEMENTDATAFILE") {
            element_data_file = trim(val);
        } else if (key == "ELEMENTBYTEORDERMSB" || key == "BINARYDATABYTEORDERMSB") {
            is_msb = parseBoolField(val);
            VNE_LOG_DEBUG << "MhdLoader: byte order MSB=" << (is_msb ? "true" : "false");
        } else if (key == "ANATOMICALORIENTATION") {
            anatomical_orientation = val;
            std::transform(anatomical_orientation.begin(),
                           anatomical_orientation.end(),
                           anatomical_orientation.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        } else if (key == "COMPRESSEDDATA") {
            is_compressed = parseBoolField(val);
        } else if (key == "POSITION") {
            if (!parseThreeFloats(val, origin_from_position)) {
                return fail(ErrorCode::eParseError, "MhdLoader: Position must be three finite numbers: " + val);
            }
            has_position = true;
        } else if (key == "OFFSET") {
            if (!parseThreeFloats(val, origin_from_offset)) {
                return fail(ErrorCode::eParseError, "MhdLoader: Offset must be three finite numbers: " + val);
            }
            has_offset = true;
        } else if (key == "TRANSFORMMATRIX") {
            if (!parseNineFloats(val, transform_matrix)) {
                return fail(ErrorCode::eParseError, "MhdLoader: TransformMatrix must be nine finite numbers: " + val);
            }
            has_transform = true;
        } else if (key == "ELEMENTNUMBEROFCHANNELS") {
            if (!parseIntField(val, element_channels)) {
                return fail(ErrorCode::eParseError, "MhdLoader: invalid ElementNumberOfChannels: " + val);
            }
            has_element_channels = true;
        }
    }

    if (ndims != 3 || dims[0] <= 0 || dims[1] <= 0 || dims[2] <= 0) {
        return fail(ErrorCode::eInvalidDimensions, "MhdLoader: invalid NDims or DimSize");
    }
    if (pixel_type == VolumePixelType::eUnknown) {
        return fail(ErrorCode::eInvalidPixelType, "MhdLoader: ElementType not set");
    }
    if (has_element_channels && element_channels != 1) {
        return fail(ErrorCode::eUnsupportedFeature,
                    "MhdLoader: only scalar volumes supported (ElementNumberOfChannels="
                        + std::to_string(element_channels) + ")");
    }

    // How many bytes the voxels need, from the (untrusted) header. Checked once, before anything is allocated.
    std::uint64_t payload_bytes = 0;
    if (!vne::io::volumeByteCount(dims[0], dims[1], dims[2], bytesPerVoxel(pixel_type), payload_bytes)) {
        return fail(ErrorCode::eInvalidDimensions,
                    "MhdLoader: DimSize " + std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x"
                        + std::to_string(dims[2]) + " is too large or overflows");
    }
    std::size_t num_bytes = 0;
    if (!vne::io::toSizeT(payload_bytes, num_bytes)) {
        return fail(ErrorCode::eInvalidDimensions,
                    "MhdLoader: DimSize " + std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x"
                        + std::to_string(dims[2]) + " is too large or overflows");
    }

    out_volume.dims[0] = dims[0];
    out_volume.dims[1] = dims[1];
    out_volume.dims[2] = dims[2];
    out_volume.pixel_type = pixel_type;
    out_volume.components = 1;
    // MetaImage names the orientation with three letters (R/L, A/P, S/I per axis). Keep it as written: how it
    // relates to the coordinates in the header depends on the writer, so vneio does not guess a conversion.
    if (anatomical_orientation.size() == 3
        && anatomical_orientation.find_first_not_of("RLAPSI?") == std::string::npos) {
        out_volume.anatomical_orientation = anatomical_orientation;
    } else if (!anatomical_orientation.empty()) {
        VNE_LOG_WARN << "MhdLoader: ignoring unrecognised AnatomicalOrientation \"" << anatomical_orientation << "\"";
    }
    out_volume.spacing[0] = spacing[0];
    out_volume.spacing[1] = spacing[1];
    out_volume.spacing[2] = spacing[2];

    if (has_position) {
        out_volume.origin[0] = origin_from_position[0];
        out_volume.origin[1] = origin_from_position[1];
        out_volume.origin[2] = origin_from_position[2];
        VNE_LOG_DEBUG << "MhdLoader: using Position for origin";
    } else if (has_offset) {
        out_volume.origin[0] = origin_from_offset[0];
        out_volume.origin[1] = origin_from_offset[1];
        out_volume.origin[2] = origin_from_offset[2];
        VNE_LOG_DEBUG << "MhdLoader: using Offset for origin (Position absent)";
    } else {
        VNE_LOG_DEBUG << "MhdLoader: no Position/Offset; origin (0,0,0)";
    }

    if (has_position && has_offset) {
        float d0 = std::fabs(origin_from_position[0] - origin_from_offset[0]);
        float d1 = std::fabs(origin_from_position[1] - origin_from_offset[1]);
        float d2 = std::fabs(origin_from_position[2] - origin_from_offset[2]);
        if (d0 > kVolumeDirectionEpsilon || d1 > kVolumeDirectionEpsilon || d2 > kVolumeDirectionEpsilon) {
            VNE_LOG_WARN << "MhdLoader: Position and Offset differ; using Position";
        }
    }

    std::memcpy(out_volume.direction, kIdentityDirection3x3, sizeof(kIdentityDirection3x3));
    if (has_transform) {
        float tm[kVolumeDirectionMatrixElements];
        std::memcpy(tm, transform_matrix, sizeof(tm));
        if (normalizeDirectionRows(tm, kVolumeDirectionMinDeterminant)) {
            std::memcpy(out_volume.direction, tm, sizeof(tm));
            VNE_LOG_DEBUG << "MhdLoader: loaded TransformMatrix (rows normalized)";
        } else {
            // Substituting identity would silently mirror or rotate the volume relative to the patient.
            return fail(ErrorCode::eDataCorrupt, "MhdLoader: TransformMatrix has a zero-length row or is singular");
        }
    } else {
        VNE_LOG_DEBUG << "MhdLoader: no TransformMatrix; direction identity";
    }

    std::string element_data_file_upper = element_data_file;
    std::transform(element_data_file_upper.begin(),
                   element_data_file_upper.end(),
                   element_data_file_upper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    const bool is_inline_data = element_data_file_upper == "LOCAL" || element_data_file.empty();

    // Where the payload lives: this file (after the header) for .mha, or a file beside it for .mhd.
    std::string data_path = path;
    auto data_offset = static_cast<std::uint64_t>(data_start_offset);
    if (!is_inline_data) {
        if (element_data_file_upper == "LIST" || element_data_file.find('%') != std::string::npos) {
            return fail(ErrorCode::eUnsupportedFeature,
                        "MhdLoader: multi-file ElementDataFile (LIST or printf pattern) is not supported");
        }
        auto resolved = vne::io::resolveReferencedPath(path, element_data_file);
        if (!resolved.ok()) {
            return fail(resolved.status.code,
                        "MhdLoader: ElementDataFile \"" + element_data_file + "\": " + resolved.status.message);
        }
        data_path = resolved.value;
        data_offset = 0;
    }
    f.close();

    std::error_code data_ec;
    const std::uint64_t data_file_size = std::filesystem::file_size(data_path, data_ec);
    if (data_ec) {
        return fail(ErrorCode::eFileOpenFailed, "MhdLoader: cannot open data file: " + data_path);
    }
    std::ifstream df(data_path, std::ios::binary);
    if (!df) {
        return fail(ErrorCode::eFileOpenFailed, "MhdLoader: cannot open data file: " + data_path);
    }
    auto avail = [&]() { return data_file_size > data_offset ? data_file_size - data_offset : 0U; };

    // Files written by older vneio put a blank line after "ElementDataFile = LOCAL". Standard files do not.
    // The two layouts differ in size by exactly one byte, so the file size says which one this is.
    if (is_inline_data && !is_compressed && avail() == payload_bytes + 1U) {
        df.seekg(static_cast<std::streamoff>(data_offset), std::ios::beg);
        char first = 0;
        if (df.get(first) && first == '\n') {
            data_offset += 1;
            VNE_LOG_WARN << "MhdLoader: \"" << path << "\" has a blank line after ElementDataFile (non-standard)";
        }
    }

    df.clear();
    df.seekg(static_cast<std::streamoff>(data_offset), std::ios::beg);
    if (is_compressed) {
        // The compressed stream is at most as large as the file; the unpacked size is the declared one (already
        // checked).
        // A real deflate stream is never much larger than its output (stored blocks add 5 bytes per 64 KiB). A bigger
        // file is not a valid payload, and reading it whole would allocate far more than the declared size.
        const std::uint64_t max_packed_bytes = payload_bytes + (payload_bytes >> 8U) + 4096U;
        if (avail() > max_packed_bytes) {
            return fail(ErrorCode::eDataCorrupt,
                        "MhdLoader: compressed data in \"" + data_path + "\" is larger than any valid stream for "
                            + std::to_string(payload_bytes) + " bytes");
        }
        std::size_t packed_bytes = 0;
        if (!vne::io::toSizeT(avail(), packed_bytes)) {
            return fail(ErrorCode::eDataCorrupt,
                        "MhdLoader: compressed data in \"" + data_path + "\" is too large for this platform");
        }
        std::vector<std::uint8_t> packed(packed_bytes);
        df.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
        if (static_cast<std::uint64_t>(df.gcount()) != packed.size()) {
            return fail(ErrorCode::eFileReadFailed, "MhdLoader: failed to read data file \"" + data_path + "\"");
        }
        auto unpacked = vne::io::compression::inflateExact(packed, num_bytes);
        if (!unpacked.ok()) {
            return fail(unpacked.status.code, "MhdLoader: \"" + data_path + "\": " + unpacked.status.message);
        }
        out_volume.data = std::move(unpacked.value);
    } else {
        if (avail() < payload_bytes) {
            return fail(ErrorCode::eDataTruncated,
                        "MhdLoader: short read in \"" + data_path + "\" (file holds " + std::to_string(avail()) + " of "
                            + std::to_string(payload_bytes) + " bytes)");
        }
        out_volume.data.resize(num_bytes);
        df.read(reinterpret_cast<char*>(out_volume.data.data()), static_cast<std::streamsize>(num_bytes));
        if (static_cast<std::uint64_t>(df.gcount()) != payload_bytes) {
            out_volume.data.clear();
            return fail(ErrorCode::eFileReadFailed, "MhdLoader: failed to read data file \"" + data_path + "\"");
        }
        if (avail() > payload_bytes) {
            VNE_LOG_WARN << "MhdLoader: " << (avail() - payload_bytes) << " extra byte(s) after payload in \""
                         << data_path << "\"";
        }
    }
    byteSwapVolumeData(out_volume, pixel_type, is_msb);

    if (std::string reason; !out_volume.isMetadataValid(&reason)) {
        return fail(ErrorCode::eDataCorrupt, "MhdLoader: unusable volume: " + reason);
    }
    VNE_LOG_DEBUG << "MhdLoader: loaded \"" << path << "\" dims=" << out_volume.dims[0] << "x" << out_volume.dims[1]
                  << "x" << out_volume.dims[2] << " data=\"" << data_path << "\""
                  << (is_compressed ? " (compressed)" : "");
    return true;
}

bool isMhdPath(const std::string& path) {
    return MhdReader().isExtensionSupported(path);
}

vne::io::Result<Volume> loadMhd(const std::string& path) {
    MhdReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                      reader.getLastError(),
                                                                      path,
                                                                      "MhdLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

}  // namespace vne::io::volume

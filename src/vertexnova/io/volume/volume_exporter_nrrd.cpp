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
 * @file volume_exporter_nrrd.cpp
 * @brief NRRD exporter (raw encoding only).
 */

#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/logging/logging.h"

#include <fstream>
#include <locale>
#include <limits>
#include <iomanip>
#include <filesystem>

namespace {

using vne::io::volume::AnatomicalSpace;
using vne::io::volume::NrrdExportOptions;
using vne::io::volume::Volume;
using vne::io::volume::volumeDirectionIndex;
using vne::io::volume::VolumePixelType;

CREATE_VNE_LOGGER_CATEGORY("vne.io.volume.volume_exporter_nrrd")

constexpr int kSpatialDimension3 = 3;

void setError(std::string* out_error, const std::string& msg) {
    if (out_error) {
        *out_error = msg;
    }
}

std::string pixelTypeToNrrd(VolumePixelType t) {
    switch (t) {
        case VolumePixelType::eUint8:
            return "uint8";
        case VolumePixelType::eInt8:
            return "int8";
        case VolumePixelType::eUint16:
            return "uint16";
        case VolumePixelType::eInt16:
            return "int16";
        case VolumePixelType::eUint32:
            return "uint32";
        case VolumePixelType::eInt32:
            return "int32";
        case VolumePixelType::eFloat32:
            return "float";
        case VolumePixelType::eFloat64:
            return "double";
        case VolumePixelType::eUnknown:
            break;
    }
    return "unknown";
}

std::string dirname(const std::string& p) {
    std::filesystem::path pp(p);
    return pp.parent_path().string();
}

bool exportNrrdImpl(const std::string& nrrd_or_nhdr_path,
                    const Volume& vol,
                    const NrrdExportOptions& opts,
                    std::string* out_error) {
    if (vol.isEmpty()) {
        setError(out_error, "exportNrrd: volume is empty");
        VNE_LOG_DEBUG << "exportNrrd: volume is empty (path=\"" << nrrd_or_nhdr_path << "\")";
        return false;
    }
    if (vol.components != 1) {
        setError(out_error, "exportNrrd: only scalar volumes (components==1) are supported");
        VNE_LOG_DEBUG << "exportNrrd: components != 1 for \"" << nrrd_or_nhdr_path << "\"";
        return false;
    }
    const std::string type = pixelTypeToNrrd(vol.pixel_type);
    if (type == "unknown") {
        setError(out_error, "exportNrrd: unsupported pixel type");
        VNE_LOG_DEBUG << "exportNrrd: unsupported pixel type for \"" << nrrd_or_nhdr_path << "\"";
        return false;
    }

    const bool is_detached = opts.detached_data;
    const std::string header_ext = std::filesystem::path(nrrd_or_nhdr_path).extension().string();
    const bool is_writing_nhdr = (header_ext == ".nhdr" || header_ext == ".NHDR");

    // Determine raw payload path/name
    std::string raw_name = opts.detached_data_name;
    if (raw_name.empty()) {
        raw_name = std::filesystem::path(nrrd_or_nhdr_path).stem().string() + ".raw";
    }
    const std::string raw_path =
        (dirname(nrrd_or_nhdr_path).empty() ? raw_name : (dirname(nrrd_or_nhdr_path) + "/" + raw_name));

    // Write header
    std::ofstream h(nrrd_or_nhdr_path, std::ios::binary | std::ios::trunc);
    if (!h) {
        setError(out_error, "exportNrrd: cannot open header for writing");
        VNE_LOG_DEBUG << "exportNrrd: cannot open \"" << nrrd_or_nhdr_path << "\" for writing";
        return false;
    }
    h.imbue(std::locale::classic());  // "." decimal point whatever the global locale
    h << std::setprecision(std::numeric_limits<float>::max_digits10);
    VNE_LOG_DEBUG << "exportNrrd: writing \"" << nrrd_or_nhdr_path << "\" dims=" << vol.dims[0] << "x" << vol.dims[1]
                  << "x" << vol.dims[2];
    h << "NRRD0005\n";
    h << "type: " << type << "\n";
    h << "dimension: " << kSpatialDimension3 << "\n";
    h << "sizes: " << vol.dims[0] << " " << vol.dims[1] << " " << vol.dims[2] << "\n";
    h << "encoding: raw\n";
    h << "endian: little\n";
    switch (vol.space) {
        case AnatomicalSpace::eRAS:
            h << "space: right-anterior-superior\n";
            break;
        case AnatomicalSpace::eLAS:
            h << "space: left-anterior-superior\n";
            break;
        case AnatomicalSpace::eLPS:
            h << "space: left-posterior-superior\n";
            break;
        case AnatomicalSpace::eScannerXYZ:
            h << "space: scanner-xyz\n";
            break;
        case AnatomicalSpace::eUnknown:
            h << "space dimension: " << kSpatialDimension3 << "\n";  // spec: either `space` or `space dimension`
            break;
    }
    // Spacing is encoded in the magnitude of each space direction; Teem rejects spacings + space directions together.
    h << "space origin: (" << vol.origin[0] << "," << vol.origin[1] << "," << vol.origin[2] << ")\n";
    // direction cosines (optional)
    h << "space directions: (" << vol.direction[vne::io::volume::volumeDirectionIndex(0, 0)] * vol.spacing[0] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(0, 1)] * vol.spacing[0] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(0, 2)] * vol.spacing[0] << ") "
      << "(" << vol.direction[vne::io::volume::volumeDirectionIndex(1, 0)] * vol.spacing[1] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(1, 1)] * vol.spacing[1] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(1, 2)] * vol.spacing[1] << ") "
      << "(" << vol.direction[vne::io::volume::volumeDirectionIndex(2, 0)] * vol.spacing[2] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(2, 1)] * vol.spacing[2] << ","
      << vol.direction[vne::io::volume::volumeDirectionIndex(2, 2)] * vol.spacing[2] << ")\n";

    if (is_detached || is_writing_nhdr) {
        h << "data file: " << raw_name << "\n";
    }

    h << "\n";  // blank line terminator
    if (!h) {
        setError(out_error, "exportNrrd: failed while writing header");
        VNE_LOG_DEBUG << "exportNrrd: failed while writing header \"" << nrrd_or_nhdr_path << "\"";
        return false;
    }

    const size_t bytes = vol.byteCount();
    if (is_detached || is_writing_nhdr) {
        auto st = vne::io::binaryio::writeFile(raw_path, vol.data.data(), bytes);
        if (!st) {
            setError(out_error, "exportNrrd: " + st.message);
            VNE_LOG_DEBUG << "exportNrrd: " << st.message;
            return false;
        }
        VNE_LOG_DEBUG << "exportNrrd: finished \"" << nrrd_or_nhdr_path << "\" (detached raw)";
        return true;
    }

    // Attached data: append payload right after header terminator
    h.write(reinterpret_cast<const char*>(vol.data.data()), static_cast<std::streamsize>(bytes));
    if (!h) {
        setError(out_error, "exportNrrd: failed while writing payload");
        VNE_LOG_DEBUG << "exportNrrd: failed while writing payload \"" << nrrd_or_nhdr_path << "\"";
        return false;
    }
    VNE_LOG_DEBUG << "exportNrrd: finished \"" << nrrd_or_nhdr_path << "\" (attached raw)";
    return true;
}

/** Maps the reason a volume cannot be exported to an error code. */
vne::io::ErrorCode volumeExportFailureCode(const Volume& vol) {
    if (vol.isEmpty() || vol.components != 1) {
        return vne::io::ErrorCode::eInvalidArgument;
    }
    if (vol.pixel_type == VolumePixelType::eUnknown) {
        return vne::io::ErrorCode::eInvalidPixelType;
    }
    return vne::io::ErrorCode::eFileWriteFailed;
}

}  // namespace

namespace vne::io::volume {

vne::io::Status exportNrrd(const std::string& path, const Volume& vol, const NrrdExportOptions& opts) {
    std::string error;
    if (exportNrrdImpl(path, vol, opts, &error)) {
        return vne::io::Status::okStatus();
    }
    return vne::io::Status::create(volumeExportFailureCode(vol),
                                   error.empty() ? "export failed" : std::move(error),
                                   path,
                                   "NrrdExporter");
}

}  // namespace vne::io::volume

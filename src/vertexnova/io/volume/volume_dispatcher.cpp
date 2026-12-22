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
 * @file volume_dispatcher.cpp
 * @brief VolumeDispatcher: routes a path to the matching volume reader and merges layout hints.
 */

#include "volume_dispatcher.h"

#include "gzip_flat_volume_reader.h"
#include "mhd_reader.h"
#include "nrrd_reader.h"
#include "tar_slice_volume_reader.h"
#include "vertexnova/io/common/paths.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace {

CREATE_VNE_LOGGER_CATEGORY("vne.io.volume.dispatcher")

void mergeFlatHints(vne::io::volume::FlatVolumeLayout& layout, const vne::io::volume::FlatVolumeLayout& hints) {
    if (hints.width > 0) {
        layout.width = hints.width;
    }
    if (hints.height > 0) {
        layout.height = hints.height;
    }
    if (hints.depth > 0) {
        layout.depth = hints.depth;
    }
    if (hints.width > 0 && hints.height > 0 && hints.depth > 0) {
        layout.pixel_type = hints.pixel_type;
    }
    for (int i = 0; i < 3; ++i) {
        if (hints.spacing[i] > 0.0f) {
            layout.spacing[i] = hints.spacing[i];
        }
    }
}

void mergeTarSliceHints(vne::io::volume::TarSliceVolumeLayout& layout,
                        const vne::io::volume::TarSliceVolumeLayout& hints) {
    if (hints.width > 0) {
        layout.width = hints.width;
    }
    if (hints.height > 0) {
        layout.height = hints.height;
    }
    if (hints.depth > 0) {
        layout.depth = hints.depth;
    }
    if (!hints.member_prefix.empty()) {
        layout.member_prefix = hints.member_prefix;
    }
    if (!hints.member_subdirectory.empty()) {
        layout.member_subdirectory = hints.member_subdirectory;
    }
    if (hints.first_slice_index >= 0) {
        layout.first_slice_index = hints.first_slice_index;
    }
    if (hints.width > 0 && hints.height > 0 && hints.depth > 0) {
        layout.pixel_type = hints.pixel_type;
        layout.big_endian = hints.big_endian;
    }
    for (int i = 0; i < 3; ++i) {
        if (hints.spacing[i] > 0.0f) {
            layout.spacing[i] = hints.spacing[i];
        }
    }
}

}  // namespace

namespace vne::io::volume {

bool VolumeDispatcher::load(const std::string& path, Volume& out_volume, const VolumeLoadHints& hints) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    out_volume = Volume{};

    if (path.empty()) {
        last_error_ = "VolumeLoader: empty path";
        last_error_code_ = vne::io::ErrorCode::eInvalidArgument;
        return false;
    }

    const VolumePathDescriptor path_desc = parseVolumePath(path);
    const VolumeLoadRoute detected = volumeLoadRouteFromDescriptor(path_desc);
    const VolumeLoadRoute route = hints.format != VolumeLoadRoute::eUnknown ? hints.format : detected;

    if (route == VolumeLoadRoute::eUnknown) {
        using vne::io::endsWithIgnoreCase;
        if (endsWithIgnoreCase(path, ".gz") && !endsWithIgnoreCase(path, ".tar.gz")
            && !endsWithIgnoreCase(path, ".bin-gz")) {
            last_error_ = "VolumeLoader: bare '.gz' is ambiguous (gzip(tar) vs gzip(flat)); use '.tar.gz' or '.bin-gz'";
        } else {
            last_error_ = "VolumeLoader: unrecognized path '" + path
                          + "' - use .nrrd/.mhd, .tar/.tar.gz (slice stack), or .bin-gz (dense grid)";
        }
        last_error_code_ = vne::io::ErrorCode::eUnsupportedFormat;
        return false;
    }

    if (hints.format != VolumeLoadRoute::eUnknown && hints.format != detected) {
        last_error_ = std::string("VolumeLoader: route hint '") + volumeLoadRouteName(hints.format)
                      + "' does not match detected '" + volumeLoadRouteName(detected) + "' ("
                      + describeVolumePath(path_desc) + ") for '" + path + "'";
        last_error_code_ = vne::io::ErrorCode::eInvalidArgument;
        VNE_LOG_DEBUG << last_error_;
        return false;
    }

    switch (route) {
        case VolumeLoadRoute::eDenseGridGzip: {
            if (detected == VolumeLoadRoute::eSliceStackArchive) {
                last_error_ = "VolumeLoader: '" + path + "' is tar + slice-stack layout, not a .bin-gz dense grid";
                last_error_code_ = vne::io::ErrorCode::eInvalidArgument;
                VNE_LOG_DEBUG << last_error_;
                return false;
            }
            GzipFlatVolumeReader loader;
            FlatVolumeLayout layout = hints.flat;
            if (layout.width <= 0 || layout.height <= 0 || layout.depth <= 0) {
                if (!loader.detectLayout(path, layout)) {
                    return failDetection(path, "VolumeLoader: gzip-flat layout detection failed");
                }
                mergeFlatHints(layout, hints.flat);
            }
            if (!loader.load(path, layout, out_volume)) {
                last_error_ = loader.getLastError();
                last_error_code_ = loader.getLastErrorCode();
                return false;
            }
            return true;
        }
        case VolumeLoadRoute::eSliceStackArchive: {
            if (detected == VolumeLoadRoute::eDenseGridGzip) {
                last_error_ = "VolumeLoader: '" + path + "' is a .bin-gz dense grid, not tar + slice-stack layout";
                last_error_code_ = vne::io::ErrorCode::eInvalidArgument;
                VNE_LOG_DEBUG << last_error_;
                return false;
            }
            TarSliceVolumeReader loader;
            TarSliceVolumeLayout layout = hints.tar_slice;
            const bool has_partial_hints =
                layout.width > 0 || layout.height > 0 || layout.depth > 0 || !layout.member_prefix.empty()
                || !layout.member_subdirectory.empty() || layout.first_slice_index >= 0
                || layout.pixel_type != VolumePixelType::eUint16 || !layout.big_endian || layout.spacing[0] != 1.0f
                || layout.spacing[1] != 1.0f || layout.spacing[2] != 1.0f;
            if (!has_partial_hints) {
                if (!loader.load(path, out_volume)) {
                    last_error_ = loader.getLastError();
                    last_error_code_ = loader.getLastErrorCode();
                    return false;
                }
                return true;
            }
            if (layout.width <= 0 || layout.height <= 0 || layout.depth <= 0) {
                if (!loader.detectLayout(path, layout)) {
                    last_error_ = loader.getLastError();
                    last_error_code_ = vne::io::failureCode(loader.getLastErrorCode());
                    return false;
                }
            }
            mergeTarSliceHints(layout, hints.tar_slice);
            if (!loader.load(path, layout, out_volume)) {
                last_error_ = loader.getLastError();
                last_error_code_ = loader.getLastErrorCode();
                return false;
            }
            return true;
        }
        case VolumeLoadRoute::eNrrd: {
            NrrdReader loader;
            if (!loader.load(path, out_volume)) {
                last_error_ = loader.getLastError();
                last_error_code_ = loader.getLastErrorCode();
                return false;
            }
            return true;
        }
        case VolumeLoadRoute::eMhd: {
            MhdReader loader;
            if (!loader.load(path, out_volume)) {
                last_error_ = loader.getLastError();
                last_error_code_ = loader.getLastErrorCode();
                return false;
            }
            return true;
        }
        case VolumeLoadRoute::eUnknown:
            break;
    }

    last_error_ = "VolumeLoader: unhandled load route";
    last_error_code_ = vne::io::ErrorCode::eUnsupportedFormat;
    return false;
}

bool VolumeDispatcher::failDetection(const std::string& path, std::string message) {
    // Detection also fails when there is no file at all; report that as what it is.
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        last_error_ = "VolumeLoader: file not found";
        last_error_code_ = vne::io::ErrorCode::eFileNotFound;
        return false;
    }
    last_error_ = std::move(message);
    last_error_code_ = vne::io::ErrorCode::eInvalidDimensions;
    return false;
}

}  // namespace vne::io::volume

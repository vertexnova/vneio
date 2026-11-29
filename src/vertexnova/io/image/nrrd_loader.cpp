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
 * @file nrrd_loader.cpp
 * @brief NRRD volume loader implementation (NrrdIO).
 */

#include "vertexnova/io/image/nrrd_loader.h"
#include "vertexnova/io/common/string_utils.h"
#include "vertexnova/io/common/referenced_path.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <new>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>

#include <NrrdIO.h>

namespace {

CREATE_VNE_LOGGER_CATEGORY("vne.io.image.nrrd_loader")

constexpr float kSpaceDirectionMinLength = 1e-20f;
/** Relative tolerance when comparing NRRD axis spacing to |space direction|. */
constexpr float kSpacingVersusDirectionLengthRelTol = 1e-3f;
constexpr std::size_t kNrrdLoadErrorLogMaxChars = 200;
/** Owns a Nrrd and frees it (with its data) on every exit path. */
struct NrrdDeleter {
    void operator()(Nrrd* n) const noexcept { nrrdNuke(n); }
};
using NrrdPtr = std::unique_ptr<Nrrd, NrrdDeleter>;

/** Owns a NrrdIoState. */
struct NrrdIoStateDeleter {
    void operator()(NrrdIoState* s) const noexcept { nrrdIoStateNix(s); }
};
using NrrdIoStatePtr = std::unique_ptr<NrrdIoState, NrrdIoStateDeleter>;

/**
 * NrrdIO reports errors through a process-wide "biff" stack (biffGetDone), so two threads loading NRRD files at
 * once could read each other's messages. Loads are serialised; the file read dominates the time anyway.
 */
std::mutex g_nrrd_mutex;

/** Takes the pending NrrdIO error message and clears the stack. */
std::string takeNrrdError() {
    char* err = biffGetDone(NRRD);
    std::string message = err != nullptr ? err : "unknown error";
    std::free(err);
    return message;
}

constexpr int kDirMatElems = vne::image::kVolumeDirectionMatrixElements;
constexpr float kIdentityDirection3x3[kDirMatElems] = {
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

}  // namespace

namespace vne {
namespace image {

bool NrrdLoader::canLoad(const vne::io::LoadRequest& request) const {
    if (request.asset_type != vne::io::AssetType::eVolume) {
        return false;
    }
    return isExtensionSupported(request.uri);
}

vne::io::LoadResult<vne::image::Volume> NrrdLoader::loadVolume(const vne::io::LoadRequest& request) {
    vne::io::LoadResult<vne::image::Volume> result;
    if (!load(request.uri, result.value)) {
        result.status =
            vne::io::Status::make(vne::io::failureCode(last_error_code_), getLastError(), request.uri, "NrrdLoader");
        return result;
    }
    result.status = vne::io::Status::okStatus();
    return result;
}

bool NrrdLoader::isExtensionSupported(const std::string& path) const {
    const std::string ext = vne::io::detail::lowerExtension(path);
    return ext == ".nrrd" || ext == ".nhdr";
}

bool NrrdLoader::precheck(const std::string& path) {
    using vne::io::ErrorCode;
    auto fail = [this](ErrorCode code, std::string message) {
        last_error_ = std::move(message);
        last_error_code_ = code;
        VNE_LOG_DEBUG << last_error_;
        return false;
    };

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return fail(ErrorCode::eFileNotFound, "NrrdLoader: file not found: " + path);
    }

    // Read only the header (data skipped): sizes and detached data file names, nothing allocated for voxels.
    NrrdPtr header(nrrdNew());
    NrrdIoStatePtr nio(nrrdIoStateNew());
    if (!header || !nio) {
        return fail(ErrorCode::eOutOfMemory, "NrrdLoader: failed to create Nrrd header state");
    }
    nrrdIoStateSet(nio.get(), nrrdIoStateSkipData, 1);
    std::string path_buf = path;  // nrrdLoad takes a mutable char*
    if (nrrdLoad(header.get(), path_buf.data(), nio.get())) {
        return fail(ErrorCode::eParseError, "NrrdLoader: " + takeNrrdError());
    }

    // Declared size of the voxels: checked against the same cap as every other loader, before NrrdIO allocates them.
    const std::uint64_t elements = static_cast<std::uint64_t>(nrrdElementNumber(header.get()));
    const std::uint64_t element_size = static_cast<std::uint64_t>(nrrdElementSize(header.get()));
    std::uint64_t bytes = 0;
    const bool size_ok = elements > 0U && element_size > 0U && elements <= vne::io::kMaxVolumeBytes / element_size
                         && (bytes = elements * element_size) <= vne::io::kMaxVolumeBytes;

    std::string detached_error;
    if (size_ok && nio->dataFNArr != nullptr) {
        for (unsigned int i = 0; i < nio->dataFNArr->len && detached_error.empty(); ++i) {
            if (nio->dataFN != nullptr && nio->dataFN[i] != nullptr) {
                auto resolved = vne::io::resolveReferencedPath(path, nio->dataFN[i]);
                if (!resolved.ok()) {
                    detached_error = std::string("data file \"") + nio->dataFN[i] + "\": " + resolved.status.message;
                }
            }
        }
    }
    if (size_ok && detached_error.empty() && nio->dataFNFormat != nullptr) {
        auto resolved = vne::io::resolveReferencedPath(path, nio->dataFNFormat);
        if (!resolved.ok()) {
            detached_error = std::string("data file pattern \"") + nio->dataFNFormat + "\": " + resolved.status.message;
        }
    }

    if (!size_ok) {
        return fail(ErrorCode::eInvalidDimensions, "NrrdLoader: data size is invalid, overflows, or exceeds 4 GiB");
    }
    if (!detached_error.empty()) {
        return fail(ErrorCode::ePathInvalid, "NrrdLoader: " + detached_error);
    }
    return true;
}

bool NrrdLoader::load(const std::string& path, Volume& out_volume) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    out_volume = Volume{};
    const std::lock_guard<std::mutex> lock(g_nrrd_mutex);
    if (!precheck(path)) {
        return false;
    }
    // The public contract is "no exceptions": allocation failures become errors.
    last_error_code_ = vne::io::ErrorCode::eParseError;  // default code for failures reported by loadImpl()
    try {
        const bool ok = loadImpl(path, out_volume);
        if (ok) {
            last_error_code_ = vne::io::ErrorCode::eOk;
        }
        return ok;
    } catch (const std::bad_alloc&) {
        out_volume = Volume{};
        last_error_ = "NrrdLoader: out of memory loading \"" + path + "\"";
        last_error_code_ = vne::io::ErrorCode::eOutOfMemory;
        VNE_LOG_ERROR << last_error_;
        return false;
    } catch (const std::exception& e) {
        out_volume = Volume{};
        last_error_ = std::string("NrrdLoader: unexpected error: ") + e.what();
        last_error_code_ = vne::io::ErrorCode::eUnknown;
        VNE_LOG_ERROR << last_error_;
        return false;
    }
}

bool NrrdLoader::loadImpl(const std::string& path, Volume& out_volume) {
    NrrdPtr nin_owner(nrrdNew());
    if (!nin_owner) {
        last_error_ = "NrrdLoader: failed to create Nrrd struct";
        VNE_LOG_DEBUG << last_error_;
        return false;
    }
    Nrrd* nin = nin_owner.get();

    std::string path_buf = path;  // nrrdLoad takes a mutable char*
    if (nrrdLoad(nin, path_buf.data(), nullptr)) {
        last_error_ = "NrrdLoader: " + takeNrrdError();
        VNE_LOG_DEBUG << "NrrdLoader: load failed for \"" << path << "\": "
                      << (last_error_.size() > kNrrdLoadErrorLogMaxChars
                              ? last_error_.substr(0, kNrrdLoadErrorLogMaxChars) + "..."
                              : last_error_);
        return false;
    }

    VNE_LOG_DEBUG << "NrrdLoader: loading \"" << path << "\"";

    if (nin->dim < 1 || nin->dim > 3) {
        last_error_ = "NrrdLoader: dimension 1, 2, or 3 supported, got " + std::to_string(nin->dim);
        VNE_LOG_DEBUG << last_error_;
        return false;
    }

    for (unsigned int i = 0; i < nin->dim; ++i) {
        unsigned int ks = nrrdKindSize(nin->axis[i].kind);
        if (ks >= 2) {
            last_error_ = "NrrdLoader: multi-component / non-scalar axis kind not supported (axis " + std::to_string(i)
                          + ", kind " + std::to_string(nin->axis[i].kind) + ")";
            VNE_LOG_DEBUG << last_error_;
            return false;
        }
    }

    VolumePixelType pixel_type = VolumePixelType::eUnknown;
    switch (nin->type) {
        case nrrdTypeUChar:
            pixel_type = VolumePixelType::eUint8;
            break;
        case nrrdTypeChar:
            pixel_type = VolumePixelType::eInt8;
            break;
        case nrrdTypeUShort:
            pixel_type = VolumePixelType::eUint16;
            break;
        case nrrdTypeShort:
            pixel_type = VolumePixelType::eInt16;
            break;
        case nrrdTypeUInt:
            pixel_type = VolumePixelType::eUint32;
            break;
        case nrrdTypeInt:
            pixel_type = VolumePixelType::eInt32;
            break;
        case nrrdTypeFloat:
            pixel_type = VolumePixelType::eFloat32;
            break;
        case nrrdTypeDouble:
            pixel_type = VolumePixelType::eFloat64;
            break;
        default:
            last_error_ = "NrrdLoader: unsupported pixel type";
            VNE_LOG_DEBUG << last_error_;
            return false;
    }

    int sizes[3] = {1, 1, 1};
    for (unsigned int i = 0; i < nin->dim && i < 3u; ++i) {
        sizes[i] = static_cast<int>(nin->axis[i].size);
    }
    if (sizes[0] <= 0 || sizes[1] <= 0 || sizes[2] <= 0) {
        last_error_ = "NrrdLoader: invalid sizes";
        VNE_LOG_DEBUG << last_error_;
        return false;
    }

    out_volume.dims[0] = sizes[0];
    out_volume.dims[1] = sizes[1];
    out_volume.dims[2] = sizes[2];
    out_volume.pixel_type = pixel_type;
    out_volume.components = 1;

    const size_t expected_elements = nrrdElementNumber(nin);
    const size_t expected_bytes = nrrdElementSize(nin) * expected_elements;
    const size_t vol_bytes = out_volume.byteCount();
    if (expected_bytes != vol_bytes) {
        last_error_ = "NrrdLoader: data size mismatch (file " + std::to_string(expected_bytes) + " bytes, volume "
                      + std::to_string(vol_bytes) + ")";
        VNE_LOG_DEBUG << last_error_;
        return false;
    }

    if (nin->spaceDim > 0 && nin->spaceDim <= 3) {
        for (unsigned int i = 0; i < nin->spaceDim; ++i) {
            out_volume.origin[i] = static_cast<float>(nin->spaceOrigin[i]);
        }
    }

    std::memcpy(out_volume.direction, kIdentityDirection3x3, sizeof(kIdentityDirection3x3));

    if (nin->spaceDim == 3) {
        for (int i = 0; i < kVolumeSpatialDim; ++i) {
            if (i >= static_cast<int>(nin->dim)) {
                continue;
            }
            const double dx = nin->axis[i].spaceDirection[0];
            const double dy = nin->axis[i].spaceDirection[1];
            const double dz = nin->axis[i].spaceDirection[2];
            const bool sd_valid = !std::isnan(dx) && !std::isnan(dy) && !std::isnan(dz) && !std::isinf(dx)
                                  && !std::isinf(dy) && !std::isinf(dz);
            if (sd_valid) {
                const auto fx = static_cast<float>(dx);
                const auto fy = static_cast<float>(dy);
                const auto fz = static_cast<float>(dz);
                const float len = std::sqrt(fx * fx + fy * fy + fz * fz);
                if (len > kSpaceDirectionMinLength) {
                    out_volume.spacing[i] = len;
                    out_volume.direction[volumeDirectionIndex(i, 0)] = fx / len;
                    out_volume.direction[volumeDirectionIndex(i, 1)] = fy / len;
                    out_volume.direction[volumeDirectionIndex(i, 2)] = fz / len;
                    const bool spacing_set = !std::isnan(nin->axis[i].spacing) && nin->axis[i].spacing > 0;
                    if (spacing_set) {
                        const auto from_axis = static_cast<float>(nin->axis[i].spacing);
                        if (std::fabs(from_axis - len) > kSpacingVersusDirectionLengthRelTol * std::max(len, 1.0f)) {
                            VNE_LOG_WARN << "NrrdLoader: axis " << i
                                         << " spacing field disagrees with |space direction|; using |space direction|="
                                         << len << " (spacing field was " << from_axis << ")";
                        }
                    }
                    VNE_LOG_DEBUG << "NrrdLoader: axis " << i << " space direction length=" << len << " (normalized)";
                } else {
                    VNE_LOG_WARN << "NrrdLoader: axis " << i
                                 << " space direction near zero; using identity row + axis "
                                    "spacing fallback";
                    out_volume.direction[volumeDirectionIndex(i, 0)] =
                        kIdentityDirection3x3[volumeDirectionIndex(i, 0)];
                    out_volume.direction[volumeDirectionIndex(i, 1)] =
                        kIdentityDirection3x3[volumeDirectionIndex(i, 1)];
                    out_volume.direction[volumeDirectionIndex(i, 2)] =
                        kIdentityDirection3x3[volumeDirectionIndex(i, 2)];
                    if (!std::isnan(nin->axis[i].spacing) && nin->axis[i].spacing > 0) {
                        out_volume.spacing[i] = static_cast<float>(nin->axis[i].spacing);
                    }
                }
            } else {
                if (!std::isnan(nin->axis[i].spacing) && nin->axis[i].spacing > 0) {
                    out_volume.spacing[i] = static_cast<float>(nin->axis[i].spacing);
                }
                VNE_LOG_DEBUG << "NrrdLoader: axis " << i
                              << " no valid space direction; spacing=" << out_volume.spacing[i];
            }
        }
    } else {
        for (unsigned int i = 0; i < nin->dim && i < static_cast<unsigned int>(kVolumeSpatialDim); ++i) {
            if (!std::isnan(nin->axis[i].spacing) && nin->axis[i].spacing > 0) {
                out_volume.spacing[i] = static_cast<float>(nin->axis[i].spacing);
            }
        }
        VNE_LOG_DEBUG << "NrrdLoader: spaceDim=" << nin->spaceDim << " (no 3D space directions); using spacings only";
    }

    out_volume.data.resize(vol_bytes);
    std::memcpy(out_volume.data.data(), nin->data, vol_bytes);

    switch (nin->space) {
        case nrrdSpaceRightAnteriorSuperior:
            out_volume.space = AnatomicalSpace::eRAS;
            break;
        case nrrdSpaceLeftAnteriorSuperior:
            out_volume.space = AnatomicalSpace::eLAS;
            break;
        case nrrdSpaceLeftPosteriorSuperior:
            out_volume.space = AnatomicalSpace::eLPS;
            break;
        case nrrdSpaceScannerXYZ:
            out_volume.space = AnatomicalSpace::eScannerXYZ;
            break;
        default:
            out_volume.space = AnatomicalSpace::eUnknown;
            break;
    }
    if (out_volume.space == AnatomicalSpace::eUnknown) {
        VNE_LOG_DEBUG << "NrrdLoader: no recognised `space` in header; anatomical coordinate system is unknown";
    }

    if (!out_volume.hasExactBufferSize()) {
        last_error_ = "NrrdLoader: internal buffer size error";
        VNE_LOG_DEBUG << last_error_;
        return false;
    }

    VNE_LOG_DEBUG << "NrrdLoader: loaded \"" << path << "\" dims=" << out_volume.dims[0] << "x" << out_volume.dims[1]
                  << "x" << out_volume.dims[2] << " type=" << static_cast<int>(out_volume.pixel_type) << " spacing=("
                  << out_volume.spacing[0] << "," << out_volume.spacing[1] << "," << out_volume.spacing[2]
                  << ") origin=(" << out_volume.origin[0] << "," << out_volume.origin[1] << "," << out_volume.origin[2]
                  << ")";

    return true;
}

}  // namespace image
}  // namespace vne

#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

#include "vertexnova/io/export.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/image/volume_loader.h"
#include "vertexnova/io/load_request.h"

#include <string>

namespace vne {
namespace image {

/**
 * @file nrrd_loader.h
 * @brief Loader for NRRD (.nrrd, .nhdr) 3D volumes (uses NrrdIO when available).
 */

/**
 * @class NrrdLoader
 * @brief Loader for NRRD 3D volumes (implements IVolumeLoader).
 *
 * Supports dimension 3, type uchar/uint8/ushort/uint16/float, encoding raw,
 * attached or detached data file. Spacings and (optionally) space origin are read when present.
 *
 * @warning Not thread-safe: a loader instance keeps its last error, so one instance must not be used from two threads
 *       at once. Separate instances may load concurrently (NrrdIO's global error state is serialised internally).
 */
class VNEIO_API NrrdLoader : public IVolumeLoader {
   public:
    NrrdLoader() = default;

    [[nodiscard]] bool canLoad(const vne::io::LoadRequest& request) const override;
    [[nodiscard]] vne::io::LoadResult<Volume> loadVolume(const vne::io::LoadRequest& request) override;

    /**
     * @brief Load a volume from a NRRD file (legacy API).
     * @param path Path to .nrrd or .nhdr file.
     * @param out_volume Volume to fill.
     * @return true on success, false otherwise (see getLastError()).
     */
    [[nodiscard]] bool load(const std::string& path, Volume& out_volume);
    /**
     * @brief Check if the path has a supported NRRD extension.
     * @param path File path or filename.
     * @return true if supported.
     */
    [[nodiscard]] bool isExtensionSupported(const std::string& path) const;
    [[nodiscard]] const std::string& getLastError() const noexcept { return last_error_; }

    /** @brief Error code of the last failed load (ErrorCode::eOk after a success). */
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

   private:
    [[nodiscard]] bool loadImpl(const std::string& path, Volume& out_volume);
    [[nodiscard]] bool precheck(const std::string& path);

    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace image
}  // namespace vne

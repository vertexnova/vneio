#pragma once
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
 * @file volume_dispatcher.h
 * @brief Private routing class behind loadVolume() (not installed).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_file_loader.h"

#include <string>

namespace vne::io::volume {

/**
 * @brief Routes a path to the matching reader. Keeps the error of its last call, so it is not thread-safe;
 *        loadVolume() creates one per call.
 */
class VolumeDispatcher {
   public:
    [[nodiscard]] bool load(const std::string& path, Volume& out_volume, const VolumeLoadHints& hints);
    [[nodiscard]] const std::string& getLastError() const noexcept { return last_error_; }
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

   private:
    /** Records a failed layout detection: eFileNotFound when @p path does not exist, else eInvalidDimensions. */
    bool failDetection(const std::string& path, std::string message);

    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace vne::io::volume

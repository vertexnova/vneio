#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file tar_slice_volume_reader.h
 * @brief Private reader behind the public free functions (not installed).
 *
 * A reader remembers the error of its last call, so it is not thread-safe; the public functions create a
 * fresh reader per call and report the error through Result.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <string>

namespace vne::io::volume {

class TarSliceVolumeReader {
   public:
    [[nodiscard]] bool load(const std::string& path, Volume& out_volume);
    [[nodiscard]] bool load(const std::string& path, const TarSliceVolumeLayout& layout, Volume& out_volume);
    /** Fills unset fields of @p inout_layout. On failure the last error says why (read error or no slice stack). */
    [[nodiscard]] bool detectLayout(const std::string& path, TarSliceVolumeLayout& inout_layout);
    [[nodiscard]] bool isExtensionSupported(const std::string& path) const;
    [[nodiscard]] const std::string& getLastError() const noexcept { return last_error_; }
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

   private:
    [[nodiscard]] bool loadImpl(const std::string& path, const TarSliceVolumeLayout& layout, Volume& out_volume);
    [[nodiscard]] bool fail(vne::io::ErrorCode code, std::string message);
    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace vne::io::volume

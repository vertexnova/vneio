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
 * @file gzip_flat_volume_reader.h
 * @brief Private reader behind the public free functions (not installed).
 *
 * A reader remembers the error of its last call, so it is not thread-safe; the public functions create a
 * fresh reader per call and report the error through Result.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <string>

namespace vne::io::volume {

class GzipFlatVolumeReader {
   public:
    [[nodiscard]] bool load(const std::string& path, const FlatVolumeLayout& layout, Volume& out_volume);
    [[nodiscard]] bool load(const std::string& path, Volume& out_volume);
    [[nodiscard]] bool detectLayout(const std::string& path, FlatVolumeLayout& out_layout) const;
    [[nodiscard]] bool isExtensionSupported(const std::string& path) const;
    [[nodiscard]] const std::string& getLastError() const noexcept { return last_error_; }
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

    [[nodiscard]] static bool parseLayoutHint(const std::string& hint_format, FlatVolumeLayout& out_layout);

   private:
    [[nodiscard]] bool loadImpl(const std::string& path, const FlatVolumeLayout& layout, Volume& out_volume);
    [[nodiscard]] bool fail(vne::io::ErrorCode code, std::string message);
    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace vne::io::volume

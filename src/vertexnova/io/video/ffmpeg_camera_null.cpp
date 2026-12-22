/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   July 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file ffmpeg_camera_null.cpp
 * @brief No camera support (FFmpeg built without libavdevice, or a platform with no known input device).
 */

#include "ffmpeg_camera.h"

namespace vne::io::video::detail {

void registerCameraDevices() {}

CameraInput cameraInput() {
    return {};
}

std::vector<CameraInfo> listCameraDevices() {
    return {};
}

std::string cameraUrl(const std::string& camera_id) {
    return camera_id;
}

}  // namespace vne::io::video::detail

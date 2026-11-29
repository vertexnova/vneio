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
 * @file ffmpeg_camera_v4l2.cpp
 * @brief Linux camera through FFmpeg's v4l2 input.
 */

#include "ffmpeg_camera.h"

extern "C" {
#include <libavdevice/avdevice.h>
}

namespace vne::io::video::detail {

void registerCameraDevices() {
    avdevice_register_all();
}

CameraSpec defaultCameraSpec() {
    return {"v4l2", {"/dev/video0"}};
}

}  // namespace vne::io::video::detail

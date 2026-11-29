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
 * @file ffmpeg_camera_avfoundation.cpp
 * @brief macOS camera through FFmpeg's avfoundation input (used when the FFmpeg backend is chosen on Apple).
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
    // Index 0 is typically the built-in camera.
    return {"avfoundation", {"0"}};
}

}  // namespace vne::io::video::detail

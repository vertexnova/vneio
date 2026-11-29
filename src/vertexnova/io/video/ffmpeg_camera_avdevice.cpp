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
 * @file ffmpeg_camera_avdevice.cpp
 * @brief Camera through a libavdevice input (v4l2 on Linux, avfoundation on macOS).
 *
 * CMake defines VNEIO_FFMPEG_CAMERA_FORMAT (the input name) and VNEIO_FFMPEG_CAMERA_URL (the default device)
 * for this file, so one source serves every platform that only needs those two strings.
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
    return {VNEIO_FFMPEG_CAMERA_FORMAT, {VNEIO_FFMPEG_CAMERA_URL}};
}

}  // namespace vne::io::video::detail

#pragma once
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
 * @file ffmpeg_camera.h
 * @brief Which FFmpeg input device opens the default camera on this platform (internal).
 *
 * Exactly one ffmpeg_camera_*.cpp is compiled, chosen by CMake from the target platform and whether FFmpeg's
 * libavdevice is available. ffmpeg_camera_none.cpp is used when there is no camera support.
 */

#include <string>
#include <vector>

namespace vne::io::video::detail {

struct CameraSpec {
    std::string input_format;  //!< libavdevice input name ("v4l2", "dshow", "avfoundation"); empty = no camera support
    std::vector<std::string> urls;  //!< Device names to try in order.
};

/** @brief Registers libavdevice's input devices (a no-op when it is not available). Call before opening a camera. */
void registerCameraDevices();

/** @brief Default camera description for this platform. */
[[nodiscard]] CameraSpec defaultCameraSpec();

}  // namespace vne::io::video::detail

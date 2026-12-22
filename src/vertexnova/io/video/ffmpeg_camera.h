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
 * @brief How the FFmpeg backend finds and opens cameras on this platform (internal).
 *
 * Exactly one ffmpeg_camera_*.cpp is compiled, chosen by CMake from the target platform and whether FFmpeg's
 * libavdevice is available: v4l2 (Linux), dshow (Windows), avfoundation (Apple with VNEIO_VIDEO_BACKEND=ffmpeg),
 * or none.
 */

#include "vertexnova/io/video/video_source.h"

#include <string>
#include <utility>
#include <vector>

namespace vne::io::video::detail {

/** FFmpeg dictionary entries (key, value) passed to avformat_open_input. */
using AvOptionList = std::vector<std::pair<std::string, std::string>>;

/** How this platform's libavdevice input opens a camera. */
struct CameraInput {
    std::string input_format;  //!< libavdevice input name ("v4l2", "dshow", "avfoundation"); empty = no cameras.
    /**
     * Capture modes tried in order for every device. The first ones ask for a modest size and rate that suits a
     * preview; the last is empty, so a device that offers none of them still opens in its own default mode.
     */
    std::vector<AvOptionList> modes;
    AvOptionList live_options;  //!< Added to every camera open (low-latency and buffer settings).
    /**
     * Device openCamera() tries when listCameraDevices() is empty because the input cannot enumerate devices
     * (FFmpeg's avfoundation input: "0", the system default). Empty for inputs that list their devices.
     */
    std::string default_device_id;
};

/** @brief Registers libavdevice's input devices (a no-op without libavdevice). Call before opening a camera. */
void registerCameraDevices();

/** @brief This platform's camera input; input_format is empty when the build has no camera support. */
[[nodiscard]] CameraInput cameraInput();

/**
 * @brief The cameras present now, in the order openCamera() tries them. Opens nothing for capture. Empty when there
 *        are none, or when the input cannot enumerate (see CameraInput::default_device_id).
 */
[[nodiscard]] std::vector<CameraInfo> listCameraDevices();

/** @brief The URL that avformat_open_input takes for the camera @p camera_id (a CameraInfo::id). */
[[nodiscard]] std::string cameraUrl(const std::string& camera_id);

}  // namespace vne::io::video::detail

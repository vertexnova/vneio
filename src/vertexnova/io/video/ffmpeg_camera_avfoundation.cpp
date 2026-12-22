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
 * @file ffmpeg_camera_avfoundation.cpp
 * @brief Apple camera through FFmpeg's avfoundation input, for builds that pick VNEIO_VIDEO_BACKEND=ffmpeg there.
 *
 * FFmpeg's avfoundation input cannot list devices through the libavdevice API, so listCameraDevices() is empty and
 * openCamera() tries the system default (index "0") instead; openCameraDevice() takes an index or a device name.
 * The native AVFoundation backend, the default on Apple platforms, lists every camera.
 */

#include "ffmpeg_camera.h"

extern "C" {
#include <libavdevice/avdevice.h>
}

namespace vne::io::video::detail {

void registerCameraDevices() {
    avdevice_register_all();
}

CameraInput cameraInput() {
    CameraInput input;
    input.input_format = "avfoundation";
    // avfoundation rejects a rate the device does not offer, so the default mode is the fallback.
    input.modes = {{{"video_size", "640x480"}, {"framerate", "30"}}, {{"framerate", "30"}}, {}};
    input.default_device_id = "0";
    return input;
}

std::vector<CameraInfo> listCameraDevices() {
    return {};  // not enumerable through libavdevice; see cameraInput().default_device_id
}

std::string cameraUrl(const std::string& camera_id) {
    return camera_id;  // a device index or name; video only
}

}  // namespace vne::io::video::detail

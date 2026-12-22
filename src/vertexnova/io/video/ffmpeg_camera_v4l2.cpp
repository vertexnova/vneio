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
 * @file ffmpeg_camera_v4l2.cpp
 * @brief Linux cameras through FFmpeg's v4l2 input, with V4L2 device enumeration.
 *
 * A UVC webcam usually creates two nodes: /dev/videoN for frames and /dev/videoN+1 for metadata. Only nodes whose
 * device capabilities include single-planar video capture are listed, so the metadata and IR-only nodes that make a
 * hard-coded /dev/video0 open the wrong device are skipped.
 */

#include "ffmpeg_camera.h"

#include <linux/videodev2.h>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

extern "C" {
#include <libavdevice/avdevice.h>
}

namespace {

using vne::io::video::CameraInfo;

/** The N of "videoN", or -1 when @p file_name is not a video node name. */
[[nodiscard]] int videoNodeNumber(const std::string& file_name) {
    constexpr std::string_view kPrefix = "video";
    if (file_name.size() <= kPrefix.size() || file_name.compare(0, kPrefix.size(), kPrefix) != 0) {
        return -1;
    }
    const char* first = file_name.data() + kPrefix.size();
    const char* last = file_name.data() + file_name.size();
    if (*first < '0' || *first > '9') {
        return -1;
    }
    int number = -1;
    const auto [ptr, ec] = std::from_chars(first, last, number);
    return (ec == std::errc{} && ptr == last) ? number : -1;
}

/** ioctl that retries when a signal interrupts it. */
[[nodiscard]] int ioctlRetry(const int fd, const unsigned long request, void* arg) {
    int rc = -1;
    do {
        rc = ioctl(fd, request, arg);
    } while (rc == -1 && errno == EINTR);
    return rc;
}

/** The node's name when it is a video capture device, otherwise an empty string. */
[[nodiscard]] std::string captureDeviceName(const std::string& node_path) {
    // O_NONBLOCK: querying capabilities must never wait for a busy device.
    const int fd = ::open(node_path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return {};
    }
    v4l2_capability cap{};
    const int rc = ioctlRetry(fd, VIDIOC_QUERYCAP, &cap);
    ::close(fd);
    if (rc != 0) {
        return {};
    }
    // device_caps describes this node; capabilities is the whole physical device (all its nodes).
    const std::uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) != 0U ? cap.device_caps : cap.capabilities;
    if ((caps & V4L2_CAP_VIDEO_CAPTURE) == 0U) {
        return {};
    }
    const auto* card = reinterpret_cast<const char*>(cap.card);
    std::string name(card, strnlen(card, sizeof(cap.card)));
    return name.empty() ? node_path : name;
}

}  // namespace

namespace vne::io::video::detail {

void registerCameraDevices() {
    avdevice_register_all();
}

CameraInput cameraInput() {
    CameraInput input;
    input.input_format = "v4l2";
    input.modes = {
        {{"video_size", "640x480"}, {"framerate", "30"}},
        {{"input_format", "mjpeg"}, {"video_size", "640x480"}},  // some cameras offer 640x480 only compressed
        {},                                                      // whatever the device is set to
    };
    return input;
}

std::vector<CameraInfo> listCameraDevices() {
    std::vector<std::pair<int, CameraInfo>> found;
    std::error_code ec;
    for (std::filesystem::directory_iterator it("/dev", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string file_name = it->path().filename().string();
        const int number = videoNodeNumber(file_name);
        if (number < 0) {
            continue;
        }
        const std::string node_path = it->path().string();
        std::string name = captureDeviceName(node_path);
        if (!name.empty()) {
            found.push_back({number, CameraInfo{node_path, std::move(name)}});
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<CameraInfo> cameras;
    cameras.reserve(found.size());
    for (auto& entry : found) {
        cameras.push_back(std::move(entry.second));
    }
    return cameras;
}

std::string cameraUrl(const std::string& camera_id) {
    return camera_id;  // the device node path
}

}  // namespace vne::io::video::detail

/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file 10_video_frames.cpp
 * @brief Example 10: frames from a clip or a camera, saved as PNG (needs VNEIO_BUILD_VIDEO=ON).
 *
 * Usage:
 *   10_VideoFrames [clip]          play a clip for half a second and save its first frame
 *                                  (default: testdata/videos/tiny_64x64_1s.mp4)
 *   10_VideoFrames --list-cameras  print the cameras the backend can open (id and name)
 *   10_VideoFrames --camera [id]   capture from camera <id> (default: the first that opens) and save a frame
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/video/video_source.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace {

using namespace vne::io;

/** Saves @p frame scaled to 256 x 256 as @p file_name in the output folder. */
[[nodiscard]] bool saveFrame(const video::VideoFrame& frame, const std::string& file_name) {
    image::Image picture(frame.rgba.data(), static_cast<int>(frame.width), static_cast<int>(frame.height), 4);
    const std::string png = examples::outputPath(file_name);
    return picture.resize(256, 256) && examples::succeeded(image::saveImage(png, picture), "saveImage " + png);
}

int listCameras() {
    examples::printSection("Cameras");
    const auto cameras = video::createVideoSource()->listCameras();
    if (cameras.empty()) {
        VNE_LOG_INFO << "  none found (or the " << video::videoBackendName() << " backend cannot list them)";
    }
    for (std::size_t i = 0; i < cameras.size(); ++i) {
        VNE_LOG_INFO << "  [" << i << "] " << cameras[i].name << "  (id: " << cameras[i].id << ")";
    }
    return 0;
}

/**
 * Opens a camera and saves its newest frame one second after the first arrives, so auto-exposure has settled.
 * Fails if no frame arrives within five seconds.
 */
int captureFromCamera(const std::string& camera_id) {
    const auto source = video::createVideoSource();
    const bool is_open = camera_id.empty() ? source->openCamera() : source->openCameraDevice(camera_id);
    if (!is_open) {
        VNE_LOG_WARN << "the " << video::videoBackendName() << " backend could not open "
                     << (camera_id.empty() ? std::string("a camera") : "camera '" + camera_id + "'");
        return 1;
    }
    examples::printSection("Capture camera frames for a second");
    const auto start = std::chrono::steady_clock::now();
    std::optional<std::chrono::steady_clock::time_point> first_frame_at;
    video::VideoFrame newest;
    int frame_count = 0;
    while (true) {
        // Up to five seconds for the first frame; once it is here, one more second however late it came.
        const auto now = std::chrono::steady_clock::now();
        if (first_frame_at ? now - *first_frame_at >= std::chrono::seconds(1)
                           : now - start >= std::chrono::seconds(5)) {
            break;
        }
        if (auto frame = source->pollFrame()) {
            if (!first_frame_at) {
                first_frame_at = std::chrono::steady_clock::now();
                VNE_LOG_INFO << "  first frame: " << frame->width << " x " << frame->height << " after "
                             << std::chrono::duration<double>(*first_frame_at - start).count() << " s";
            }
            ++frame_count;
            newest = std::move(*frame);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    source->close();
    if (frame_count == 0) {
        return examples::check(false, "a camera frame within five seconds") ? 0 : 1;
    }
    VNE_LOG_INFO << "  " << frame_count << " frame(s); saving the newest";
    return examples::check(saveFrame(newest, "video_camera_frame.png"), "saved a camera frame") ? 0 : 1;
}

int playClip(const std::string& clip) {
    const std::string backend = video::videoBackendName();
    const auto source = video::createVideoSource();
    if (!source->openFile(clip)) {
        // The null backend (a build without FFmpeg or AVFoundation) opens nothing, and that is correct for it.
        VNE_LOG_WARN << "the " << backend << " backend could not open " << clip;
        return backend == "null" ? 0 : 1;
    }

    examples::printSection("Poll frames for half a second");
    const auto start = std::chrono::steady_clock::now();
    int frame_count = 0;
    bool is_saved = false;
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500)) {
        if (const auto frame = source->pollFrame()) {
            ++frame_count;
            VNE_LOG_INFO << "  frame " << frame_count << ": " << frame->width << " x " << frame->height << " at "
                         << frame->timestamp_s << " s";
            if (!is_saved) {
                is_saved = saveFrame(*frame, "video_first_frame.png");
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    source->close();
    return examples::check(frame_count > 0 && is_saved, "received and saved at least one frame") ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    examples::LoggingGuard logging;
    VNE_LOG_INFO << "video backend: " << video::videoBackendName();

    const std::string first_arg = argc > 1 ? argv[1] : "";
    if (first_arg == "--list-cameras") {
        return listCameras();
    }
    if (first_arg == "--camera") {
        return captureFromCamera(argc > 2 ? argv[2] : "");
    }
    return playClip(examples::inputPath(argc, argv, "videos/tiny_64x64_1s.mp4"));
}

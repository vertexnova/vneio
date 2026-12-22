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
 * @brief Example 10: play a clip for half a second and save its first frame as PNG (needs VNEIO_BUILD_VIDEO=ON).
 *
 * Usage: 10_VideoFrames [clip]   (default: testdata/videos/tiny_64x64_1s.mp4)
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/video/video_source.h"

#include <chrono>
#include <string>
#include <thread>

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;
    const std::string clip = examples::inputPath(argc, argv, "videos/tiny_64x64_1s.mp4");
    const std::string backend = video::videoBackendName();
    VNE_LOG_INFO << "video backend: " << backend;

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
                image::Image first(frame->rgba.data(),
                                   static_cast<int>(frame->width),
                                   static_cast<int>(frame->height),
                                   4);
                const std::string png = examples::outputPath("video_first_frame.png");
                is_saved =
                    first.resize(256, 256) && examples::succeeded(image::saveImage(png, first), "saveImage " + png);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    source->close();
    return examples::check(frame_count > 0 && is_saved, "received and saved at least one frame") ? 0 : 1;
}

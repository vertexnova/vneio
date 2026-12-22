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
 * @file 11_video_frames.cpp
 * @brief Example 11: decode a clip and save the first frame as PNG (needs VNEIO_BUILD_VIDEO=ON).
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/video/video_source.h"

#include <chrono>
#include <string>
#include <thread>

namespace vne::io::examples {

int runVideoFramesExample();

int runVideoFramesExample() {
    LoggingGuard logging_guard;
    VNE_LOG_INFO << "video backend: " << video::videoBackendName();

    const std::string clip = std::string(VNEIO_TESTDATA_DIR) + "/videos/tiny_64x64_1s.mp4";
    const auto source = video::createVideoSource();
    if (!source->openFile(clip)) {
        VNE_LOG_WARN << "could not open " << clip << " with the " << video::videoBackendName()
                     << " backend; nothing to show (this is expected for the null backend)";
        return std::string(video::videoBackendName()) == "null" ? 0 : 1;
    }

    printSection("Poll frames for half a second");
    const auto start = std::chrono::steady_clock::now();
    int count = 0;
    bool saved = false;
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500)) {
        if (auto frame = source->pollFrame()) {
            ++count;
            VNE_LOG_INFO << "  frame " << count << ": " << frame->width << "x" << frame->height
                         << " at t=" << frame->timestamp_s << " s";
            if (!saved) {
                const vne::io::image::Image image(frame->rgba.data(),
                                                  static_cast<int>(frame->width),
                                                  static_cast<int>(frame->height),
                                                  4);
                vne::io::image::Image enlarged = image;
                const std::string png = tmpPath("video_first_frame.png");
                if (!check(enlarged.resize(256, 256) && enlarged.saveToFile(png, "png"), ("wrote " + png).c_str())) {
                    return 1;
                }
                saved = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    source->close();
    return check(count > 0 && saved, "received at least one frame") ? 0 : 1;
}

}  // namespace vne::io::examples

int main() {
    return vne::io::examples::runVideoFramesExample();
}

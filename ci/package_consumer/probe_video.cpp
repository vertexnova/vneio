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
 * @file probe_video.cpp
 * @brief Package consumer: exercises vne::io::video.
 */

#include "probes.h"

#include "vertexnova/io/video/video_source.h"

#include <cstddef>
#include <string>

bool probeVideo(const std::string& testdata, std::string& report) {
    const auto source = vne::io::video::createVideoSource();
    const bool opened = source->openFile(testdata + "/videos/tiny_64x64_1s.mp4");
    source->close();
    const std::size_t camera_count = source->listCameras().size();  // links the camera API; CI has no camera
    report = std::string("video: backend ") + vne::io::video::videoBackendName()
             + (opened ? ", opened the clip" : ", could not open the clip") + ", " + std::to_string(camera_count)
             + " camera(s)";
    // The null backend cannot open anything and that is correct for it.
    return opened || std::string(vne::io::video::videoBackendName()) == "null";
}

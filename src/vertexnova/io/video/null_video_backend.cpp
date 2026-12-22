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
 * @file null_video_backend.cpp
 * @brief createVideoSource() for builds without a media backend (CMake compiles exactly one backend file).
 */

#include "vertexnova/io/video/video_source.h"

namespace vne::io::video {

std::unique_ptr<IVideoSource> createVideoSource() {
    return createNullVideoSource();
}

const char* videoBackendName() noexcept {
    return "null";
}

}  // namespace vne::io::video

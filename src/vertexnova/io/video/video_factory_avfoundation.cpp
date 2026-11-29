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
 * @file video_factory_avfoundation.cpp
 * @brief createVideoSource() for the avfoundation backend (CMake compiles exactly one video_factory_*.cpp).
 */

#include "avfoundation_video_source.h"

#include "vertexnova/io/video/video_source_factory.h"

namespace vne::io::video {

std::unique_ptr<IVideoSource> createVideoSource() {
    return std::make_unique<AvFoundationVideoSource>();
}

const char* videoBackendName() noexcept {
    return "avfoundation";
}

}  // namespace vne::io::video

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
 * @file null_video_source.cpp
 * @brief NullVideoSource and createNullVideoSource().
 */

#include "null_video_source.h"

#include "vertexnova/io/video/video_source_factory.h"
#include "vertexnova/logging/logging.h"

CREATE_VNE_LOGGER_CATEGORY("vne.io.video.null_video_source")

namespace vne::io::video {

bool NullVideoSource::openFile(const std::string& path) {
    VNE_LOG_WARN << "NullVideoSource::openFile: this build of VneIo has no video backend ('" << path << "')";
    return false;
}

bool NullVideoSource::openCamera() {
    VNE_LOG_WARN << "NullVideoSource::openCamera: this build of VneIo has no video backend";
    return false;
}

void NullVideoSource::close() {}

void NullVideoSource::play() {}

void NullVideoSource::pause() {}

std::optional<VideoFrame> NullVideoSource::pollFrame() {
    return std::nullopt;
}

std::unique_ptr<IVideoSource> createNullVideoSource() {
    return std::make_unique<NullVideoSource>();
}

}  // namespace vne::io::video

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
 * @file video_source_factory.h
 * @brief Creates the video source this build of VneIo was configured with.
 *
 * The backend is chosen by CMake (VNEIO_VIDEO_BACKEND): AVFoundation on Apple platforms, the HTML video element
 * under Emscripten, FFmpeg elsewhere when it is found, otherwise a source that always fails to open.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/video/video_source.h"

#include <memory>

namespace vne::io::video {

/** @brief A new source using this build's backend. */
[[nodiscard]] VNEIO_API std::unique_ptr<IVideoSource> createVideoSource();

/** @brief A source that fails every open (for platforms or tests without a backend). */
[[nodiscard]] VNEIO_API std::unique_ptr<IVideoSource> createNullVideoSource();

/** @brief Name of the backend behind createVideoSource(): "ffmpeg", "avfoundation", "web" or "null". */
[[nodiscard]] VNEIO_API const char* videoBackendName() noexcept;

}  // namespace vne::io::video

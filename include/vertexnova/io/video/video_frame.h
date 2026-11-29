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
 * @file video_frame.h
 * @brief One decoded video frame as tightly packed RGBA8 pixels.
 */

#include <cstdint>
#include <vector>

namespace vne::io::video {

/** Largest frame side accepted from any backend; larger frames are dropped. */
inline constexpr std::uint32_t kMaxVideoFrameSide = 16384U;

/** @brief A decoded frame: @c width x @c height pixels, 4 bytes each (R, G, B, A), top row first, no row padding. */
struct VideoFrame {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;  //!< width * height * 4 bytes.
    /**
     * Presentation time in seconds: position in the file for file sources, or time since the camera started for
     * live sources. 0 when the backend cannot say.
     */
    double timestamp_s = 0.0;

    /** @brief True when the buffer holds exactly width * height RGBA pixels and the size is within limits. */
    [[nodiscard]] bool isValid() const noexcept {
        if (width == 0U || height == 0U || width > kMaxVideoFrameSide || height > kMaxVideoFrameSide) {
            return false;
        }
        return rgba.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    }
};

}  // namespace vne::io::video

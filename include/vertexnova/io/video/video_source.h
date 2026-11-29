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
 * @file video_source.h
 * @brief Interface of a video file or camera that produces RGBA frames.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/video/video_frame.h"

#include <optional>
#include <string>

namespace vne::io::video {

/**
 * @class IVideoSource
 * @brief Decodes a local video file or captures the default camera, and hands out the newest frame on request.
 *
 * Files loop when they reach the end and play in real time: pollFrame() returns a frame only once its presentation
 * time is due, and returns the newest decoded frame, so a slow consumer skips frames instead of falling behind.
 *
 * @note Thread safety: call open*, close, play and pause from one thread (normally the one that owns the source).
 *       pollFrame() may be called from that thread while a backend decodes on its own worker thread.
 */
class VNEIO_API IVideoSource {
   public:
    virtual ~IVideoSource() = default;

    /** @brief Opens a local video file and starts playing. @return false on failure (the reason is logged). */
    [[nodiscard]] virtual bool openFile(const std::string& path) = 0;
    /** @brief Opens the default camera and starts capturing. @return false if denied or unavailable. */
    [[nodiscard]] virtual bool openCamera() = 0;
    /** @brief Stops decoding or capture and releases all resources. Safe to call when nothing is open. */
    virtual void close() = 0;

    virtual void play() = 0;
    virtual void pause() = 0;

    /** @brief The newest frame if one is due since the last call, otherwise nullopt. Never blocks. */
    [[nodiscard]] virtual std::optional<VideoFrame> pollFrame() = 0;

    [[nodiscard]] virtual bool isOpen() const noexcept = 0;
    [[nodiscard]] virtual bool isPlaying() const noexcept = 0;
};

}  // namespace vne::io::video

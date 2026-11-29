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
 * @brief Video files and cameras as RGBA frames: VideoFrame, IVideoSource and the factory for this build's backend.
 *
 * The backend is chosen by CMake (VNEIO_VIDEO_BACKEND): AVFoundation on Apple platforms, the HTML video element
 * under Emscripten, FFmpeg elsewhere when it is found, otherwise a source that always fails to open.
 */

#include "vertexnova/io/export.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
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

/**
 * @class IVideoSource
 * @brief Decodes a local video file or captures the default camera, and hands out the newest frame on request.
 *
 * Files loop when they reach the end and play in real time: pollFrame() returns a frame only once its presentation
 * time is due, and returns the newest decoded frame, so a slow consumer skips frames instead of falling behind.
 *
 * @warning Not thread-safe: call open*, close, play and pause from one thread (normally the one that owns the source).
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

/** @brief A new source using this build's backend. */
[[nodiscard]] VNEIO_API std::unique_ptr<IVideoSource> createVideoSource();

/** @brief A source that fails every open (for platforms or tests without a backend). */
[[nodiscard]] VNEIO_API std::unique_ptr<IVideoSource> createNullVideoSource();

/** @brief Name of the backend behind createVideoSource(): "ffmpeg", "avfoundation", "web" or "null". */
[[nodiscard]] VNEIO_API const char* videoBackendName() noexcept;

}  // namespace vne::io::video

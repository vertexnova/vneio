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
 * @file web_video_source.h
 * @brief Browser (Emscripten) video source backed by an HTMLVideoElement.
 *
 * @details Decodes a file (from the preloaded virtual filesystem, handed to the browser as a Blob URL) or the
 *          camera (getUserMedia) into an HTMLVideoElement, then reads each frame back as RGBA8 through an
 *          offscreen 2-D canvas, so the frames look the same as those of the native backends.
 */

#include "vertexnova/io/video/video_source.h"

namespace vne::io::video {

/** @brief HTMLVideoElement-backed source for the wasm target. */
class WebVideoSource final : public IVideoSource {
   public:
    WebVideoSource() = default;
    ~WebVideoSource() override;

    WebVideoSource(const WebVideoSource&) = delete;
    WebVideoSource& operator=(const WebVideoSource&) = delete;
    WebVideoSource(WebVideoSource&&) noexcept = default;
    WebVideoSource& operator=(WebVideoSource&&) noexcept = default;

    [[nodiscard]] bool openFile(const std::string& path) override;
    [[nodiscard]] bool openCamera() override;
    void close() override;

    void play() override;
    void pause() override;

    [[nodiscard]] std::optional<VideoFrame> pollFrame() override;

    [[nodiscard]] bool isOpen() const noexcept override;
    [[nodiscard]] bool isPlaying() const noexcept override;

   private:
    /** @return false if the JS camera request was denied (clears open_). */
    [[nodiscard]] bool syncCameraState() const;

    // Mutable: getUserMedia completes asynchronously and may update these from const queries.
    mutable bool open_ = false;
    mutable bool playing_ = false;
    mutable bool camera_pending_ = false;
    VideoFrame frame_;  //!< Reused destination buffer to avoid per-frame reallocation.
};

}  // namespace vne::io::video

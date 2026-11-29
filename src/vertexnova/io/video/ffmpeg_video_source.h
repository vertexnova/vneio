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
 * @file ffmpeg_video_source.h
 * @brief FFmpeg (libav) file and camera video source (internal; created through createVideoSource()).
 */

#include "vertexnova/io/video/video_source.h"

#include <memory>
#include <string>

namespace vne::io::video {

/**
 * @brief Decodes local video files and captures the default camera with FFmpeg.
 * @note The camera needs libavdevice; without it openCamera() fails with a warning.
 */
class FfmpegVideoSource final : public IVideoSource {
   public:
    FfmpegVideoSource();
    ~FfmpegVideoSource() override;
    FfmpegVideoSource(const FfmpegVideoSource&) = delete;
    FfmpegVideoSource& operator=(const FfmpegVideoSource&) = delete;
    FfmpegVideoSource(FfmpegVideoSource&&) noexcept;
    FfmpegVideoSource& operator=(FfmpegVideoSource&&) noexcept;

    [[nodiscard]] bool openFile(const std::string& path) override;
    [[nodiscard]] bool openCamera() override;
    void close() override;
    void play() override;
    void pause() override;
    [[nodiscard]] std::optional<VideoFrame> pollFrame() override;
    [[nodiscard]] bool isOpen() const noexcept override;
    [[nodiscard]] bool isPlaying() const noexcept override;

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace vne::io::video

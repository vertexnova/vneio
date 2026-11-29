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
 * @file null_video_source.h
 * @brief Source for builds without a media backend: every open fails.
 */

#include "vertexnova/io/video/video_source.h"

namespace vne::io::video {

/** @brief Always fails open*(); used when no backend is available. */
class NullVideoSource final : public IVideoSource {
   public:
    NullVideoSource() = default;
    ~NullVideoSource() override = default;

    [[nodiscard]] bool openFile(const std::string& path) override;
    [[nodiscard]] bool openCamera() override;
    void close() override;
    void play() override;
    void pause() override;
    [[nodiscard]] std::optional<VideoFrame> pollFrame() override;
    [[nodiscard]] bool isOpen() const noexcept override { return false; }
    [[nodiscard]] bool isPlaying() const noexcept override { return false; }
};

}  // namespace vne::io::video

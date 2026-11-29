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
 * @file avfoundation_video_source.h
 * @brief Apple AVFoundation file and camera video source (C++ API, Objective-C++ implementation; internal).
 */

#include "vertexnova/io/video/video_source.h"

#include <memory>
#include <string>

namespace vne::io::video {

/**
 * @brief Decodes local video files and captures the default webcam via AVFoundation.
 * @note Available on macOS / iOS builds only. The header stays ObjC-free.
 */
class AvFoundationVideoSource final : public IVideoSource {
   public:
    AvFoundationVideoSource();
    ~AvFoundationVideoSource() override;

    AvFoundationVideoSource(const AvFoundationVideoSource&) = delete;
    AvFoundationVideoSource& operator=(const AvFoundationVideoSource&) = delete;
    AvFoundationVideoSource(AvFoundationVideoSource&&) noexcept;
    AvFoundationVideoSource& operator=(AvFoundationVideoSource&&) noexcept;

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
    /** ObjC capture delegate bridge (defined in `.mm`). */
    friend struct AvFoundationVideoCaptureBridge;
    std::unique_ptr<Impl> impl_;
};

}  // namespace vne::io::video

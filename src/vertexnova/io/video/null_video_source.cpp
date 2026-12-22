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
 * @brief The null video source (every open fails) and createNullVideoSource(), compiled in every build.
 */

#include "vertexnova/io/video/video_source.h"

#include "vertexnova/logging/logging.h"

CREATE_VNE_LOGGER_CATEGORY("vne.io.video.null_source")

namespace {

using vne::io::video::IVideoSource;
using vne::io::video::VideoFrame;

/** Always fails open*(); used when no backend is available. */
class NullVideoSource final : public IVideoSource {
   public:
    [[nodiscard]] bool openFile(const std::string& path) override {
        VNE_LOG_WARN << "NullVideoSource::openFile: this build of VneIo has no video backend ('" << path << "')";
        return false;
    }
    [[nodiscard]] bool openCamera() override {
        VNE_LOG_WARN << "NullVideoSource::openCamera: this build of VneIo has no video backend";
        return false;
    }
    [[nodiscard]] bool openCameraDevice(const std::string& camera_id) override {
        VNE_LOG_WARN << "NullVideoSource::openCameraDevice: this build of VneIo has no video backend ('" << camera_id
                     << "')";
        return false;
    }
    [[nodiscard]] std::vector<vne::io::video::CameraInfo> listCameras() override { return {}; }
    void close() override {}
    void play() override {}
    void pause() override {}
    [[nodiscard]] std::optional<VideoFrame> pollFrame() override { return std::nullopt; }
    [[nodiscard]] bool isOpen() const noexcept override { return false; }
    [[nodiscard]] bool isPlaying() const noexcept override { return false; }
};

}  // namespace

namespace vne::io::video {

std::unique_ptr<IVideoSource> createNullVideoSource() {
    return std::make_unique<NullVideoSource>();
}

}  // namespace vne::io::video

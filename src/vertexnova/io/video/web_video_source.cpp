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
 * @file web_video_source.cpp
 * @brief Browser video backend, also defining createVideoSource() for VNEIO_VIDEO_BACKEND=web: an HTMLVideoElement read
 * back through an offscreen 2-D canvas. Compiled only when targeting Emscripten (CMake selects this file).
 */

#include "vertexnova/io/video/video_source.h"

#include "vertexnova/logging/logging.h"

#include <emscripten/emscripten.h>

#include <cstdint>
#include <fstream>
#include <vector>

namespace {
CREATE_VNE_LOGGER_CATEGORY("vne.io.video.web")

// ---------------------------------------------------------------------------
// JS glue. All browser state lives on a single `globalThis.__vneVid` object:
//   video   : the HTMLVideoElement currently playing
//   canvas  : offscreen 2-D canvas used to read frames back
//   ctx     : its 2-D context (willReadFrequently for fast getImageData)
//   url     : object URL to revoke on close (file mode only)
//   hasNew  : set by requestVideoFrameCallback when a new frame is ready
//   rvfc    : whether requestVideoFrameCallback is available (else always-new)
// ---------------------------------------------------------------------------

// clang-format off
EM_JS(int, vneWebVideoOpenBlob, (const std::uint8_t* data, int size), {
    try {
        var S = (globalThis.__vneVid = globalThis.__vneVid || {});
        if (S.video) { try { S.video.pause(); } catch (e) {} }
        if (S.url)   { try { URL.revokeObjectURL(S.url); } catch (e) {} S.url = null; }

        // Copy out of the wasm heap (slice detaches from the growable buffer).
        var bytes = HEAPU8.subarray(data, data + size).slice();
        var url = URL.createObjectURL(new Blob([bytes], { type: 'video/mp4' }));

        var vid = document.createElement('video');
        vid.muted = true;
        vid.loop = true;
        vid.autoplay = true;
        vid.playsInline = true;
        vid.src = url;

        S.hasNew = false;
        var pump = function () {
            S.hasNew = true;
            if (vid.requestVideoFrameCallback) { vid.requestVideoFrameCallback(pump); }
        };
        if (vid.requestVideoFrameCallback) { vid.requestVideoFrameCallback(pump); S.rvfc = true; }
        else { S.rvfc = false; }

        vid.play().catch(function (e) { console.warn('vne video: autoplay blocked', e); });

        if (!S.canvas) {
            S.canvas = document.createElement('canvas');
            S.ctx = S.canvas.getContext('2d', { willReadFrequently: true });
        }
        S.video = vid;
        S.url = url;
        S.playing = true;
        return 1;
    } catch (e) { console.error('vneWebVideoOpenBlob', e); return 0; }
});

EM_JS(int, vneWebVideoOpenCamera, (), {
    try {
        var S = (globalThis.__vneVid = globalThis.__vneVid || {});
        if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) { return 0; }
        var vid = document.createElement('video');
        vid.muted = true;
        vid.autoplay = true;
        vid.playsInline = true;
        S.hasNew = false;
        S.rvfc = false;
        S.cameraReady = false;
        S.cameraError = null;
        if (!S.canvas) {
            S.canvas = document.createElement('canvas');
            S.ctx = S.canvas.getContext('2d', { willReadFrequently: true });
        }
        S.video = vid;
        S.url = null;
        // Not playing until getUserMedia resolves successfully.
        S.playing = false;
        navigator.mediaDevices.getUserMedia({ video: true, audio: false }).then(function (stream) {
            vid.srcObject = stream;
            var pump = function () {
                S.hasNew = true;
                if (vid.requestVideoFrameCallback) { vid.requestVideoFrameCallback(pump); }
            };
            if (vid.requestVideoFrameCallback) { vid.requestVideoFrameCallback(pump); S.rvfc = true; }
            S.cameraReady = true;
            S.cameraError = null;
            S.playing = true;
            vid.play().catch(function (e) { console.warn('vne camera: play blocked', e); });
        }).catch(function (e) {
            console.error('vne getUserMedia', e);
            S.cameraReady = false;
            S.cameraError = (e && e.name) ? String(e.name) : 'getUserMedia failed';
            S.playing = false;
        });
        return 1;
    } catch (e) { console.error('vneWebVideoOpenCamera', e); return 0; }
});

// 1 = camera ready, 0 = pending/non-camera, -1 = permission/error.
EM_JS(int, vneWebVideoCameraStatus, (), {
    var S = globalThis.__vneVid;
    if (!S) { return 0; }
    if (S.cameraError) { return -1; }
    if (S.cameraReady) { return 1; }
    return 0;
});

EM_JS(void, vneWebVideoClose, (), {
    var S = globalThis.__vneVid;
    if (!S) { return; }
    try {
        if (S.video) {
            S.video.pause();
            if (S.video.srcObject) {
                S.video.srcObject.getTracks().forEach(function (t) { t.stop(); });
                S.video.srcObject = null;
            }
            S.video.removeAttribute('src');
        }
    } catch (e) {}
    if (S.url) { try { URL.revokeObjectURL(S.url); } catch (e) {} S.url = null; }
    S.video = null;
    S.playing = false;
    S.hasNew = false;
    S.cameraReady = false;
    S.cameraError = null;
});

EM_JS(void, vneWebVideoSetPlaying, (int playing), {
    var S = globalThis.__vneVid;
    if (!S || !S.video) { return; }
    S.playing = !!playing;
    if (playing) { S.video.play().catch(function (e) {}); }
    else { S.video.pause(); }
});

// Playback position (or time since the camera started) in milliseconds.
EM_JS(double, vneWebVideoTimeMs, (), {
    var S = globalThis.__vneVid;
    if (!S || !S.video) { return 0; }
    return S.video.currentTime * 1000.0;
});

EM_JS(int, vneWebVideoWidth, (), {
    var S = globalThis.__vneVid;
    return (S && S.video) ? (S.video.videoWidth | 0) : 0;
});

EM_JS(int, vneWebVideoHeight, (), {
    var S = globalThis.__vneVid;
    return (S && S.video) ? (S.video.videoHeight | 0) : 0;
});

// Returns 1 and writes w*h*4 RGBA bytes into `dst` when a new frame is available;
// 0 when nothing new / not ready; -1 when `capacity` is too small (caller resizes).
EM_JS(int, vneWebVideoReadFrame, (std::uint8_t* dst, int capacity), {
    var S = globalThis.__vneVid;
    if (!S || !S.video) { return 0; }
    var vid = S.video;
    if (vid.readyState < 2) { return 0; }
    var w = vid.videoWidth | 0;
    var h = vid.videoHeight | 0;
    if (w <= 0 || h <= 0) { return 0; }
    if (!S.rvfc) { S.hasNew = !vid.paused; }  // fallback: treat every poll as new while playing
    if (!S.hasNew) { return 0; }
    var need = w * h * 4;
    if (capacity < need) { return -1; }
    if (S.canvas.width !== w || S.canvas.height !== h) { S.canvas.width = w; S.canvas.height = h; }
    try {
        S.ctx.drawImage(vid, 0, 0, w, h);
        var img = S.ctx.getImageData(0, 0, w, h);
        HEAPU8.set(img.data, dst);
    } catch (e) { console.error('vne readFrame', e); return 0; }
    S.hasNew = false;
    return 1;
});

// clang-format on

using vne::io::video::IVideoSource;
using vne::io::video::kMaxVideoFrameSide;
using vne::io::video::VideoFrame;

constexpr double kMillisecondsPerSecond = 1000.0;

/** @brief HTMLVideoElement-backed source for the wasm target. */
class WebVideoSource final : public IVideoSource {
   public:
    WebVideoSource() = default;
    ~WebVideoSource() override;

    WebVideoSource(const WebVideoSource&) = delete;
    WebVideoSource& operator=(const WebVideoSource&) = delete;
    // Not movable: a source is used through std::unique_ptr<IVideoSource>.
    WebVideoSource(WebVideoSource&&) = delete;
    WebVideoSource& operator=(WebVideoSource&&) = delete;

    [[nodiscard]] bool openFile(const std::string& path) override;
    [[nodiscard]] bool openCamera() override;
    [[nodiscard]] bool openCameraDevice(const std::string& camera_id) override;
    [[nodiscard]] std::vector<vne::io::video::CameraInfo> listCameras() override;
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
    mutable bool is_open_ = false;
    mutable bool is_playing_ = false;
    mutable bool is_camera_pending_ = false;
    VideoFrame frame_;  //!< Reused destination buffer to avoid per-frame reallocation.
};

WebVideoSource::~WebVideoSource() {
    close();
}

bool WebVideoSource::openFile(const std::string& path) {
    close();
    if (path.empty()) {
        VNE_LOG_WARN << "WebVideoSource::openFile: empty path";
        return false;
    }

    // The file is preloaded into the Emscripten virtual filesystem; read its bytes
    // and hand them to the browser as a Blob URL for the <video> element.
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        VNE_LOG_ERROR << "WebVideoSource::openFile: cannot open '" << path << "'";
        return false;
    }
    const auto size = static_cast<std::streamsize>(file.tellg());
    if (size <= 0) {
        VNE_LOG_ERROR << "WebVideoSource::openFile: empty file '" << path << "'";
        return false;
    }
    file.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        VNE_LOG_ERROR << "WebVideoSource::openFile: read failed '" << path << "'";
        return false;
    }

    if (vneWebVideoOpenBlob(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        VNE_LOG_ERROR << "WebVideoSource::openFile: HTMLVideoElement creation failed";
        return false;
    }
    is_open_ = true;
    is_playing_ = true;
    VNE_LOG_DEBUG << "WebVideoSource: opened file '" << path << "' (" << size << " bytes)";
    return true;
}

bool WebVideoSource::openCamera() {
    close();
    if (vneWebVideoOpenCamera() != 1) {
        VNE_LOG_WARN << "WebVideoSource::openCamera: getUserMedia unavailable";
        return false;
    }
    // Request accepted; readiness/denial is reported asynchronously via camera status.
    is_open_ = true;
    is_playing_ = false;
    is_camera_pending_ = true;
    VNE_LOG_DEBUG << "WebVideoSource: camera permission requested";
    return true;
}

bool WebVideoSource::openCameraDevice(const std::string& camera_id) {
    // The browser picks the camera (and asks the user); only its default can be requested from here.
    if (!camera_id.empty()) {
        VNE_LOG_WARN << "WebVideoSource::openCameraDevice: the browser chooses the camera; '" << camera_id
                     << "' cannot be selected (pass an empty id for the default)";
        return false;
    }
    return openCamera();
}

std::vector<vne::io::video::CameraInfo> WebVideoSource::listCameras() {
    return {};  // device labels need a permission prompt first; the browser offers its own picker
}

void WebVideoSource::close() {
    if (is_open_ || is_camera_pending_) {
        vneWebVideoClose();
    }
    is_open_ = false;
    is_playing_ = false;
    is_camera_pending_ = false;
    frame_ = {};
}

void WebVideoSource::play() {
    if (!is_open_ || !syncCameraState()) {
        return;
    }
    if (is_camera_pending_) {
        return;
    }
    is_playing_ = true;
    vneWebVideoSetPlaying(1);
}

void WebVideoSource::pause() {
    if (!is_open_) {
        return;
    }
    is_playing_ = false;
    vneWebVideoSetPlaying(0);
}

bool WebVideoSource::syncCameraState() const {
    if (!is_camera_pending_) {
        return is_open_;
    }
    const int status = vneWebVideoCameraStatus();
    if (status < 0) {
        VNE_LOG_WARN << "WebVideoSource: camera permission denied or getUserMedia failed";
        is_open_ = false;
        is_playing_ = false;
        is_camera_pending_ = false;
        vneWebVideoClose();
        return false;
    }
    if (status > 0) {
        is_camera_pending_ = false;
        is_playing_ = true;
        VNE_LOG_DEBUG << "WebVideoSource: camera ready";
    }
    return is_open_;
}

bool WebVideoSource::isOpen() const noexcept {
    return syncCameraState();
}

bool WebVideoSource::isPlaying() const noexcept {
    if (!syncCameraState()) {
        return false;
    }
    return is_open_ && is_playing_ && !is_camera_pending_;
}

std::optional<VideoFrame> WebVideoSource::pollFrame() {
    if (!syncCameraState() || !is_open_ || !is_playing_ || is_camera_pending_) {
        return std::nullopt;
    }
    const int w = vneWebVideoWidth();
    const int h = vneWebVideoHeight();
    // Bounded so width * height * 4 stays below INT_MAX (the JS glue takes the byte capacity as an int).
    if (w <= 0 || h <= 0 || static_cast<std::uint32_t>(w) > kMaxVideoFrameSide
        || static_cast<std::uint32_t>(h) > kMaxVideoFrameSide) {
        return std::nullopt;
    }
    const std::size_t need = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U;
    if (frame_.rgba.size() != need) {
        frame_.rgba.resize(need);
    }
    const int result = vneWebVideoReadFrame(frame_.rgba.data(), static_cast<int>(frame_.rgba.size()));
    if (result != 1) {
        return std::nullopt;  // 0 = nothing new; -1 = resized, next poll picks it up
    }
    frame_.width = static_cast<std::uint32_t>(w);
    frame_.height = static_cast<std::uint32_t>(h);
    frame_.timestamp_s = static_cast<double>(vneWebVideoTimeMs()) / kMillisecondsPerSecond;
    return std::move(frame_);
}

}  // namespace

namespace vne::io::video {

std::unique_ptr<IVideoSource> createVideoSource() {
    return std::make_unique<WebVideoSource>();
}

const char* videoBackendName() noexcept {
    return "web";
}

}  // namespace vne::io::video

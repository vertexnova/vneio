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
 * @file ffmpeg_video_source.cpp
 * @brief FFmpeg video backend: a worker thread decodes, pollFrame() takes the newest due frame. Defines
 *        createVideoSource() for builds configured with VNEIO_VIDEO_BACKEND=ffmpeg.
 *
 * Every FFmpeg I/O call made for an open source can be interrupted: close() raises an abort flag that FFmpeg's
 * interrupt callback reports, so a camera that stops delivering frames or a stalled network stream cannot keep
 * close() waiting on the decode thread.
 *
 * FFmpeg's own messages go to vnelogging (category vne.io.video.ffmpeg) instead of stderr: errors as errors,
 * warnings as warnings, information as debug. Installing the callback is process-wide, as FFmpeg has one log
 * callback; it happens once, when the first source is created.
 */

#include "vertexnova/io/video/video_source.h"

#include "ffmpeg_camera.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}

CREATE_VNE_LOGGER_CATEGORY("vne.io.video.ffmpeg")

namespace {

using vne::io::video::CameraInfo;
using vne::io::video::IVideoSource;
using vne::io::video::kMaxVideoFrameSide;
using vne::io::video::VideoFrame;
using vne::io::video::detail::AvOptionList;

/** How long the worker sleeps while paused, and between retries when no frame was ready. */
constexpr std::chrono::milliseconds kPausedWait{10};
constexpr std::chrono::milliseconds kRetryDelay{5};

/** Longest FFmpeg log line passed on; FFmpeg truncates longer ones. */
constexpr std::size_t kMaxFfmpegLogLine = 1024;

/**
 * Set while this thread tries camera capture modes one after another: a mode the device rejects is expected, so
 * FFmpeg's errors and warnings about it are logged as debug, and openCameraIn() reports the outcome itself.
 */
thread_local bool g_is_probing_camera_modes = false;

/** Marks the current thread as probing camera modes for its lifetime. */
class CameraModeProbe {
   public:
    CameraModeProbe() noexcept { g_is_probing_camera_modes = true; }
    ~CameraModeProbe() { g_is_probing_camera_modes = false; }
    CameraModeProbe(const CameraModeProbe&) = delete;
    CameraModeProbe& operator=(const CameraModeProbe&) = delete;
    CameraModeProbe(CameraModeProbe&&) = delete;
    CameraModeProbe& operator=(CameraModeProbe&&) = delete;
};

/**
 * FFmpeg's log callback: formats the message with FFmpeg's own "[component @ address]" prefix and hands it to
 * vnelogging at the matching level. Verbose and debug output is dropped before it is formatted.
 */
void ffmpegLogCallback(void* av_class_ptr, const int level, const char* format, va_list args) {
    if (level > AV_LOG_INFO || format == nullptr) {
        return;
    }
    thread_local int s_print_prefix = 1;  // FFmpeg tracks whether the next chunk starts a new line
    char line[kMaxFfmpegLogLine];
    va_list args_copy;
    va_copy(args_copy, args);
    const int written = av_log_format_line2(av_class_ptr,
                                            level,
                                            format,
                                            args_copy,
                                            line,
                                            static_cast<int>(sizeof(line)),
                                            &s_print_prefix);
    va_end(args_copy);
    if (written <= 0) {
        return;
    }
    std::string message(line);
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
        message.pop_back();
    }
    if (message.empty()) {
        return;
    }
    // libswscale warns when it has no CPU-specific code for a conversion (yuv420p to RGBA on many ARM builds) and
    // then uses its portable code: same pixels, so it is information, not a problem with the video.
    const bool is_performance_note = message.find("No accelerated colorspace conversion") != std::string::npos;
    if (is_performance_note) {
        VNE_LOG_DEBUG << "FFmpeg: " << message;
    } else if (level <= AV_LOG_ERROR && !g_is_probing_camera_modes) {
        VNE_LOG_ERROR << "FFmpeg: " << message;
    } else if (level <= AV_LOG_WARNING && !g_is_probing_camera_modes) {
        VNE_LOG_WARN << "FFmpeg: " << message;
    } else {
        VNE_LOG_DEBUG << "FFmpeg: " << message;
    }
}

/** Routes FFmpeg's log into vnelogging; once per process. */
void installFfmpegLogCallback() {
    static std::once_flag s_once;
    std::call_once(s_once, []() { av_log_set_callback(&ffmpegLogCallback); });
}

[[nodiscard]] std::string avErrorString(const int err) {
    char buf[AV_ERROR_MAX_STRING_SIZE];
    if (av_strerror(err, buf, sizeof(buf)) == 0) {
        return buf;
    }
    return "unknown FFmpeg error";
}

/**
 * Camera opens trade probing for start-up time: frames are not buffered ahead, and stream analysis stops after
 * half a second instead of the five seconds FFmpeg allows a file.
 */
[[nodiscard]] const AvOptionList& liveCameraOptions() {
    static const AvOptionList kOptions = {{"fflags", "nobuffer"},
                                          {"analyzeduration", "500000"},
                                          {"probesize", "2000000"}};
    return kOptions;
}

/** "key=value key=value", for logging which capture mode opened. */
[[nodiscard]] std::string describeOptions(const AvOptionList& options) {
    if (options.empty()) {
        return "device default";
    }
    std::string text;
    for (const auto& [key, value] : options) {
        text += (text.empty() ? "" : " ") + key + "=" + value;
    }
    return text;
}

[[nodiscard]] bool frameSizeAcceptable(const int width, const int height) noexcept {
    return width > 0 && height > 0 && static_cast<std::uint32_t>(width) <= kMaxVideoFrameSide
           && static_cast<std::uint32_t>(height) <= kMaxVideoFrameSide;
}

/**
 * @brief Decodes local video files and captures cameras with FFmpeg (V4L2 on Linux, DirectShow on Windows).
 * @note Cameras need libavdevice; without it listCameras() is empty and openCamera() fails with a warning.
 */
class FfmpegVideoSource final : public IVideoSource {
   public:
    FfmpegVideoSource();
    ~FfmpegVideoSource() override;
    FfmpegVideoSource(const FfmpegVideoSource&) = delete;
    FfmpegVideoSource& operator=(const FfmpegVideoSource&) = delete;
    // Not movable: the decode thread and capture callbacks hold pointers into the source.
    FfmpegVideoSource(FfmpegVideoSource&&) = delete;
    FfmpegVideoSource& operator=(FfmpegVideoSource&&) = delete;

    [[nodiscard]] bool openFile(const std::string& path) override;
    [[nodiscard]] bool openCamera() override;
    [[nodiscard]] bool openCameraDevice(const std::string& camera_id) override;
    [[nodiscard]] std::vector<CameraInfo> listCameras() override;
    void close() override;
    void play() override;
    void pause() override;
    [[nodiscard]] std::optional<VideoFrame> pollFrame() override;
    [[nodiscard]] bool isOpen() const noexcept override;
    [[nodiscard]] bool isPlaying() const noexcept override;

   private:
    /** Opens @p camera_id in the first capture mode it accepts; the source must be closed. */
    [[nodiscard]] bool openCameraIn(const vne::io::video::detail::CameraInput& input,
                                    const AVInputFormat* input_format,
                                    const std::string& camera_id);
    void startCapture();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct FfmpegVideoSource::Impl {
    enum class Mode {
        eNone = 0,
        eFile = 1,
        eCamera = 2,
    };

    // Read by isOpen() and by the worker while the owner thread changes them.
    std::atomic<Mode> mode{Mode::eNone};
    std::atomic<bool> is_playing{false};
    bool should_loop_file = true;

    AVFormatContext* format_ctx = nullptr;
    AVCodecContext* codec_ctx = nullptr;
    SwsContext* sws_ctx = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* rgba_frame = nullptr;
    AVPacket* packet = nullptr;
    int video_stream_index = -1;
    std::vector<std::uint8_t> rgba_buffer;

    // Last geometry/format successfully wired into sws_ctx / rgba_frame (not codec_ctx).
    int sws_src_width = 0;
    int sws_src_height = 0;
    AVPixelFormat sws_src_pix_fmt = AV_PIX_FMT_NONE;

    // File playback: hold one decoded sample and release it when its PTS is due on a monotonic wall clock.
    // These fields belong to the worker thread; other threads ask for changes through reanchor_requested.
    bool has_pending_file_frame = false;
    VideoFrame pending_file_frame;
    double pending_file_pts_sec = 0.0;
    bool is_file_clock_active = false;
    std::chrono::steady_clock::time_point file_clock_origin{};
    double file_media_origin_sec = 0.0;
    std::atomic<bool> reanchor_requested{false};

    std::chrono::steady_clock::time_point camera_start{};

    // Latest-frame handoff from the decode worker to pollFrame (non-blocking).
    std::mutex frame_mutex;
    VideoFrame latest_frame;
    bool has_new_frame = false;

    std::thread worker;
    std::atomic<bool> worker_running{false};
    // Raised while the worker is being stopped; FFmpeg polls it through interruptCallback and abandons blocking I/O.
    std::atomic<bool> abort_requested{false};
    std::mutex worker_mutex;
    std::condition_variable worker_cv;

    void storeFrame(VideoFrame out) {
        std::lock_guard<std::mutex> lock(frame_mutex);
        latest_frame = std::move(out);
        has_new_frame = true;
    }

    [[nodiscard]] std::optional<VideoFrame> takeFrame() {
        std::lock_guard<std::mutex> lock(frame_mutex);
        if (!has_new_frame) {
            return std::nullopt;
        }
        has_new_frame = false;
        return std::move(latest_frame);
    }

    void clearFrame() {
        std::lock_guard<std::mutex> lock(frame_mutex);
        latest_frame = {};
        has_new_frame = false;
    }

    void clearPendingFileFrame() {
        has_pending_file_frame = false;
        pending_file_frame = {};
        pending_file_pts_sec = 0.0;
    }

    void resetFileClock() {
        is_file_clock_active = false;
        file_media_origin_sec = 0.0;
    }

    void reanchorFileClockToPending() {
        if (!has_pending_file_frame) {
            resetFileClock();
            return;
        }
        const double media_t = pending_file_pts_sec - file_media_origin_sec;
        const auto media_duration = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(std::max(0.0, media_t)));
        file_clock_origin = std::chrono::steady_clock::now() - media_duration;
        is_file_clock_active = true;
    }

    /** FFmpeg's AVIOInterruptCB: non-zero makes the blocking call it guards return AVERROR_EXIT. */
    static int interruptCallback(void* opaque) {
        return static_cast<const Impl*>(opaque)->abort_requested.load() ? 1 : 0;
    }

    void stopWorker() {
        abort_requested.store(true);  // unblocks a worker stuck in av_read_frame
        worker_running.store(false);
        worker_cv.notify_all();
        if (worker.joinable()) {
            worker.join();
        }
        abort_requested.store(false);
    }

    void startWorker() {
        stopWorker();
        worker_running.store(true);
        worker = std::thread([this]() {
            try {
                workerMain();
            } catch (const std::exception& e) {
                // An escaping exception would terminate the process; stop decoding and say why.
                VNE_LOG_ERROR << "FfmpegVideoSource: decode thread stopped: " << e.what();
                worker_running.store(false);
            }
        });
    }

    void notifyWorker() { worker_cv.notify_all(); }

    /** Stops the worker, then frees every FFmpeg object. Must run on the owner thread. */
    void freeContexts() {
        stopWorker();
        clearPendingFileFrame();
        resetFileClock();
        clearFrame();
        if (sws_ctx != nullptr) {
            sws_freeContext(sws_ctx);
            sws_ctx = nullptr;
        }
        if (rgba_frame != nullptr) {
            av_frame_free(&rgba_frame);
        }
        if (frame != nullptr) {
            av_frame_free(&frame);
        }
        if (packet != nullptr) {
            av_packet_free(&packet);
        }
        if (codec_ctx != nullptr) {
            avcodec_free_context(&codec_ctx);
        }
        if (format_ctx != nullptr) {
            avformat_close_input(&format_ctx);
        }
        video_stream_index = -1;
        rgba_buffer.clear();
        sws_src_width = 0;
        sws_src_height = 0;
        sws_src_pix_fmt = AV_PIX_FMT_NONE;
    }

    /** (Re)creates the RGBA scratch buffer and scaler for a source of the given size and format. */
    [[nodiscard]] bool configureScaler(const int width, const int height, const AVPixelFormat src_format) {
        if (!frameSizeAcceptable(width, height)) {
            VNE_LOG_WARN << "FfmpegVideoSource: unsupported frame size " << width << "x" << height;
            return false;
        }
        if (sws_ctx != nullptr) {
            sws_freeContext(sws_ctx);
            sws_ctx = nullptr;
        }
        const int buffer_size = av_image_get_buffer_size(AV_PIX_FMT_RGBA, width, height, 1);
        if (buffer_size <= 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: av_image_get_buffer_size failed";
            return false;
        }
        rgba_buffer.resize(static_cast<std::size_t>(buffer_size));
        if (av_image_fill_arrays(rgba_frame->data,
                                 rgba_frame->linesize,
                                 rgba_buffer.data(),
                                 AV_PIX_FMT_RGBA,
                                 width,
                                 height,
                                 1)
            < 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: av_image_fill_arrays failed";
            return false;
        }
        sws_ctx = sws_getContext(width,
                                 height,
                                 src_format,
                                 width,
                                 height,
                                 AV_PIX_FMT_RGBA,
                                 SWS_BILINEAR,
                                 nullptr,
                                 nullptr,
                                 nullptr);
        if (sws_ctx == nullptr) {
            VNE_LOG_ERROR << "FfmpegVideoSource: sws_getContext failed";
            return false;
        }
        sws_src_width = width;
        sws_src_height = height;
        sws_src_pix_fmt = src_format;
        return true;
    }

    /**
     * Opens @p url with @p input_format (nullptr for a file) and the given dictionary options, then sets up the
     * decoder. A failure to open is logged at @p open_failure_is_error level, since trying camera modes in turn
     * expects some to fail.
     */
    [[nodiscard]] bool openInput(const std::string& url,
                                 const AVInputFormat* input_format,
                                 const AvOptionList& option_list,
                                 const bool open_failure_is_error) {
        freeContexts();

        AVFormatContext* fmt = avformat_alloc_context();
        if (fmt == nullptr) {
            VNE_LOG_ERROR << "FfmpegVideoSource: avformat_alloc_context failed";
            return false;
        }
        fmt->interrupt_callback.callback = &Impl::interruptCallback;
        fmt->interrupt_callback.opaque = this;

        AVDictionary* options = nullptr;
        for (const auto& [key, value] : option_list) {
            av_dict_set(&options, key.c_str(), value.c_str(), 0);
        }
        const int open_rc = avformat_open_input(&fmt, url.c_str(), input_format, &options);  // frees fmt on failure
        av_dict_free(&options);
        if (open_rc < 0) {
            if (open_failure_is_error) {
                VNE_LOG_ERROR << "FfmpegVideoSource: cannot open '" << url << "': " << avErrorString(open_rc);
            } else {
                VNE_LOG_DEBUG << "FfmpegVideoSource: cannot open '" << url << "' (" << describeOptions(option_list)
                              << "): " << avErrorString(open_rc);
            }
            return false;
        }
        format_ctx = fmt;

        if (avformat_find_stream_info(format_ctx, nullptr) < 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: avformat_find_stream_info failed";
            freeContexts();
            return false;
        }

        video_stream_index = av_find_best_stream(format_ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (video_stream_index < 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: no video stream";
            freeContexts();
            return false;
        }

        AVStream* stream = format_ctx->streams[video_stream_index];
        const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (codec == nullptr) {
            VNE_LOG_ERROR << "FfmpegVideoSource: decoder not found";
            freeContexts();
            return false;
        }

        codec_ctx = avcodec_alloc_context3(codec);
        if (codec_ctx == nullptr || avcodec_parameters_to_context(codec_ctx, stream->codecpar) < 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: cannot set up the decoder context";
            freeContexts();
            return false;
        }
        if (avcodec_open2(codec_ctx, codec, nullptr) < 0) {
            VNE_LOG_ERROR << "FfmpegVideoSource: avcodec_open2 failed";
            freeContexts();
            return false;
        }

        frame = av_frame_alloc();
        rgba_frame = av_frame_alloc();
        packet = av_packet_alloc();
        if (frame == nullptr || rgba_frame == nullptr || packet == nullptr) {
            VNE_LOG_ERROR << "FfmpegVideoSource: frame/packet alloc failed";
            freeContexts();
            return false;
        }
        // Some inputs (an MJPEG camera, for one) only know their pixel format once a frame is decoded; the scaler
        // is then built for the first frame by convertCurrentFrameToRgba().
        if (codec_ctx->pix_fmt != AV_PIX_FMT_NONE && codec_ctx->width > 0 && codec_ctx->height > 0
            && !configureScaler(codec_ctx->width, codec_ctx->height, codec_ctx->pix_fmt)) {
            freeContexts();
            return false;
        }
        return true;
    }

    [[nodiscard]] bool rewindFile() {
        if (format_ctx == nullptr || video_stream_index < 0) {
            return false;
        }
        if (av_seek_frame(format_ctx, video_stream_index, 0, AVSEEK_FLAG_BACKWARD) < 0) {
            return false;
        }
        avcodec_flush_buffers(codec_ctx);
        clearPendingFileFrame();
        resetFileClock();
        return true;
    }

    [[nodiscard]] double framePtsSeconds() const {
        if (format_ctx == nullptr || video_stream_index < 0 || frame == nullptr) {
            return 0.0;
        }
        const AVStream* stream = format_ctx->streams[video_stream_index];
        int64_t ts = frame->best_effort_timestamp;
        if (ts == AV_NOPTS_VALUE) {
            ts = frame->pts;
        }
        if (ts == AV_NOPTS_VALUE) {
            return 0.0;
        }
        const double pts_sec = static_cast<double>(ts) * av_q2d(stream->time_base);
        if (!std::isfinite(pts_sec) || pts_sec < 0.0) {
            return 0.0;
        }
        return pts_sec;
    }

    [[nodiscard]] std::optional<VideoFrame> convertCurrentFrameToRgba() {
        // Rebuild the scaler if the decoded size/format changes (some cameras renegotiate).
        const auto frame_fmt = static_cast<AVPixelFormat>(frame->format);
        if (sws_ctx == nullptr || frame->width != sws_src_width || frame->height != sws_src_height
            || frame_fmt != sws_src_pix_fmt) {
            if (!configureScaler(frame->width, frame->height, frame_fmt)) {
                return std::nullopt;
            }
        }

        sws_scale(sws_ctx, frame->data, frame->linesize, 0, frame->height, rgba_frame->data, rgba_frame->linesize);

        VideoFrame out;
        out.width = static_cast<std::uint32_t>(frame->width);
        out.height = static_cast<std::uint32_t>(frame->height);
        const std::size_t row_bytes = static_cast<std::size_t>(out.width) * 4U;
        out.rgba.resize(row_bytes * out.height);
        const auto src_stride = static_cast<std::size_t>(rgba_frame->linesize[0]);
        if (src_stride == row_bytes) {
            std::memcpy(out.rgba.data(), rgba_frame->data[0], row_bytes * out.height);
        } else {
            for (std::uint32_t y = 0; y < out.height; ++y) {
                std::memcpy(out.rgba.data() + static_cast<std::size_t>(y) * row_bytes,
                            rgba_frame->data[0] + static_cast<std::size_t>(y) * src_stride,
                            row_bytes);
            }
        }
        return out;
    }

    /** Decodes the next video frame immediately (camera path, or to fill the pending file frame). */
    [[nodiscard]] std::optional<VideoFrame> decodeOneFrameImmediate() {
        if (format_ctx == nullptr || codec_ctx == nullptr) {
            return std::nullopt;
        }

        int rewinds = 0;
        while (worker_running.load()) {
            const int read_rc = av_read_frame(format_ctx, packet);
            if (read_rc < 0) {
                if (mode.load() == Mode::eFile && should_loop_file && rewinds++ < 1 && rewindFile()) {
                    continue;
                }
                return std::nullopt;
            }

            if (packet->stream_index != video_stream_index) {
                av_packet_unref(packet);
                continue;
            }

            const int send_rc = avcodec_send_packet(codec_ctx, packet);
            av_packet_unref(packet);
            if (send_rc < 0) {
                VNE_LOG_WARN << "FfmpegVideoSource: avcodec_send_packet: " << avErrorString(send_rc);
                continue;
            }

            while (true) {
                const int recv_rc = avcodec_receive_frame(codec_ctx, frame);
                if (recv_rc == AVERROR(EAGAIN) || recv_rc == AVERROR_EOF) {
                    break;
                }
                if (recv_rc < 0) {
                    VNE_LOG_WARN << "FfmpegVideoSource: avcodec_receive_frame: " << avErrorString(recv_rc);
                    break;
                }
                if (auto out = convertCurrentFrameToRgba()) {
                    out->timestamp_s =
                        mode.load() == Mode::eCamera
                            ? std::chrono::duration<double>(std::chrono::steady_clock::now() - camera_start).count()
                            : framePtsSeconds();
                    return out;
                }
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] bool decodeNextFileSampleIntoPending() {
        auto decoded = decodeOneFrameImmediate();
        if (!decoded) {
            return false;
        }
        pending_file_pts_sec = decoded->timestamp_s;
        pending_file_frame = std::move(*decoded);
        has_pending_file_frame = true;
        return true;
    }

    /** Waits until the pending file frame's PTS is due (or playback stops). */
    [[nodiscard]] bool waitUntilPendingFileFrameDue() {
        while (worker_running.load() && is_playing.load()) {
            const auto now = std::chrono::steady_clock::now();
            if (!is_file_clock_active) {
                file_clock_origin = now;
                file_media_origin_sec = pending_file_pts_sec;
                is_file_clock_active = true;
            }
            const double media_t = pending_file_pts_sec - file_media_origin_sec;
            const double elapsed = std::chrono::duration<double>(now - file_clock_origin).count();
            if (elapsed >= media_t) {
                return true;
            }
            const auto sleep_for = std::chrono::duration<double>(std::min(media_t - elapsed, 0.005));
            std::unique_lock<std::mutex> lock(worker_mutex);
            worker_cv.wait_for(lock, std::chrono::duration_cast<std::chrono::milliseconds>(sleep_for), [this]() {
                return !worker_running.load() || !is_playing.load();
            });
        }
        return false;
    }

    void workerMain() {
        while (worker_running.load()) {
            if (!is_playing.load() || mode.load() == Mode::eNone || format_ctx == nullptr) {
                std::unique_lock<std::mutex> lock(worker_mutex);
                worker_cv.wait_for(lock, kPausedWait, [this]() {
                    return !worker_running.load()
                           || (is_playing.load() && mode.load() != Mode::eNone && format_ctx != nullptr);
                });
                continue;
            }
            // play() after a pause asks for the clock to be re-anchored; only this thread touches the clock.
            if (reanchor_requested.exchange(false) && mode.load() == Mode::eFile) {
                reanchorFileClockToPending();
            }

            if (mode.load() == Mode::eCamera) {
                if (auto decoded = decodeOneFrameImmediate()) {
                    storeFrame(std::move(*decoded));
                } else {
                    std::this_thread::sleep_for(kRetryDelay);
                }
                continue;
            }

            // File: decode ahead, then publish only when the PTS is due.
            if (!has_pending_file_frame && !decodeNextFileSampleIntoPending()) {
                std::this_thread::sleep_for(kRetryDelay);
                continue;
            }
            if (!waitUntilPendingFileFrameDue()) {
                continue;
            }
            has_pending_file_frame = false;
            storeFrame(std::move(pending_file_frame));
        }
    }
};

FfmpegVideoSource::FfmpegVideoSource()
    : impl_(std::make_unique<Impl>()) {
    installFfmpegLogCallback();
    vne::io::video::detail::registerCameraDevices();
}

FfmpegVideoSource::~FfmpegVideoSource() {
    close();
}

bool FfmpegVideoSource::openFile(const std::string& path) {
    close();
    if (path.empty()) {
        VNE_LOG_WARN << "FfmpegVideoSource::openFile: empty path";
        return false;
    }
    if (!impl_->openInput(path, nullptr, {}, true)) {
        return false;
    }
    impl_->mode.store(Impl::Mode::eFile);
    impl_->clearPendingFileFrame();
    impl_->resetFileClock();
    impl_->clearFrame();
    impl_->is_playing.store(true);
    impl_->startWorker();
    VNE_LOG_DEBUG << "FfmpegVideoSource: opened file '" << path << "'";
    return true;
}

bool FfmpegVideoSource::openCamera() {
    close();
    const vne::io::video::detail::CameraInput input = vne::io::video::detail::cameraInput();
    if (input.input_format.empty()) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCamera: no camera support in this build or platform";
        return false;
    }
    const AVInputFormat* input_format = av_find_input_format(input.input_format.c_str());
    if (input_format == nullptr) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCamera: FFmpeg has no '" << input.input_format << "' input";
        return false;
    }
    const std::vector<CameraInfo> cameras = vne::io::video::detail::listCameraDevices();
    if (cameras.empty()) {
        // An input that cannot enumerate still has a system default to try.
        if (!input.default_device_id.empty() && openCameraIn(input, input_format, input.default_device_id)) {
            return true;
        }
        VNE_LOG_WARN << "FfmpegVideoSource::openCamera: no camera found";
        return false;
    }
    for (const CameraInfo& camera : cameras) {
        if (openCameraIn(input, input_format, camera.id)) {
            return true;
        }
    }
    VNE_LOG_WARN << "FfmpegVideoSource::openCamera: none of the " << cameras.size() << " camera(s) opened";
    return false;
}

bool FfmpegVideoSource::openCameraDevice(const std::string& camera_id) {
    close();
    if (camera_id.empty()) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCameraDevice: empty camera id";
        return false;
    }
    const vne::io::video::detail::CameraInput input = vne::io::video::detail::cameraInput();
    if (input.input_format.empty()) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCameraDevice: no camera support in this build or platform";
        return false;
    }
    const AVInputFormat* input_format = av_find_input_format(input.input_format.c_str());
    if (input_format == nullptr) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCameraDevice: FFmpeg has no '" << input.input_format << "' input";
        return false;
    }
    if (!openCameraIn(input, input_format, camera_id)) {
        VNE_LOG_WARN << "FfmpegVideoSource::openCameraDevice: cannot open camera '" << camera_id << "'";
        return false;
    }
    return true;
}

std::vector<CameraInfo> FfmpegVideoSource::listCameras() {
    return vne::io::video::detail::listCameraDevices();
}

bool FfmpegVideoSource::openCameraIn(const vne::io::video::detail::CameraInput& input,
                                     const AVInputFormat* input_format,
                                     const std::string& camera_id) {
    const std::string url = vne::io::video::detail::cameraUrl(camera_id);
    const std::vector<AvOptionList> default_mode_only = {{}};
    const std::vector<AvOptionList>& modes = input.modes.empty() ? default_mode_only : input.modes;
    for (const AvOptionList& mode : modes) {
        AvOptionList options = liveCameraOptions();
        options.insert(options.end(), input.live_options.begin(), input.live_options.end());
        options.insert(options.end(), mode.begin(), mode.end());
        bool is_opened = false;
        {
            const CameraModeProbe probe;
            is_opened = impl_->openInput(url, input_format, options, false);
        }
        if (is_opened) {
            VNE_LOG_INFO << "FfmpegVideoSource: opened camera '" << url << "' (" << describeOptions(mode) << ", "
                         << impl_->codec_ctx->width << "x" << impl_->codec_ctx->height << ")";
            startCapture();
            return true;
        }
    }
    return false;
}

void FfmpegVideoSource::startCapture() {
    impl_->mode.store(Impl::Mode::eCamera);
    impl_->camera_start = std::chrono::steady_clock::now();
    impl_->clearFrame();
    impl_->is_playing.store(true);
    impl_->startWorker();
}

void FfmpegVideoSource::close() {
    if (impl_ == nullptr) {
        return;
    }
    impl_->is_playing.store(false);
    impl_->freeContexts();  // joins the worker first, so nothing reads the state below afterwards
    impl_->mode.store(Impl::Mode::eNone);
}

void FfmpegVideoSource::play() {
    if (impl_ == nullptr || impl_->mode.load() == Impl::Mode::eNone) {
        return;
    }
    if (impl_->mode.load() == Impl::Mode::eFile) {
        impl_->reanchor_requested.store(true);  // the worker owns the clock; it re-anchors on resume
    }
    impl_->is_playing.store(true);
    impl_->notifyWorker();
}

void FfmpegVideoSource::pause() {
    if (impl_ != nullptr) {
        impl_->is_playing.store(false);
        impl_->notifyWorker();
    }
}

std::optional<VideoFrame> FfmpegVideoSource::pollFrame() {
    if (impl_ == nullptr || !impl_->is_playing.load()) {
        return std::nullopt;
    }
    return impl_->takeFrame();
}

bool FfmpegVideoSource::isOpen() const noexcept {
    return impl_ != nullptr && impl_->mode.load() != Impl::Mode::eNone;
}

bool FfmpegVideoSource::isPlaying() const noexcept {
    return impl_ != nullptr && impl_->is_playing.load();
}

}  // namespace

namespace vne::io::video {

std::unique_ptr<IVideoSource> createVideoSource() {
    return std::make_unique<FfmpegVideoSource>();
}

const char* videoBackendName() noexcept {
    return "ffmpeg";
}

}  // namespace vne::io::video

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
 * @file avfoundation_video_source.mm
 * @brief AVFoundation video backend, also defining createVideoSource() for VNEIO_VIDEO_BACKEND=avfoundation:
 * AVAssetReader for files (decoded on the polling thread) and AVCaptureSession for the camera (frames arrive on a
 * capture queue).
 */

#include "vertexnova/io/video/video_source.h"

#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// This file only builds with Apple's clang. CF-to-Objective-C bridging needs C-style casts such as
// (id)kCVPixelBufferPixelFormatTypeKey, which -Wold-style-cast flags.
#pragma clang diagnostic ignored "-Wold-style-cast"

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

CREATE_VNE_LOGGER_CATEGORY("vne.io.video.avfoundation")

@interface VneVideoCaptureDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@property(nonatomic, assign) void* owner;
@end

namespace {

using vne::io::video::CameraInfo;
using vne::io::video::IVideoSource;
using vne::io::video::kMaxVideoFrameSide;
using vne::io::video::VideoFrame;

[[nodiscard]] bool copyPixelBufferToRgba(CVPixelBufferRef pixel_buffer, VideoFrame& out) {
    if (pixel_buffer == nullptr) {
        return false;
    }
    if (CVPixelBufferLockBaseAddress(pixel_buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        return false;
    }

    const auto width = static_cast<std::uint32_t>(CVPixelBufferGetWidth(pixel_buffer));
    const auto height = static_cast<std::uint32_t>(CVPixelBufferGetHeight(pixel_buffer));
    const auto src_bpr = static_cast<std::size_t>(CVPixelBufferGetBytesPerRow(pixel_buffer));
    const auto* src = static_cast<const std::uint8_t*>(CVPixelBufferGetBaseAddress(pixel_buffer));
    const OSType format = CVPixelBufferGetPixelFormatType(pixel_buffer);

    if (src == nullptr || width == 0U || height == 0U || width > kMaxVideoFrameSide || height > kMaxVideoFrameSide) {
        CVPixelBufferUnlockBaseAddress(pixel_buffer, kCVPixelBufferLock_ReadOnly);
        return false;
    }

    if (format != kCVPixelFormatType_32BGRA && format != kCVPixelFormatType_32RGBA) {
        static std::atomic<bool> s_unsupported_format_warned{false};
        if (!s_unsupported_format_warned.exchange(true)) {
            const char fourcc[5] = {
                static_cast<char>((format >> 24) & 0xff),
                static_cast<char>((format >> 16) & 0xff),
                static_cast<char>((format >> 8) & 0xff),
                static_cast<char>(format & 0xff),
                '\0',
            };
            VNE_LOG_WARN << "AvFoundationVideoSource: unsupported CVPixelBuffer format OSType="
                         << static_cast<std::uint32_t>(format) << " ('" << fourcc << "')";
        }
        CVPixelBufferUnlockBaseAddress(pixel_buffer, kCVPixelBufferLock_ReadOnly);
        return false;
    }

    out.width = width;
    out.height = height;
    out.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U);

    if (format == kCVPixelFormatType_32BGRA) {
        for (std::uint32_t y = 0; y < height; ++y) {
            const std::uint8_t* row = src + static_cast<std::size_t>(y) * src_bpr;
            std::uint8_t* dst = out.rgba.data() + static_cast<std::size_t>(y) * width * 4U;
            for (std::uint32_t x = 0; x < width; ++x) {
                const std::size_t i = static_cast<std::size_t>(x) * 4U;
                dst[i + 0U] = row[i + 2U];
                dst[i + 1U] = row[i + 1U];
                dst[i + 2U] = row[i + 0U];
                dst[i + 3U] = row[i + 3U];
            }
        }
    } else {
        for (std::uint32_t y = 0; y < height; ++y) {
            const std::uint8_t* row = src + static_cast<std::size_t>(y) * src_bpr;
            std::uint8_t* dst = out.rgba.data() + static_cast<std::size_t>(y) * width * 4U;
            std::memcpy(dst, row, static_cast<std::size_t>(width) * 4U);
        }
    }

    CVPixelBufferUnlockBaseAddress(pixel_buffer, kCVPixelBufferLock_ReadOnly);
    return true;
}

/** UTF-8 copy of @p text, or an empty string for nil. */
[[nodiscard]] std::string toStdString(NSString* text) {
    const char* utf8 = (text != nil) ? [text UTF8String] : nullptr;
    return (utf8 != nullptr) ? std::string(utf8) : std::string();
}

/**
 * Video capture devices, the system default first. From macOS 14 / iOS 17 a discovery session finds built-in and
 * external (USB, Continuity) cameras. Older systems have no external device type usable on every Apple platform
 * (AVCaptureDeviceTypeExternalUnknown is macOS-only), so there the older device list is used, which includes
 * external cameras too.
 */
[[nodiscard]] NSArray<AVCaptureDevice*>* videoCaptureDevices() {
    NSMutableArray<AVCaptureDevice*>* devices = nil;
    if (@available(macOS 14.0, iOS 17.0, *)) {
        NSArray<AVCaptureDeviceType>* types =
            @[ AVCaptureDeviceTypeBuiltInWideAngleCamera, AVCaptureDeviceTypeExternal ];
        AVCaptureDeviceDiscoverySession* discovery =
            [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:types
                                                                   mediaType:AVMediaTypeVideo
                                                                    position:AVCaptureDevicePositionUnspecified];
        devices = [NSMutableArray arrayWithArray:discovery.devices];
    } else {
        // Deprecated since macOS 10.15 / iOS 10 in favour of the discovery session, but the only call that lists
        // external cameras on both platforms before macOS 14 / iOS 17.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        devices = [NSMutableArray arrayWithArray:[AVCaptureDevice devicesWithMediaType:AVMediaTypeVideo]];
#pragma clang diagnostic pop
    }
    AVCaptureDevice* default_device = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    if (default_device != nil) {
        [devices removeObject:default_device];
        [devices insertObject:default_device atIndex:0];
    }
    return devices;
}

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
    // Not movable: the decode thread and capture callbacks hold pointers into the source.
    AvFoundationVideoSource(AvFoundationVideoSource&&) = delete;
    AvFoundationVideoSource& operator=(AvFoundationVideoSource&&) = delete;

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
    /** Starts a capture session on @p device; the source must be closed. */
    [[nodiscard]] bool openCaptureDevice(AVCaptureDevice* device);

    struct Impl;
    /** ObjC capture delegate bridge (defined in `.mm`). */
    friend struct AvFoundationVideoCaptureBridge;
    std::unique_ptr<Impl> impl_;
};

struct AvFoundationVideoSource::Impl {
    enum class Mode {
        eNone = 0,
        eFile = 1,
        eCamera = 2,
    };

    Mode mode = Mode::eNone;
    std::atomic<bool> is_playing{false};
    bool should_loop_file = true;

    AVAssetReader* __strong reader = nil;
    AVAssetReaderTrackOutput* __strong track_output = nil;
    NSURL* __strong file_url = nil;

    AVCaptureSession* __strong session = nil;
    AVCaptureVideoDataOutput* __strong video_output = nil;
    VneVideoCaptureDelegate* __strong capture_delegate = nil;
    dispatch_queue_t capture_queue = nullptr;

    std::chrono::steady_clock::time_point camera_start{};

    std::mutex frame_mutex;
    VideoFrame latest_frame;
    bool has_new_frame = false;

    // File playback: hold one decoded sample and release it when PTS is due on a
    // monotonic wall clock. Re-anchored on open / play / loop.
    bool has_pending_file_frame = false;
    VideoFrame pending_file_frame;
    double pending_file_pts_sec = 0.0;
    bool is_file_clock_active = false;
    std::chrono::steady_clock::time_point file_clock_origin{};
    double file_media_origin_sec = 0.0;

    void storeFrame(VideoFrame frame) {
        std::lock_guard<std::mutex> lock(frame_mutex);
        latest_frame = std::move(frame);
        has_new_frame = true;
    }

    [[nodiscard]] std::optional<VideoFrame> takeFrame() {
        std::lock_guard<std::mutex> lock(frame_mutex);
        if (!has_new_frame) {
            return std::nullopt;
        }
        has_new_frame = false;
        return latest_frame;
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

    [[nodiscard]] bool startFileReader() {
        if (file_url == nil) {
            return false;
        }
        @autoreleasepool {
            AVURLAsset* asset = [AVURLAsset URLAssetWithURL:file_url options:nil];
            if (asset == nil) {
                VNE_LOG_ERROR << "AvFoundationVideoSource: failed to create AVURLAsset";
                return false;
            }

            NSError* error = nil;
            AVAssetReader* new_reader = [[AVAssetReader alloc] initWithAsset:asset error:&error];
            if (new_reader == nil) {
                const char* msg = (error != nil) ? [[error localizedDescription] UTF8String] : "unknown";
                VNE_LOG_ERROR << "AvFoundationVideoSource: AVAssetReader init failed: " << (msg != nullptr ? msg : "");
                return false;
            }

            // The synchronous accessor is deprecated since macOS 15, but its replacement is asynchronous-only and
            // needs newer minimum OS versions than VneIo supports; this runs on the caller's thread by design.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType:AVMediaTypeVideo];
#pragma clang diagnostic pop
            if (tracks.count == 0) {
                VNE_LOG_ERROR << "AvFoundationVideoSource: no video track";
                return false;
            }

            NSDictionary* settings = @{
                (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
            };
            AVAssetReaderTrackOutput* output = [[AVAssetReaderTrackOutput alloc] initWithTrack:tracks[0]
                                                                                outputSettings:settings];
            output.alwaysCopiesSampleData = NO;
            if (![new_reader canAddOutput:output]) {
                VNE_LOG_ERROR << "AvFoundationVideoSource: cannot add track output";
                return false;
            }
            [new_reader addOutput:output];
            if (![new_reader startReading]) {
                const char* msg =
                    (new_reader.error != nil) ? [[new_reader.error localizedDescription] UTF8String] : "unknown";
                VNE_LOG_ERROR << "AvFoundationVideoSource: startReading failed: " << (msg != nullptr ? msg : "");
                return false;
            }

            reader = new_reader;
            track_output = output;
            return true;
        }
    }

    [[nodiscard]] bool decodeNextFileSampleIntoPending() {
        if (track_output == nil) {
            return false;
        }
        @autoreleasepool {
            CMSampleBufferRef sample = [track_output copyNextSampleBuffer];
            if (sample == nullptr) {
                if (should_loop_file && file_url != nil) {
                    reader = nil;
                    track_output = nil;
                    clearPendingFileFrame();
                    resetFileClock();
                    if (startFileReader()) {
                        sample = [track_output copyNextSampleBuffer];
                    }
                }
                if (sample == nullptr) {
                    return false;
                }
            }

            const CMTime pts = CMSampleBufferGetPresentationTimeStamp(sample);
            double pts_sec = 0.0;
            if (CMTIME_IS_NUMERIC(pts)) {
                pts_sec = CMTimeGetSeconds(pts);
                if (!std::isfinite(pts_sec) || pts_sec < 0.0) {
                    pts_sec = 0.0;
                }
            }

            CVPixelBufferRef pixel_buffer = CMSampleBufferGetImageBuffer(sample);
            VideoFrame frame;
            const bool is_copied = copyPixelBufferToRgba(pixel_buffer, frame);
            CFRelease(sample);
            if (!is_copied) {
                return false;
            }

            frame.timestamp_s = pts_sec;
            pending_file_frame = std::move(frame);
            pending_file_pts_sec = pts_sec;
            has_pending_file_frame = true;
            return true;
        }
    }
};

struct AvFoundationVideoCaptureBridge {
    static void onSample(void* owner_ptr, CMSampleBufferRef sample_buffer) {
        auto* owner = static_cast<AvFoundationVideoSource::Impl*>(owner_ptr);
        if (owner == nullptr || !owner->is_playing.load()) {
            return;
        }
        CVPixelBufferRef pixel_buffer = CMSampleBufferGetImageBuffer(sample_buffer);
        VideoFrame frame;
        if (copyPixelBufferToRgba(pixel_buffer, frame)) {
            frame.timestamp_s =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - owner->camera_start).count();
            owner->storeFrame(std::move(frame));
        }
    }
};

AvFoundationVideoSource::AvFoundationVideoSource()
    : impl_(std::make_unique<Impl>()) {}

AvFoundationVideoSource::~AvFoundationVideoSource() {
    close();
}

bool AvFoundationVideoSource::openFile(const std::string& file_path) {
    close();
    if (file_path.empty()) {
        VNE_LOG_WARN << "AvFoundationVideoSource::openFile: empty path";
        return false;
    }

    @autoreleasepool {
        NSString* ns_path = [NSString stringWithUTF8String:file_path.c_str()];
        if (ns_path == nil) {
            VNE_LOG_ERROR << "AvFoundationVideoSource::openFile: invalid path encoding";
            return false;
        }
        NSURL* url = [NSURL fileURLWithPath:ns_path];
        if (url == nil || ![[NSFileManager defaultManager] fileExistsAtPath:ns_path]) {
            VNE_LOG_WARN << "AvFoundationVideoSource::openFile: file not found '" << file_path << "'";
            return false;
        }

        impl_->file_url = url;
        if (!impl_->startFileReader()) {
            impl_->file_url = nil;
            return false;
        }
        impl_->mode = Impl::Mode::eFile;
        impl_->is_playing = true;
        impl_->clearPendingFileFrame();
        impl_->resetFileClock();
        impl_->clearFrame();
        VNE_LOG_DEBUG << "AvFoundationVideoSource: opened file '" << file_path << "'";
        return true;
    }
}

bool AvFoundationVideoSource::openCamera() {
    close();
    @autoreleasepool {
        NSArray<AVCaptureDevice*>* devices = videoCaptureDevices();
        if (devices.count == 0) {
            VNE_LOG_WARN << "AvFoundationVideoSource::openCamera: no video device available";
            return false;
        }
        for (AVCaptureDevice* device in devices) {
            if (openCaptureDevice(device)) {
                return true;
            }
        }
        return false;
    }
}

bool AvFoundationVideoSource::openCameraDevice(const std::string& camera_id) {
    close();
    @autoreleasepool {
        NSString* unique_id = camera_id.empty() ? nil : [NSString stringWithUTF8String:camera_id.c_str()];
        AVCaptureDevice* device = (unique_id != nil) ? [AVCaptureDevice deviceWithUniqueID:unique_id] : nil;
        if (device == nil || ![device hasMediaType:AVMediaTypeVideo]) {
            VNE_LOG_WARN << "AvFoundationVideoSource::openCameraDevice: no video device '" << camera_id << "'";
            return false;
        }
        return openCaptureDevice(device);
    }
}

std::vector<CameraInfo> AvFoundationVideoSource::listCameras() {
    std::vector<CameraInfo> cameras;
    @autoreleasepool {
        for (AVCaptureDevice* device in videoCaptureDevices()) {
            cameras.push_back({toStdString(device.uniqueID), toStdString(device.localizedName)});
        }
    }
    return cameras;
}

bool AvFoundationVideoSource::openCaptureDevice(AVCaptureDevice* device) {
    @autoreleasepool {
        NSError* error = nil;
        AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice:device error:&error];
        if (input == nil) {
            const char* msg = (error != nil) ? [[error localizedDescription] UTF8String] : "unknown";
            VNE_LOG_WARN << "AvFoundationVideoSource: camera input failed for '" << toStdString(device.localizedName)
                         << "': " << (msg != nullptr ? msg : "");
            return false;
        }

        AVCaptureSession* session = [[AVCaptureSession alloc] init];
        session.sessionPreset = AVCaptureSessionPreset640x480;
        if (![session canAddInput:input]) {
            VNE_LOG_ERROR << "AvFoundationVideoSource: cannot add input";
            return false;
        }
        [session addInput:input];

        AVCaptureVideoDataOutput* output = [[AVCaptureVideoDataOutput alloc] init];
        output.alwaysDiscardsLateVideoFrames = YES;
        output.videoSettings = @{
            (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
        };
        if (![session canAddOutput:output]) {
            VNE_LOG_ERROR << "AvFoundationVideoSource: cannot add output";
            return false;
        }
        [session addOutput:output];

        VneVideoCaptureDelegate* delegate = [[VneVideoCaptureDelegate alloc] init];
        delegate.owner = impl_.get();
        dispatch_queue_t queue = dispatch_queue_create("vne.io.video.avfoundation.capture", DISPATCH_QUEUE_SERIAL);
        [output setSampleBufferDelegate:delegate queue:queue];

        impl_->session = session;
        impl_->video_output = output;
        impl_->capture_delegate = delegate;
        impl_->capture_queue = queue;
        impl_->mode = Impl::Mode::eCamera;
        impl_->camera_start = std::chrono::steady_clock::now();
        impl_->is_playing = true;
        impl_->clearFrame();

        [session startRunning];
        VNE_LOG_DEBUG << "AvFoundationVideoSource: camera '" << toStdString(device.localizedName) << "' started";
        return true;
    }
}

void AvFoundationVideoSource::close() {
    if (impl_ == nullptr) {
        return;
    }

    @autoreleasepool {
        impl_->is_playing = false;

        if (impl_->session != nil) {
            [impl_->session stopRunning];
            if (impl_->video_output != nil) {
                [impl_->video_output setSampleBufferDelegate:nil queue:nullptr];
            }
            if (impl_->capture_queue != nullptr) {
                // Wait for any in-flight sample callback to finish before tearing down `Impl`.
                dispatch_sync(impl_->capture_queue,
                              ^{
                              });
            }
            impl_->session = nil;
            impl_->video_output = nil;
            impl_->capture_delegate = nil;
            impl_->capture_queue = nullptr;
        }

        impl_->reader = nil;
        impl_->track_output = nil;
        impl_->file_url = nil;
        impl_->clearPendingFileFrame();
        impl_->resetFileClock();
        impl_->mode = Impl::Mode::eNone;
        impl_->clearFrame();
    }
}

void AvFoundationVideoSource::play() {
    if (impl_ == nullptr || impl_->mode == Impl::Mode::eNone) {
        return;
    }
    impl_->is_playing = true;
    if (impl_->mode == Impl::Mode::eFile) {
        // Pause freezes wall time; re-anchor so the pending PTS stays aligned.
        impl_->reanchorFileClockToPending();
    }
    if (impl_->mode == Impl::Mode::eCamera && impl_->session != nil && !impl_->session.running) {
        [impl_->session startRunning];
    }
}

void AvFoundationVideoSource::pause() {
    if (impl_ == nullptr) {
        return;
    }
    impl_->is_playing = false;
    if (impl_->mode == Impl::Mode::eCamera && impl_->session != nil && impl_->session.running) {
        [impl_->session stopRunning];
    }
}

std::optional<VideoFrame> AvFoundationVideoSource::pollFrame() {
    if (impl_ == nullptr || !impl_->is_playing.load()) {
        return std::nullopt;
    }

    if (impl_->mode == Impl::Mode::eCamera) {
        return impl_->takeFrame();
    }

    if (impl_->mode != Impl::Mode::eFile || impl_->track_output == nil) {
        return std::nullopt;
    }

    if (!impl_->has_pending_file_frame && !impl_->decodeNextFileSampleIntoPending()) {
        return std::nullopt;
    }

    const auto now = std::chrono::steady_clock::now();
    if (!impl_->is_file_clock_active) {
        impl_->file_clock_origin = now;
        impl_->file_media_origin_sec = impl_->pending_file_pts_sec;
        impl_->is_file_clock_active = true;
    }

    const double media_t = impl_->pending_file_pts_sec - impl_->file_media_origin_sec;
    const double elapsed = std::chrono::duration<double>(now - impl_->file_clock_origin).count();
    if (elapsed < media_t) {
        return std::nullopt;
    }

    impl_->has_pending_file_frame = false;
    return std::move(impl_->pending_file_frame);
}

bool AvFoundationVideoSource::isOpen() const noexcept {
    return impl_ != nullptr && impl_->mode != Impl::Mode::eNone;
}

bool AvFoundationVideoSource::isPlaying() const noexcept {
    return impl_ != nullptr && impl_->is_playing.load();
}

}  // namespace

namespace vne::io::video {

std::unique_ptr<IVideoSource> createVideoSource() {
    return std::make_unique<AvFoundationVideoSource>();
}

const char* videoBackendName() noexcept {
    return "avfoundation";
}

}  // namespace vne::io::video

@implementation VneVideoCaptureDelegate
- (void)captureOutput:(AVCaptureOutput*)output
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
           fromConnection:(AVCaptureConnection*)connection {
    AvFoundationVideoCaptureBridge::onSample(self.owner, sampleBuffer);
}
@end

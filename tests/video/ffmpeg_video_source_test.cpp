/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file ffmpeg_video_source_test.cpp
 * @brief FFmpeg backend behaviour the other backends do not share: close() interrupts a decode thread blocked in I/O.
 *
 * A local TCP server streams a few raw YUV4MPEG2 frames and then goes silent without closing the connection, the
 * way a stalled camera or network stream does. Without FFmpeg's interrupt callback the decode thread would wait in
 * av_read_frame forever and close() would never return. Built for the FFmpeg backend on POSIX systems (it uses BSD
 * sockets directly); CMake leaves it out elsewhere.
 */

#include "vertexnova/io/video/video_source.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

namespace {

using vne::io::video::createVideoSource;

constexpr int kFrameSide = 16;
constexpr int kFrameCount = 300;  // 0.3 s at 1000 fps: more than stream analysis needs, played out quickly
constexpr double kLastFrameTimestamp = (kFrameCount - 1) / 1000.0;  // frame i is presented at i ms

/** YUV4MPEG2 header and frames: 4:2:0, so 1.5 bytes per pixel, each frame preceded by "FRAME\n". */
[[nodiscard]] std::string y4mStream(const int frame_count) {
    std::string bytes =
        "YUV4MPEG2 W" + std::to_string(kFrameSide) + " H" + std::to_string(kFrameSide) + " F1000:1 Ip A1:1 C420jpeg\n";
    const std::size_t frame_bytes = static_cast<std::size_t>(kFrameSide) * kFrameSide * 3U / 2U;
    for (int i = 0; i < frame_count; ++i) {
        bytes += "FRAME\n";
        bytes.append(frame_bytes, static_cast<char>(16 + (i % 200)));
    }
    return bytes;
}

/** What the server does with the connection once the payload is sent. */
enum class AfterSend {
    eStayConnectedAndSilent,  //!< like a stalled camera or network stream: the client's next read blocks
    eHangUp,                  //!< the client reads end of stream
};

/** Accepts one connection on 127.0.0.1 and sends @p payload, then stays connected or hangs up. */
class StallingServer {
   public:
    StallingServer(std::string payload, const AfterSend after_send)
        : payload_(std::move(payload))
        , after_send_(after_send) {
        listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;  // any free port
        socklen_t len = sizeof(addr);
        if (listen_fd_ < 0 || ::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0
            || ::listen(listen_fd_, 1) != 0
            || ::getsockname(listen_fd_, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
            return;
        }
        port_ = ntohs(addr.sin_port);
        thread_ = std::thread([this]() { serve(); });
    }

    ~StallingServer() {
        stop();
        if (thread_.joinable()) {
            thread_.join();
        }
        if (listen_fd_ >= 0) {
            ::close(listen_fd_);
        }
    }

    StallingServer(const StallingServer&) = delete;
    StallingServer& operator=(const StallingServer&) = delete;

    [[nodiscard]] int port() const noexcept { return port_; }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            should_stop_ = true;
        }
        cv_.notify_all();
        if (port_ > 0 && !is_accepted_.load()) {
            // Unblock accept() if the client never came.
            const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            addr.sin_port = htons(static_cast<std::uint16_t>(port_));
            (void)::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
            ::close(fd);
        }
    }

   private:
    void serve() {
        const int client = ::accept(listen_fd_, nullptr, nullptr);
        is_accepted_.store(true);
        if (client < 0) {
            return;
        }
        std::size_t offset = 0;
        while (offset < payload_.size()) {
            const ssize_t sent = ::send(client, payload_.data() + offset, payload_.size() - offset, MSG_NOSIGNAL);
            if (sent <= 0) {
                break;
            }
            offset += static_cast<std::size_t>(sent);
        }
        if (after_send_ == AfterSend::eStayConnectedAndSilent) {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return should_stop_; });
        }
        ::close(client);
    }

    std::string payload_;
    AfterSend after_send_;
    int listen_fd_ = -1;
    int port_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool should_stop_ = false;
    std::atomic<bool> is_accepted_{false};
};

}  // namespace

TEST(FfmpegVideoSourceTest, CloseInterruptsADecodeThreadBlockedOnAStalledStream) {
    StallingServer server(y4mStream(kFrameCount), AfterSend::eStayConnectedAndSilent);
    ASSERT_GT(server.port(), 0) << "could not listen on 127.0.0.1";

    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile("tcp://127.0.0.1:" + std::to_string(server.port())));

    // Wait for the last frame that was sent (by its timestamp). Having handed it over, the decode thread's next step
    // is av_read_frame on the silent socket, where it blocks: that is the state close() has to get it out of.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool has_last_frame = false;
    while (!has_last_frame && std::chrono::steady_clock::now() < deadline) {
        if (const auto frame = source->pollFrame()) {
            has_last_frame = frame->timestamp_s >= kLastFrameTimestamp - 1e-6;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    ASSERT_TRUE(has_last_frame) << "the stream's last frame never arrived";

    // close() runs on a helper thread so that a regression fails the test instead of hanging it: if close() is
    // still waiting after the bound, the server hangs up, which unblocks the read, and the thread can be joined.
    std::promise<void> closed;
    std::future<void> is_closed = closed.get_future();
    std::thread closer([&source, &closed]() {
        source->close();
        closed.set_value();
    });
    const bool closed_in_time = is_closed.wait_for(std::chrono::seconds(1)) == std::future_status::ready;
    server.stop();
    closer.join();
    EXPECT_TRUE(closed_in_time) << "close() waited on blocked I/O instead of interrupting it";
    EXPECT_FALSE(source->isOpen());
}

TEST(FfmpegVideoSourceTest, ANetworkStreamThatEndsBeforeItStartsFailsToOpen) {
    // The server accepts and hangs up without sending a byte: the open fails instead of waiting for data.
    StallingServer server("", AfterSend::eHangUp);
    ASSERT_GT(server.port(), 0);
    const auto source = createVideoSource();
    EXPECT_FALSE(source->openFile("tcp://127.0.0.1:" + std::to_string(server.port())));
    EXPECT_FALSE(source->isOpen());
}

/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file video_decode_test.cpp
 * @brief Decodes the 64x64, 10 fps test clip with the real backend. tests/CMakeLists.txt compiles this file only
 *        when the FFmpeg or AVFoundation backend is built.
 *
 * Timing assertions are derived from measured elapsed time, so a slow or busy machine cannot make them flaky
 * in the direction of "too many frames".
 */

#include "test_support.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/video/video_source.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::video;
using vne::io::image::ImageLoadOptions;
using vne::io::image::loadImage;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

namespace {

const std::string kClip = getTestdataPath("videos/tiny_64x64_1s.mp4");

/** Polls until @p count frames arrived or @p timeout passed. */
std::vector<VideoFrame> collect(IVideoSource& source, std::size_t count, std::chrono::milliseconds timeout) {
    std::vector<VideoFrame> frames;
    const auto deadline = Clock::now() + timeout;
    while (frames.size() < count && Clock::now() < deadline) {
        if (auto f = source.pollFrame()) {
            frames.push_back(std::move(*f));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return frames;
}

}  // namespace

TEST(VideoDecodeTest, DecodesFramesOfTheRightSizeAndFormat) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip)) << "backend " << videoBackendName();
    EXPECT_TRUE(source->isOpen());
    EXPECT_TRUE(source->isPlaying());

    const auto frames = collect(*source, 4, std::chrono::seconds(5));
    ASSERT_GE(frames.size(), 4U) << "backend " << videoBackendName();
    for (const VideoFrame& f : frames) {
        EXPECT_EQ(f.width, 64U);
        EXPECT_EQ(f.height, 64U);
        EXPECT_TRUE(f.isValid());
        // Opaque alpha everywhere, and the test pattern has many colours.
        std::set<std::uint32_t> colours;
        for (std::size_t i = 0; i < f.rgba.size(); i += 4) {
            ASSERT_EQ(f.rgba[i + 3], 255) << "pixel " << i / 4;
            colours.insert((static_cast<std::uint32_t>(f.rgba[i]) << 16U)
                           | (static_cast<std::uint32_t>(f.rgba[i + 1]) << 8U) | f.rgba[i + 2]);
        }
        EXPECT_GT(colours.size(), 4U) << "frame looks flat; pixels were probably not converted";
    }
    // Timestamps never run backwards inside the first pass of a 1-second clip.
    for (std::size_t i = 1; i < frames.size(); ++i) {
        EXPECT_GE(frames[i].timestamp_s, frames[i - 1].timestamp_s);
    }
    EXPECT_LT(frames.back().timestamp_s, 1.0);
}

TEST(VideoDecodeTest, FirstFrameMatchesAnIndependentDecode) {
    // The reference PNG was decoded by the FFmpeg command line. Backends use different YUV->RGB matrices, so a small
    // average difference is expected; a swapped red/blue channel or a vertically flipped frame differs by far more.
    vne::io::image::Image reference;
    ASSERT_TRUE(
        loadInto(loadImage(getTestdataPath("videos/tiny_64x64_1s_frame0.png"), ImageLoadOptions{false, 4}), reference));
    ASSERT_EQ(reference.getWidth(), 64);
    ASSERT_EQ(reference.getHeight(), 64);

    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    const auto frames = collect(*source, 1, std::chrono::seconds(5));
    ASSERT_EQ(frames.size(), 1U);
    const VideoFrame& f = frames.front();
    ASSERT_EQ(f.rgba.size(), 64U * 64U * 4U);

    auto meanDiff = [&](bool flip_vertically, bool swap_red_blue) {
        double total = 0.0;
        for (std::size_t y = 0; y < 64; ++y) {
            const std::size_t ry = flip_vertically ? 63 - y : y;
            for (std::size_t x = 0; x < 64; ++x) {
                const std::uint8_t* got = &f.rgba[(y * 64 + x) * 4];
                const std::uint8_t* want = reference.getData() + (ry * 64 + x) * 4;
                const std::uint8_t g0 = swap_red_blue ? got[2] : got[0];
                const std::uint8_t g2 = swap_red_blue ? got[0] : got[2];
                total += std::abs(static_cast<int>(g0) - static_cast<int>(want[0]))
                         + std::abs(static_cast<int>(got[1]) - static_cast<int>(want[1]))
                         + std::abs(static_cast<int>(g2) - static_cast<int>(want[2]));
            }
        }
        return total / (64.0 * 64.0 * 3.0);
    };
    // Measured on both backends: FFmpeg reproduces the reference exactly (0), AVFoundation differs by about 11 because
    // it converts YUV to RGB with a different matrix, while a vertical flip gives about 50 and a red/blue swap
    // about 85. 20 sits between the two groups with more than a factor of 2 on each side.
    EXPECT_LT(meanDiff(false, false), 20.0) << "mean per-channel difference from the reference decode";
    EXPECT_GT(meanDiff(true, false), 40.0) << "a vertical flip must be clearly detectable";
    EXPECT_GT(meanDiff(false, true), 40.0) << "a red/blue swap must be clearly detectable";
}

TEST(VideoDecodeTest, FramesDifferOverTime) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    const auto frames = collect(*source, 3, std::chrono::seconds(5));
    ASSERT_GE(frames.size(), 3U);
    EXPECT_NE(frames.front().rgba, frames.back().rgba) << "the clip's counter should change the pixels";
}

TEST(VideoDecodeTest, PlaysInRealTimeNotAsFastAsPossible) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    const auto start = Clock::now();
    std::size_t count = 0;
    while (Clock::now() - start < std::chrono::milliseconds(350)) {
        count += source->pollFrame().has_value() ? 1U : 0U;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
    // A 10 fps clip yields about elapsed * 10 + 1 frames; decoding without pacing would deliver all 10 at once.
    EXPECT_LE(static_cast<double>(count), elapsed * 10.0 + 3.0) << "got " << count << " frames in " << elapsed << " s";
    EXPECT_GE(count, 1U);
}

TEST(VideoDecodeTest, LoopsAtTheEnd) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    // The clip is 1 s long: more than 12 frames only arrive if playback wrapped around.
    const auto frames = collect(*source, 13, std::chrono::seconds(5));
    ASSERT_GE(frames.size(), 13U) << "playback did not continue past the end of the clip";
    bool wrapped = false;
    for (std::size_t i = 1; i < frames.size(); ++i) {
        wrapped = wrapped || frames[i].timestamp_s < frames[i - 1].timestamp_s;
    }
    EXPECT_TRUE(wrapped) << "timestamps never restarted";
}

TEST(VideoDecodeTest, PauseStopsFramesAndPlayResumes) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    ASSERT_GE(collect(*source, 2, std::chrono::seconds(5)).size(), 2U);

    source->pause();
    EXPECT_FALSE(source->isPlaying());
    EXPECT_TRUE(source->isOpen());
    std::this_thread::sleep_for(std::chrono::milliseconds(150));  // let a decode in flight finish
    (void)source->pollFrame();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    EXPECT_FALSE(source->pollFrame().has_value()) << "no frames while paused";

    source->play();
    EXPECT_TRUE(source->isPlaying());
    EXPECT_GE(collect(*source, 2, std::chrono::seconds(5)).size(), 2U) << "frames resumed after play()";
}

TEST(VideoDecodeTest, CloseThenReopenWorks) {
    const auto source = createVideoSource();
    for (int round = 0; round < 3; ++round) {
        ASSERT_TRUE(source->openFile(kClip)) << "round " << round;
        EXPECT_GE(collect(*source, 1, std::chrono::seconds(5)).size(), 1U) << "round " << round;
        source->close();
        EXPECT_FALSE(source->isOpen());
        EXPECT_FALSE(source->isPlaying());
        EXPECT_FALSE(source->pollFrame().has_value());
    }
    source->close();  // again: harmless
}

TEST(VideoDecodeTest, CloseWhilePlayingOrPausedReturnsPromptly) {
    for (const bool is_paused : {false, true}) {
        const auto source = createVideoSource();
        ASSERT_TRUE(source->openFile(kClip));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let decoding get under way
        if (is_paused) {
            source->pause();
        }
        const auto start = std::chrono::steady_clock::now();
        source->close();
        EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(500))
            << (is_paused ? "paused" : "playing");
        EXPECT_FALSE(source->isOpen());
        EXPECT_FALSE(source->isPlaying());
    }
}

TEST(VideoDecodeTest, OpeningAnotherFileReplacesTheFirst) {
    const auto source = createVideoSource();
    ASSERT_TRUE(source->openFile(kClip));
    ASSERT_TRUE(source->openFile(kClip));  // implicit close of the first
    EXPECT_GE(collect(*source, 2, std::chrono::seconds(5)).size(), 2U);
}

TEST(VideoDecodeTest, FailedOpenLeavesNothingOpen) {
    const auto source = createVideoSource();
    EXPECT_FALSE(source->openFile(getTestdataPath("videos/does_not_exist.mp4")));
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->openFile(""));
    EXPECT_FALSE(source->isOpen());

    const fs::path junk = fs::temp_directory_path() / "vneio_not_a_video.mp4";
    { std::ofstream(junk, std::ios::binary) << "this is definitely not a video file, just text"; }
    EXPECT_FALSE(source->openFile(junk.string()));
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->pollFrame().has_value());
    fs::remove(junk);

    // A failed open after a successful one must close the first (no stale frames from the old file).
    ASSERT_TRUE(source->openFile(kClip));
    EXPECT_FALSE(source->openFile(getTestdataPath("videos/does_not_exist.mp4")));
    EXPECT_FALSE(source->isOpen());
}

TEST(VideoDecodeTest, DestroyingAPlayingSourceStopsCleanly) {
    for (int i = 0; i < 5; ++i) {
        const auto source = createVideoSource();
        ASSERT_TRUE(source->openFile(kClip));
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }  // the destructor must join any decode thread without hanging or crashing
    SUCCEED();
}

TEST(VideoDecodeTest, ControlCallsBeforeOpenAreHarmless) {
    const auto source = createVideoSource();
    source->play();
    source->pause();
    source->close();
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->pollFrame().has_value());
}

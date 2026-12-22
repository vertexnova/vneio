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
 * @file video_source_test.cpp
 * @brief Video API that needs no media or camera: VideoFrame validity, the null source, the factory, and the
 *        camera API's listing and failure paths (CI machines have no camera, so capture itself is a manual check:
 *        examples/10_VideoFrames --camera).
 */

#include "vertexnova/io/video/video_source.h"

#include <chrono>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::video;

TEST(VideoSourceTest, FrameValidityRequiresExactSizeAndSaneDimensions) {
    VideoFrame f;
    EXPECT_FALSE(f.isValid());  // empty
    f.width = 4;
    f.height = 2;
    f.rgba.assign(4U * 2U * 4U, 7);
    EXPECT_TRUE(f.isValid());
    f.rgba.pop_back();
    EXPECT_FALSE(f.isValid());  // buffer one byte short
    f.rgba.assign(4U * 2U * 4U + 1U, 7);
    EXPECT_FALSE(f.isValid());  // one byte too long
    f.width = 0;
    f.rgba.clear();
    EXPECT_FALSE(f.isValid());
}

TEST(VideoSourceTest, FrameOversizedDimensionsAreInvalidWithoutAllocating) {
    VideoFrame f;
    f.width = kMaxVideoFrameSide + 1U;
    f.height = 1;
    EXPECT_FALSE(f.isValid());
    f.width = 0xFFFFFFFFU;  // width * height * 4 would overflow 32 bits
    f.height = 0xFFFFFFFFU;
    EXPECT_FALSE(f.isValid());
}

TEST(VideoSourceTest, NullSourceEveryOpenFailsAndNothingIsPlaying) {
    const auto source = createNullVideoSource();
    ASSERT_NE(source, nullptr);
    EXPECT_FALSE(source->openFile("anything.mp4"));
    EXPECT_FALSE(source->openFile(""));
    EXPECT_FALSE(source->openCamera());
    EXPECT_FALSE(source->openCameraDevice("0"));
    EXPECT_FALSE(source->openCameraDevice(""));
    EXPECT_TRUE(source->listCameras().empty());
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
    source->play();
    source->pause();
    source->close();
    source->close();  // closing twice is fine
    EXPECT_FALSE(source->pollFrame().has_value());
}

TEST(VideoSourceTest, FactoryCreatesASourceAndNamesItsBackend) {
    const std::string name = videoBackendName();
    EXPECT_TRUE(name == "ffmpeg" || name == "avfoundation" || name == "web" || name == "null") << name;
    const auto source = createVideoSource();
    ASSERT_NE(source, nullptr);
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
    EXPECT_FALSE(source->pollFrame().has_value());  // nothing open: no frame, no crash
}

TEST(VideoSourceTest, FactoryEachCallReturnsAnIndependentSource) {
    const auto a = createVideoSource();
    const auto b = createVideoSource();
    EXPECT_NE(a.get(), b.get());
}

TEST(VideoSourceTest, ListedCamerasHaveUniqueNonEmptyIdsAndNames) {
    const auto source = createVideoSource();
    // Checked per listing: a camera may be plugged in or out between two calls, so their sizes may differ.
    const auto expect_well_formed = [](const std::vector<CameraInfo>& cameras, const char* which) {
        std::set<std::string> ids;
        for (const CameraInfo& camera : cameras) {
            EXPECT_FALSE(camera.id.empty()) << which;
            EXPECT_FALSE(camera.name.empty()) << which << ": " << camera.id;
            EXPECT_TRUE(ids.insert(camera.id).second) << which << ": duplicate camera id " << camera.id;
        }
    };
    expect_well_formed(source->listCameras(), "first listing");  // may be empty: no camera, or not enumerable
    EXPECT_FALSE(source->isOpen()) << "listing opens nothing";
    expect_well_formed(source->listCameras(), "second listing");
    EXPECT_FALSE(source->isOpen());
}

TEST(VideoSourceTest, AnUnknownCameraFailsQuicklyAndLeavesTheSourceClosed) {
    const auto source = createVideoSource();
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(source->openCameraDevice("no-such-camera-vneio-test"));
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5));
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
    EXPECT_FALSE(source->pollFrame().has_value());
    source->close();  // closing after a failed open is fine
}

TEST(VideoSourceTest, AnEmptyCameraIdIsRejectedOutsideTheBrowser) {
    const auto source = createVideoSource();
    if (std::string(videoBackendName()) == "web") {
        GTEST_SKIP() << "the web backend takes an empty id as the browser's default camera";
    }
    EXPECT_FALSE(source->openCameraDevice(""));
    EXPECT_FALSE(source->isOpen());
}

TEST(VideoSourceTest, AFailedCameraOpenClosesWhatWasOpenBefore) {
    // Every open*() closes the previous input first, also when the new one then fails.
    const auto source = createVideoSource();
    (void)source->openFile(std::string(VNEIO_TESTDATA_DIR) + "/videos/tiny_64x64_1s.mp4");
    EXPECT_FALSE(source->openCameraDevice("no-such-camera-vneio-test"));
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
}

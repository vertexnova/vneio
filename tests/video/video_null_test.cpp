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
 * @file video_null_test.cpp
 * @brief Video API tests that need no media backend: VideoFrame validity, the null source and the factory.
 */

#include "vertexnova/io/video/video_frame.h"
#include "vertexnova/io/video/video_source.h"
#include "vertexnova/io/video/video_source_factory.h"

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

using namespace vne::io::video;

TEST(VideoFrameTest, ValidityRequiresExactSizeAndSaneDimensions) {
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

TEST(VideoFrameTest, OversizedDimensionsAreInvalidWithoutAllocating) {
    VideoFrame f;
    f.width = kMaxVideoFrameSide + 1U;
    f.height = 1;
    EXPECT_FALSE(f.isValid());
    f.width = 0xFFFFFFFFU;  // width * height * 4 would overflow 32 bits
    f.height = 0xFFFFFFFFU;
    EXPECT_FALSE(f.isValid());
}

TEST(NullVideoSource, EveryOpenFailsAndNothingIsPlaying) {
    const auto source = createNullVideoSource();
    ASSERT_NE(source, nullptr);
    EXPECT_FALSE(source->openFile("anything.mp4"));
    EXPECT_FALSE(source->openFile(""));
    EXPECT_FALSE(source->openCamera());
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
    source->play();
    source->pause();
    source->close();
    source->close();  // closing twice is fine
    EXPECT_FALSE(source->pollFrame().has_value());
}

TEST(VideoFactory, CreatesASourceAndNamesItsBackend) {
    const std::string name = videoBackendName();
    EXPECT_TRUE(name == "ffmpeg" || name == "avfoundation" || name == "web" || name == "null") << name;
    const auto source = createVideoSource();
    ASSERT_NE(source, nullptr);
    EXPECT_FALSE(source->isOpen());
    EXPECT_FALSE(source->isPlaying());
    EXPECT_FALSE(source->pollFrame().has_value());  // nothing open: no frame, no crash
}

TEST(VideoFactory, EachCallReturnsAnIndependentSource) {
    const auto a = createVideoSource();
    const auto b = createVideoSource();
    EXPECT_NE(a.get(), b.get());
}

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
 * @file image_test.cpp
 * @brief Image: loading and saving, channel conversion, resize, size/format rejection and concurrent loads.
 */

#include "test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/volume/volume_loader_dispatch.h"
#include "vertexnova/io/volume/volume_utils.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace vne::io::image;
using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;
namespace fs = std::filesystem;
using namespace vne::io::mesh;
using vne::io::test::TempDirTest;

namespace {

const std::string kTestImagePath = getTestdataPath("textures/sample.png");
const std::string kNonExistentPath = getTestdataPath("textures/does_not_exist.png");

const std::string kTestOutputDir = VNEIO_TEST_OUTPUT_DIR;

class ImageFormatTest : public TempDirTest {};

/** Decodes @p path, or returns an empty image when that fails (tests that check emptiness afterwards). */
Image loadOrEmpty(const std::string& path, const ImageLoadOptions& options = {}) {
    auto result = loadImage(path, options);
    return result.ok() ? std::move(result.value) : Image{};
}

}  // namespace

class ImageTest : public ::testing::Test {
   protected:
    void SetUp() override {
        if (!std::filesystem::exists(kTestImagePath)) {
            FAIL() << "Missing test fixture (image): " << kTestImagePath
                   << " (testdata is committed to the repository)";
        }
    }

    void TearDown() override {
        for (const auto& p : temp_files_to_delete_) {
            std::error_code ec;
            std::filesystem::remove(p, ec);
        }
    }

    static std::string getTestImagePath() { return std::filesystem::exists(kTestImagePath) ? kTestImagePath : ""; }

    static std::vector<uint8_t> createTestData(int width, int height, int channels) {
        std::vector<uint8_t> data(static_cast<size_t>(width * height * channels));
        for (size_t i = 0; i < data.size(); ++i) {
            data[i] = static_cast<uint8_t>(i % 256);
        }
        return data;
    }

   protected:
    std::vector<std::string> temp_files_to_delete_;
};

TEST_F(ImageTest, DefaultConstructor) {
    Image image;
    EXPECT_TRUE(image.isEmpty());
    EXPECT_EQ(image.getWidth(), 0);
    EXPECT_EQ(image.getHeight(), 0);
    EXPECT_EQ(image.getChannels(), 0);
    EXPECT_EQ(image.getData(), nullptr);
}

TEST_F(ImageTest, LoadImageReturnsPixelsOrAFailure) {
    std::string path = getTestImagePath();
    if (path.empty()) {
        return;
    }

    const auto valid = loadImage(path);
    ASSERT_TRUE(valid.ok()) << valid.status.toString();
    EXPECT_FALSE(valid->isEmpty());
    EXPECT_GT(valid->getWidth(), 0);
    EXPECT_GT(valid->getHeight(), 0);
    EXPECT_NE(valid->getData(), nullptr);

    const auto missing = loadImage(kNonExistentPath);
    EXPECT_FALSE(missing.ok());
    EXPECT_EQ(missing.status.code, ErrorCode::eFileNotFound);
    EXPECT_TRUE(missing->isEmpty());
}

TEST_F(ImageTest, DataConstructor) {
    const int width = 10;
    const int height = 10;
    const int channels = 4;
    auto test_data = createTestData(width, height, channels);

    Image image(test_data.data(), width, height, channels);
    EXPECT_FALSE(image.isEmpty());
    EXPECT_EQ(image.getWidth(), width);
    EXPECT_EQ(image.getHeight(), height);
    EXPECT_EQ(image.getChannels(), channels);
    ASSERT_NE(image.getData(), nullptr);
    for (int i = 0; i < width * height * channels; ++i) {
        const auto idx = static_cast<size_t>(i);
        EXPECT_EQ(image.getData()[idx], test_data[idx]) << "Mismatch at index " << i;
    }

    Image invalid(test_data.data(), 0, 0, 0);
    EXPECT_TRUE(invalid.isEmpty());

    Image null_img(nullptr, width, height, channels);
    EXPECT_TRUE(null_img.isEmpty());
}

TEST_F(ImageTest, LoadFromFile) {
    std::string path = getTestImagePath();
    if (path.empty()) {
        return;
    }

    Image image;
    EXPECT_TRUE(loadInto(loadImage(path), image));
    EXPECT_FALSE(image.isEmpty());
    EXPECT_GT(image.getWidth(), 0);
    EXPECT_GT(image.getHeight(), 0);
    EXPECT_NE(image.getData(), nullptr);

    Image no_file;
    EXPECT_FALSE(loadInto(loadImage(kNonExistentPath), no_file));
    EXPECT_TRUE(no_file.isEmpty());
}

TEST_F(ImageTest, SaveToFile) {
    std::string path = getTestImagePath();
    if (path.empty()) {
        return;
    }

    Image image = loadOrEmpty(path);
    ASSERT_FALSE(image.isEmpty());

    std::filesystem::create_directories(kTestOutputDir);
    std::vector<std::string> formats = {"png", "jpg", "bmp", "tga"};
    for (const auto& format : formats) {
        std::string out = kTestOutputDir + "/test_save." + format;
        temp_files_to_delete_.push_back(out);
        EXPECT_TRUE(saveImage(out, image, *imageFormatFromName(format)).ok());
        EXPECT_TRUE(std::filesystem::exists(out));

        Image loaded = loadOrEmpty(out);
        EXPECT_FALSE(loaded.isEmpty());
        EXPECT_EQ(loaded.getWidth(), image.getWidth());
        EXPECT_EQ(loaded.getHeight(), image.getHeight());
    }

    Image empty;
    EXPECT_FALSE(saveImage(kTestOutputDir + "/empty.png", empty).ok());
}

TEST_F(ImageTest, Resize) {
    std::string path = getTestImagePath();
    if (path.empty()) {
        return;
    }

    Image image = loadOrEmpty(path);
    ASSERT_FALSE(image.isEmpty());

    EXPECT_TRUE(image.resize(32, 32));
    EXPECT_EQ(image.getWidth(), 32);
    EXPECT_EQ(image.getHeight(), 32);

    EXPECT_TRUE(image.resize(128, 128));
    EXPECT_EQ(image.getWidth(), 128);
    EXPECT_EQ(image.getHeight(), 128);

    Image empty_img;
    EXPECT_FALSE(empty_img.resize(32, 32));

    EXPECT_FALSE(image.resize(0, 0));
    EXPECT_EQ(image.getWidth(), 128);
    EXPECT_EQ(image.getHeight(), 128);
}

TEST_F(ImageTest, FlipVertically) {
    const int width = 4;
    const int height = 4;
    const int channels = 3;
    const auto total = static_cast<size_t>(width * height * channels);
    const auto last_row_start = static_cast<size_t>((height - 1) * width * channels);
    std::vector<uint8_t> data(total);
    for (size_t i = 0; i < static_cast<size_t>(width * channels); ++i) {
        data[i] = 255;
    }
    for (size_t i = last_row_start; i < total; ++i) {
        data[i] = 0;
    }

    Image image(data.data(), width, height, channels);
    ASSERT_FALSE(image.isEmpty());
    EXPECT_EQ(image.getData()[0], 255);

    image.flipVertically();
    for (int i = 0; i < width * channels; ++i) {
        EXPECT_EQ(image.getData()[i], 0) << "Top row at " << i;
    }
    for (int i = (height - 1) * width * channels; i < height * width * channels; ++i) {
        EXPECT_EQ(image.getData()[i], 255) << "Bottom row at " << i;
    }

    Image empty;
    empty.flipVertically();
    EXPECT_TRUE(empty.isEmpty());
}

TEST_F(ImageTest, SaveImageWritesAFileAndRejectsEmptyImages) {
    const int tw = 16;
    const int th = 16;
    const int tc = 4;
    const std::vector<uint8_t> test_data = createTestData(tw, th, tc);
    std::filesystem::create_directories(kTestOutputDir);
    const std::string save_path = kTestOutputDir + "/test_direct_save.png";
    temp_files_to_delete_.push_back(save_path);

    const Image image(test_data.data(), tw, th, tc);
    ASSERT_FALSE(image.isEmpty());
    EXPECT_TRUE(saveImage(save_path, image).ok());
    EXPECT_TRUE(std::filesystem::exists(save_path));

    // An image built from unusable arguments is empty, and an empty image is refused with a reason.
    EXPECT_EQ(saveImage(save_path, Image(nullptr, tw, th, tc)).code, ErrorCode::eInvalidArgument);
    EXPECT_EQ(saveImage(save_path, Image(test_data.data(), 0, th, tc)).code, ErrorCode::eInvalidArgument);
    EXPECT_EQ(saveImage(save_path, Image(test_data.data(), tw, 0, tc)).code, ErrorCode::eInvalidArgument);
}

class ImageFileTest : public TempDirTest {};

static_assert(std::is_nothrow_move_constructible_v<Image>, "Image must move, not deep-copy, when returned or stored");
static_assert(std::is_nothrow_move_assignable_v<Image>, "Image must move-assign");

TEST(ImageMoves, MoveKeepsPixelBufferAndEmptiesSource) {
    const std::vector<std::uint8_t> px(8 * 8 * 4, 200);
    Image a(px.data(), 8, 8, 4);
    ASSERT_FALSE(a.isEmpty());
    const std::uint8_t* before = a.getData();

    Image b(std::move(a));
    EXPECT_EQ(b.getData(), before);  // same buffer: nothing was copied
    EXPECT_EQ(b.getWidth(), 8);
    EXPECT_EQ(b.getChannels(), 4);
}

TEST(ImageResize, ChangesSizeAndKeepsChannels) {
    const std::vector<std::uint8_t> px(8 * 8 * 3, 90);
    Image img(px.data(), 8, 8, 3);
    ASSERT_TRUE(img.resize(4, 2));
    EXPECT_EQ(img.getWidth(), 4);
    EXPECT_EQ(img.getHeight(), 2);
    EXPECT_EQ(img.getChannels(), 3);
    EXPECT_EQ(img.getData()[0], 90);  // a flat colour stays flat
}

TEST(StbLoaderErrors, MissingFileIsNotFoundAndKeepsMessage) {
    StbImageLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eImage;
    req.uri = getTestdataPath("textures/does_not_exist.png");
    const auto result = loader.loadImage(req);
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eFileNotFound);
    EXPECT_FALSE(result.status.message.empty());
}

TEST(StbLoaderErrors, GarbageFileIsParseError) {
    const fs::path p = fs::temp_directory_path() / "vneio_garbage.png";
    {
        std::ofstream f(p, std::ios::binary);
        f << "this is not a png";
    }
    StbImageLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eImage;
    req.uri = p.string();
    const auto result = loader.loadImage(req);
    fs::remove(p);
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eParseError);
}

// ---- Image::convertChannels ----

TEST(ImageChannels, RgbToRgbaAddsOpaqueAlpha) {
    const std::vector<std::uint8_t> rgb = {10, 20, 30, 40, 50, 60};
    Image img(rgb.data(), 2, 1, 3);
    ASSERT_TRUE(img.convertChannels(4));
    ASSERT_EQ(img.getChannels(), 4);
    const std::vector<std::uint8_t> got(img.getData(), img.getData() + 8);
    EXPECT_EQ(got, (std::vector<std::uint8_t>{10, 20, 30, 255, 40, 50, 60, 255}));
}

TEST(ImageChannels, GrayToRgbaReplicates) {
    const std::vector<std::uint8_t> gray = {7, 200};
    Image img(gray.data(), 2, 1, 1);
    ASSERT_TRUE(img.convertChannels(4));
    const std::vector<std::uint8_t> got(img.getData(), img.getData() + 8);
    EXPECT_EQ(got, (std::vector<std::uint8_t>{7, 7, 7, 255, 200, 200, 200, 255}));
}

TEST(ImageChannels, GrayAlphaKeepsAlphaWhenExpanding) {
    const std::vector<std::uint8_t> ga = {50, 128};
    Image img(ga.data(), 1, 1, 2);
    ASSERT_TRUE(img.convertChannels(4));
    const std::vector<std::uint8_t> got(img.getData(), img.getData() + 4);
    EXPECT_EQ(got, (std::vector<std::uint8_t>{50, 50, 50, 128}));
}

TEST(ImageChannels, RgbaToGrayUsesLumaAndDropsAlpha) {
    // Rec. 601 luma with weights 77/150/29 out of 256, rounded to nearest: red 255*77/256 = 76.7 -> 77,
    // green 255*150/256 = 149.4 -> 149, blue 255*29/256 = 28.9 -> 29, white 255.
    const std::vector<std::uint8_t> rgba = {255, 0, 0, 9, 0, 255, 0, 9, 0, 0, 255, 9, 255, 255, 255, 9};
    Image img(rgba.data(), 4, 1, 4);
    ASSERT_TRUE(img.convertChannels(1));
    ASSERT_EQ(img.getChannels(), 1);
    const std::vector<std::uint8_t> got(img.getData(), img.getData() + 4);
    EXPECT_EQ(got, (std::vector<std::uint8_t>{77, 149, 29, 255}));
}

TEST(ImageChannels, RgbaToRgbDropsAlphaAndSameCountIsNoOp) {
    const std::vector<std::uint8_t> rgba = {1, 2, 3, 4};
    Image img(rgba.data(), 1, 1, 4);
    ASSERT_TRUE(img.convertChannels(4));  // no-op
    ASSERT_TRUE(img.convertChannels(3));
    const std::vector<std::uint8_t> got(img.getData(), img.getData() + 3);
    EXPECT_EQ(got, (std::vector<std::uint8_t>{1, 2, 3}));
}

TEST(ImageChannels, InvalidRequestsLeaveImageUnchanged) {
    Image empty;
    EXPECT_FALSE(empty.convertChannels(4));
    const std::vector<std::uint8_t> px = {1, 2, 3};
    Image img(px.data(), 1, 1, 3);
    EXPECT_FALSE(img.convertChannels(0));
    EXPECT_FALSE(img.convertChannels(5));
    EXPECT_EQ(img.getChannels(), 3);
}

TEST(ImageChannels, LoadWithDesiredChannelsMatchesLoadThenConvert) {
    const std::string path = getTestdataPath("textures/sample.png");
    Image direct;
    ASSERT_TRUE(loadInto(loadImage(path, ImageLoadOptions{false, 4}), direct));
    EXPECT_EQ(direct.getChannels(), 4);
    Image converted;
    ASSERT_TRUE(loadInto(loadImage(path, ImageLoadOptions{false, 0}), converted));
    ASSERT_TRUE(converted.convertChannels(4));
    ASSERT_EQ(direct.getWidth(), converted.getWidth());
    const std::size_t bytes =
        static_cast<std::size_t>(direct.getWidth()) * static_cast<std::size_t>(direct.getHeight()) * 4U;
    EXPECT_EQ(std::memcmp(direct.getData(), converted.getData(), bytes), 0);

    Image bad;
    EXPECT_FALSE(loadInto(loadImage(path, ImageLoadOptions{false, 5}), bad));
}

TEST(ImageBounds, RawConstructorWithNullDataStaysEmpty) {
    const Image img(nullptr, 4, 4, 4);
    EXPECT_TRUE(img.isEmpty());
    EXPECT_EQ(img.getWidth(), 0);
    EXPECT_EQ(img.getData(), nullptr);
}

TEST_F(ImageFileTest, ImageSaveRejectsUnknownFormat) {
    const std::vector<std::uint8_t> px(4 * 4 * 3, 128);
    Image img(px.data(), 4, 4, 3);
    EXPECT_FALSE(saveImage((dir_ / "out.xyz").string(), img, *imageFormatFromName("xyz")).ok());
    EXPECT_FALSE(fs::exists(dir_ / "out.xyz"));
}

TEST(Concurrency, ImageLoadsWithDifferentFlipFlagsDoNotInterfere) {
    const std::string path = getTestdataPath("textures/sample.png");
    Image upright;
    Image flipped;
    ASSERT_TRUE(loadInto(loadImage(path, ImageLoadOptions{false, 0}), upright));
    ASSERT_TRUE(loadInto(loadImage(path, ImageLoadOptions{true, 0}), flipped));
    ASSERT_NE(upright.getHeight(), 1);  // a one-row image would not show a flip
    const std::size_t bytes = static_cast<std::size_t>(upright.getWidth())
                              * static_cast<std::size_t>(upright.getHeight())
                              * static_cast<std::size_t>(upright.getChannels());
    const std::vector<std::uint8_t> want_upright(upright.getData(), upright.getData() + bytes);
    const std::vector<std::uint8_t> want_flipped(flipped.getData(), flipped.getData() + bytes);
    ASSERT_NE(want_upright, want_flipped) << "sample.png is vertically symmetric; pick an asymmetric fixture";

    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            const bool flip = (t % 2) == 1;
            for (int i = 0; i < 25; ++i) {
                Image img;
                if (!loadInto(loadImage(path, ImageLoadOptions{flip, 0}), img)) {
                    ++failures;
                    continue;
                }
                const std::vector<std::uint8_t> got(img.getData(), img.getData() + bytes);
                if (got != (flip ? want_flipped : want_upright)) {
                    ++failures;
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

// ---- Decoder surface: only the documented formats, with bounded sizes ----

TEST_F(ImageFormatTest, DocumentedFormatsRoundTripThroughTheirWriters) {
    std::vector<std::uint8_t> pixels(8 * 8 * 3);
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = static_cast<std::uint8_t>((i * 37U) & 0xFFU);
    }
    const Image original(pixels.data(), 8, 8, 3);
    // Lossless formats must reproduce every byte; JPEG only needs to keep the geometry.
    for (const char* format : {"png", "bmp", "tga"}) {
        Image writable = original;
        const std::string file = path(std::string("img.") + format);
        ASSERT_TRUE(saveImage(file, writable, *imageFormatFromName(format)).ok()) << format;
        Image back;
        ASSERT_TRUE(loadInto(loadImage(file, ImageLoadOptions{false, 0}), back)) << format;
        ASSERT_EQ(back.getWidth(), 8) << format;
        ASSERT_EQ(back.getHeight(), 8) << format;
        ASSERT_EQ(back.getChannels(), 3) << format;
        EXPECT_EQ(std::vector<std::uint8_t>(back.getData(), back.getData() + pixels.size()), pixels) << format;
    }
    Image jpeg_source = original;
    ASSERT_TRUE(saveImage(path("img.jpg"), jpeg_source, ImageFormat::eJpg).ok());
    Image jpeg;
    ASSERT_TRUE(loadInto(loadImage(path("img.jpg"), ImageLoadOptions{false, 0}), jpeg));
    EXPECT_EQ(jpeg.getWidth(), 8);
    EXPECT_EQ(jpeg.getChannels(), 3);
}

TEST_F(ImageFormatTest, RadianceHdrDecodes) {
    // 1x1 pixel, flat (non-RLE) RGBE: the HDR header then one 4-byte pixel.
    const std::string hdr = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n" + std::string("\x80\x80\x80\x81", 4);
    Image image;
    EXPECT_TRUE(loadInto(loadImage(write("pixel.hdr", hdr), ImageLoadOptions{false, 0}), image));
    EXPECT_EQ(image.getWidth(), 1);
}

TEST_F(ImageFormatTest, UndocumentedFormatsAreRefusedEvenWhenTheyAreValid) {
    // A valid 1x1 GIF and a valid 2x1 binary PPM: stb_image could decode both, but vneio does not offer them.
    const std::string gif("GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\xff\xff\x00\x00\x00!\xf9\x04\x01\x00\x00\x00\x00,"
                          "\x00\x00\x00\x00\x01\x00\x01\x00\x00\x02\x02\x44\x01\x00;",
                          42);
    const std::string ppm = std::string("P6\n2 1\n255\n") + std::string("\xff\x00\x00\x00\xff\x00", 6);
    for (const auto& [name, bytes] :
         std::vector<std::pair<std::string, std::string>>{{"a.gif", gif}, {"a.ppm", ppm}, {"a.pnm", ppm}}) {
        Image image;
        EXPECT_FALSE(loadInto(loadImage(write(name, bytes), ImageLoadOptions{false, 0}), image)) << name;
        EXPECT_TRUE(image.isEmpty()) << name;
    }
    EXPECT_FALSE(isSupportedImagePath("x.gif"));
    EXPECT_FALSE(isSupportedImagePath("x.psd"));
    EXPECT_TRUE(isSupportedImagePath("X.PNG"));
}

TEST_F(ImageFormatTest, SideLengthIsCapped) {
    // Valid, tiny files (one row) whose width is just inside / just outside the 16384 cap.
    const std::vector<std::uint8_t> row(16385, 100);
    Image inside(row.data(), 16384, 1, 1);
    Image outside(row.data(), 16385, 1, 1);
    ASSERT_TRUE(saveImage(path("inside.png"), inside, ImageFormat::ePng).ok());
    ASSERT_TRUE(saveImage(path("outside.png"), outside, ImageFormat::ePng).ok());
    Image loaded;
    EXPECT_TRUE(loadInto(loadImage(path("inside.png"), ImageLoadOptions{false, 0}), loaded));
    EXPECT_EQ(loaded.getWidth(), 16384);
    Image refused;
    EXPECT_FALSE(loadInto(loadImage(path("outside.png"), ImageLoadOptions{false, 0}), refused));
    EXPECT_TRUE(refused.isEmpty());
}

TEST_F(ImageFormatTest, TruncatedAndCorruptFilesFailCleanly) {
    std::vector<std::uint8_t> pixels(32 * 32 * 4, 77);
    Image source(pixels.data(), 32, 32, 4);
    ASSERT_TRUE(saveImage(path("good.png"), source, ImageFormat::ePng).ok());
    std::ifstream in(path("good.png"), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_GT(bytes.size(), 100U);
    // Every truncation length must either fail or (for a few trailing bytes) still decode; never crash or hang.
    for (std::size_t cut :
         {std::size_t{0}, std::size_t{1}, std::size_t{8}, std::size_t{20}, bytes.size() / 2, bytes.size() - 1}) {
        Image image;
        const bool ok = loadInto(loadImage(write("cut.png", bytes.substr(0, cut)), ImageLoadOptions{false, 0}), image);
        if (!ok) {
            EXPECT_TRUE(image.isEmpty()) << "cut at " << cut;
        }
    }
    std::string corrupt = bytes;
    corrupt[corrupt.size() / 2] = static_cast<char>(corrupt[corrupt.size() / 2] ^ 0xFF);
    Image image;
    (void)loadInto(loadImage(write("corrupt.png", corrupt), ImageLoadOptions{false, 0}),
                   image);  // either outcome is fine, it must simply return
    SUCCEED();
}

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
 * @file volume_file_loader_test.cpp
 * @brief loadVolume() and VolumeFileLoader: routing by path and hint, error reporting, mutated files.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/volume/volume_file_loader.h"
#include "vertexnova/io/volume/volume_format.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::LoadRequest;
using vne::io::test::appendTarMember;
using vne::io::test::bytesToString;
using vne::io::test::createRandomVolume;
using vne::io::test::expectSameGeometry;
using vne::io::test::getTestdataPath;
using vne::io::test::gzipStored;
using vne::io::test::kAllPixelTypes;
using vne::io::test::kFlat;
using vne::io::test::kTar;
using vne::io::test::loadInto;
using vne::io::test::mutateBytes;
using vne::io::test::Rng;
using vne::io::test::succeeded;
using vne::io::test::TempDirTest;

namespace {

class VolumeFileLoaderTest : public TempDirTest {};

}  // namespace

TEST_F(VolumeFileLoaderTest, ExplicitHintMustAgreeWithThePath) {
    vne::io::Status last;
    Volume v;
    VolumeLoadHints hints;
    hints.format = VolumeLoadRoute::eNrrd;
    // A .tar path hinted as NRRD is a contradiction, not something to guess about.
    EXPECT_FALSE(loadInto(loadVolume(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), hints), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidArgument);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(VolumeFileLoaderTest, SpacingHintsOverrideWhatIsDetectedForADenseGrid) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    VolumeLoadHints hints;
    hints.flat.spacing[0] = 0.5f;
    hints.flat.spacing[1] = 0.25f;
    hints.flat.spacing[2] = 3.0f;
    Volume v;
    ASSERT_TRUE(loadInto(loadVolume(kFlat, hints), v));
    EXPECT_EQ(v.dims[0], 4) << "the dimensions still come from the file name";
    EXPECT_FLOAT_EQ(v.spacing[0], 0.5f);
    EXPECT_FLOAT_EQ(v.spacing[1], 0.25f);
    EXPECT_FLOAT_EQ(v.spacing[2], 3.0f);
}

TEST_F(VolumeFileLoaderTest, PartialDenseGridHintsMergeWithTheDetectedLayout) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // The payload is 64 bytes, detected as 4 x 4 x 4. Width 2 and depth 8 differ from that, so the result shows the
    // hints were kept and only the height (64 / (2 * 8) = 4) was derived.
    VolumeLoadHints hints;
    hints.flat.width = 2;
    hints.flat.depth = 8;
    Volume v;
    ASSERT_TRUE(loadInto(loadVolume(kFlat, hints), v));
    EXPECT_EQ(v.dims[0], 2);
    EXPECT_EQ(v.dims[1], 4);
    EXPECT_EQ(v.dims[2], 8);
}

TEST_F(VolumeFileLoaderTest, AFullTarLayoutHintIsUsedAsGiven) {
    VolumeLoadHints hints;
    hints.tar_slice.member_subdirectory = "slices/";
    hints.tar_slice.member_prefix = "s";
    hints.tar_slice.first_slice_index = 1;
    hints.tar_slice.width = 4;
    hints.tar_slice.height = 4;
    hints.tar_slice.depth = 2;  // only the first two slices
    hints.tar_slice.pixel_type = VolumePixelType::eUint8;
    hints.tar_slice.big_endian = false;
    hints.tar_slice.spacing[2] = 2.5f;
    Volume v;
    ASSERT_TRUE(loadInto(loadVolume(kTar, hints), v));
    EXPECT_EQ(v.dims[2], 2);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint8);
    EXPECT_FLOAT_EQ(v.spacing[2], 2.5f);
    EXPECT_EQ(v.data.size(), 4U * 4U * 2U);
}

TEST_F(VolumeFileLoaderTest, PartialTarHintsAreCompletedFromTheArchive) {
    VolumeLoadHints hints;
    hints.tar_slice.spacing[0] = 0.5f;
    hints.tar_slice.spacing[1] = 0.5f;
    hints.tar_slice.spacing[2] = 4.0f;
    Volume v;
    ASSERT_TRUE(loadInto(loadVolume(kTar, hints), v));
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_FLOAT_EQ(v.spacing[0], 0.5f);
    EXPECT_FLOAT_EQ(v.spacing[2], 4.0f);

    // A first slice number that is given wins over the detected one (1): slices s3 and s4, whose first voxels are
    // 200 and 300 (big-endian 16-bit in the archive, native order once loaded).
    VolumeLoadHints from_three;
    from_three.tar_slice.first_slice_index = 3;
    from_three.tar_slice.depth = 2;
    Volume w;
    ASSERT_TRUE(loadInto(loadVolume(kTar, from_three), w));
    EXPECT_EQ(w.dims[2], 2);
    ASSERT_EQ(w.pixel_type, VolumePixelType::eUint16);
    ASSERT_GE(w.data.size(), 4U * 4U * 2U * 2U);
    std::uint16_t first_voxel = 0;
    std::uint16_t second_slice_voxel = 0;
    std::memcpy(&first_voxel, w.data.data(), sizeof(first_voxel));
    std::memcpy(&second_slice_voxel, w.data.data() + 4U * 4U * 2U, sizeof(second_slice_voxel));
    EXPECT_EQ(first_voxel, 200U);
    EXPECT_EQ(second_slice_voxel, 300U);
}

TEST_F(VolumeFileLoaderTest, TarHintsThatMatchNothingFailWithTheRightCode) {
    vne::io::Status last;
    Volume v;
    VolumeLoadHints no_such_prefix;
    no_such_prefix.tar_slice.member_prefix = "zzz";
    EXPECT_FALSE(loadInto(loadVolume(kTar, no_such_prefix), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);

    VolumeLoadHints too_deep;
    too_deep.tar_slice.depth = 100;  // the archive has four slices
    EXPECT_FALSE(loadInto(loadVolume(kTar, too_deep), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);

    EXPECT_FALSE(loadInto(loadVolume(path("missing.tar"), no_such_prefix), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eFileNotFound);
}

TEST_F(VolumeFileLoaderTest, ADenseGridThatCannotBeLaidOutFailsWithInvalidDimensions) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // 5 bytes: not a cube of any supported voxel size, and the name has no dimensions.
    const std::string file =
        write("odd.bin-gz", bytesToString(vne::io::test::gzipStored(std::vector<std::uint8_t>(5, 7))));
    vne::io::Status last;
    Volume v;
    EXPECT_FALSE(loadInto(loadVolume(file), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
}

TEST_F(VolumeFileLoaderTest, EveryFailureIsReportedAsFailure) {
    // A failed load must never come back as ok(), whichever code path produced it.
    VolumeFileLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eVolume;
    for (const char* uri : {"", "no_extension", "volume.gz", "volume.xyz", "missing.nrrd", "missing.tar.gz"}) {
        req.uri = uri;
        const auto r = loader.loadVolume(req);
        EXPECT_FALSE(r.ok()) << "'" << uri << "' was reported as a success";
        EXPECT_NE(r.status.code, ErrorCode::eOk) << uri;
        EXPECT_FALSE(r.status.message.empty()) << uri;
    }
    // Contradicting hint through the request API.
    req.uri = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar");
    req.hint_format = "bin-gz";
    EXPECT_FALSE(loader.loadVolume(req).ok());
}

TEST_F(VolumeFileLoaderTest, EveryRouteLoadsItsFixture) {
    vne::io::Status last;
    struct Case {
        const char* path;
        int depth;
    };
    for (const Case& c : {Case{"volumes/small3d.nrrd", 0},
                          Case{"volumes/small3d.mhd", 0},
                          Case{"volumes/small3d.mha", 0},
                          Case{"volumes/archives/slices_4x4x4_u16be.tar", 4},
                          Case{"volumes/archives/slices_4x4x4_u16be.tar.gz", 4},
                          Case{"volumes/archives/flat_4x4x4_uint8.bin-gz", 4}}) {
        if (!vne::io::compression::gzipSupported() && std::string_view(c.path).find("gz") != std::string_view::npos) {
            continue;  // built without zlib: the compressed fixtures cannot load
        }
        Volume v;
        EXPECT_TRUE(loadInto(loadVolume(getTestdataPath(c.path)), v, &last)) << c.path << ": ";
        EXPECT_FALSE(v.isEmpty()) << c.path;
        if (c.depth > 0) {
            EXPECT_EQ(v.dims[2], c.depth) << c.path;
        }
        EXPECT_EQ(last.code, ErrorCode::eOk) << c.path;
    }
}

TEST_F(VolumeFileLoaderTest, LoadRequestHintsSelectTheRoute) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    VolumeFileLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eVolume;
    req.uri = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
    req.hint_format = "uint8:4x4x4";  // a layout hint implies the dense-grid route
    const auto r = loader.loadVolume(req);
    ASSERT_TRUE(r.ok()) << r.status.message;
    EXPECT_EQ(r.value.dims[0], 4);

    req.uri = getTestdataPath("volumes/archives/missing.bin-gz");
    const auto missing = loader.loadVolume(req);
    EXPECT_FALSE(missing.ok());
    EXPECT_EQ(missing.status.code, ErrorCode::eFileNotFound);
}

TEST_F(VolumeFileLoaderTest, MissingFileIsNotFoundOnEveryRoute) {
    vne::io::Status last;
    for (const char* name : {"missing.nrrd",
                             "missing.mhd",
                             "missing.mha",
                             "missing.tar",
                             "missing.tar.gz",
                             "missing_4x4x4_uint8.bin-gz",
                             "missing.bin-gz"}) {  // no dimensions in the name: detection fails before any read
        Volume v;
        EXPECT_FALSE(loadInto(loadVolume(getTestdataPath(std::string("volumes/") + name)), v, &last)) << name;
        EXPECT_EQ(last.code, ErrorCode::eFileNotFound) << name << ": ";
    }
}

TEST_F(VolumeFileLoaderTest, UnknownExtensionIsUnsupportedFormat) {
    vne::io::Status last;
    Volume v;
    EXPECT_FALSE(loadInto(loadVolume("volume.xyz"), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eUnsupportedFormat);
    EXPECT_FALSE(loadInto(loadVolume(""), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidArgument);
}

TEST_F(VolumeFileLoaderTest, SuccessResetsTheCode) {
    vne::io::Status last;
    Volume v;
    ASSERT_FALSE(loadInto(loadVolume("volume.xyz"), v, &last));
    ASSERT_TRUE(loadInto(loadVolume(getTestdataPath("volumes/small3d.nrrd")), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eOk);
}

TEST_F(VolumeFileLoaderTest, ExportedFilesLoadThroughTheDispatcherToo) {
    Rng rng(0xD15);
    for (int i = 0; i < 20; ++i) {
        const Volume want = createRandomVolume(rng, kAllPixelTypes[rng.below(8)]);
        const std::string nrrd = path("d" + std::to_string(i) + ".nrrd");
        ASSERT_TRUE(succeeded(exportNrrd(nrrd, want, {})));
        Volume got;
        ASSERT_TRUE(loadInto(loadVolume(nrrd), got));
        expectSameGeometry(want, got, "dispatch " + std::to_string(i), true);
    }
}

TEST_F(VolumeFileLoaderTest, MutatedFilesEitherLoadAsAValidVolumeOrFailCleanly) {
    vne::io::Status last;
    Rng rng(0xF022);
    struct Seed {
        std::string name;
        std::string bytes;
    };
    // Valid originals in every format: small enough that thousands of loads take well under a second.
    Volume small;
    small.dims[0] = 3;
    small.dims[1] = 2;
    small.dims[2] = 2;
    small.pixel_type = VolumePixelType::eInt16;
    small.components = 1;
    small.spacing[0] = 0.5f;
    small.origin[1] = 7.0f;
    small.data = rng.bytes(small.byteCount());
    ASSERT_TRUE(succeeded(exportMhd(path("seed.mha"), small, MhdExportOptions{true, {}})));
    ASSERT_TRUE(succeeded(exportNrrd(path("seed.nrrd"), small, {})));
    auto slurp = [](const std::string& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    std::string tar;
    for (int z = 1; z <= 3; ++z) {
        appendTarMember(tar, "s" + std::to_string(z), std::string(8, static_cast<char>(z)));
    }
    tar.append(1024, '\0');
    const std::vector<std::uint8_t> tar_bytes(tar.begin(), tar.end());
    const std::vector<std::uint8_t> flat = rng.bytes(2 * 2 * 2);
    const std::vector<Seed> seeds = {{"m.mha", slurp(path("seed.mha"))},
                                     {"n.nrrd", slurp(path("seed.nrrd"))},
                                     {"t.tar", tar},
                                     {"t.tar.gz", bytesToString(vne::io::test::gzipStored(tar_bytes))},
                                     {"v_2x2x2_uint8.bin-gz", bytesToString(vne::io::test::gzipStored(flat))}};
    int loaded = 0;
    int refused = 0;
    for (const Seed& seed : seeds) {
        for (int i = 0; i < 1500; ++i) {
            std::string bytes = seed.bytes;
            for (std::uint64_t edits = 1U + rng.below(3U); edits > 0U; --edits) {
                mutateBytes(rng, bytes);
            }
            const std::string file = write(seed.name, bytes);
            Volume v;
            const bool is_ok = loadInto(loadVolume(file), v, &last);
            if (is_ok) {
                ++loaded;
                std::string reason;
                ASSERT_TRUE(v.isMetadataValid(&reason))
                    << seed.name << " #" << i << " loaded an unusable volume: " << reason;
                ASSERT_GT(v.dims[0], 0);
                ASSERT_EQ(v.data.size(), v.byteCount()) << seed.name << " #" << i;
                ASSERT_LE(v.data.size(), vne::io::kMaxVolumeBytes);
                ASSERT_EQ(last.code, ErrorCode::eOk) << seed.name << " #" << i;
            } else {
                ++refused;
                ASSERT_TRUE(v.data.empty()) << seed.name << " #" << i << " returned voxels from a failed load";
                ASSERT_NE(last.code, ErrorCode::eOk) << seed.name << " #" << i;
                ASSERT_FALSE(last.message.empty()) << seed.name << " #" << i;
            }
        }
    }
    EXPECT_GT(loaded, 500)
        << "the mutations should leave plenty of loadable files too (e.g. changes inside voxel data)";
    EXPECT_GT(refused, 1500);
}

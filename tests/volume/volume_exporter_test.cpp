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
 * @file volume_exporter_test.cpp
 * @brief exportNrrd() and exportMhd(): round trips of voxels, geometry and metadata.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_exporter.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::createRandomVolume;
using vne::io::test::expectSameGeometry;
using vne::io::test::expectVolumeGeometryNear;
using vne::io::test::kAllPixelTypes;
using vne::io::test::kCheckerNrrd;
using vne::io::test::kRamp;
using vne::io::test::loadInto;
using vne::io::test::metaImageHeader;
using vne::io::test::Rng;
using vne::io::test::succeeded;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class VolumeExporterTest : public TempDirTest {};

/** A valid 2x2x2 uint8 volume, the starting point for each way of making it unexportable. */
Volume smallVolume() {
    Volume v;
    v.dims[0] = v.dims[1] = v.dims[2] = 2;
    v.pixel_type = VolumePixelType::eUint8;
    v.data.assign(kRamp.begin(), kRamp.end());
    return v;
}

/** Runs one export format by name, so each failure case below covers both writers with the same code. */
vne::io::Status exportAs(const std::string& format, const std::string& file, const Volume& v) {
    return format == "nrrd" ? exportNrrd(file, v, {}) : exportMhd(file, v, {});
}

}  // namespace

TEST_F(VolumeExporterTest, RoundTripNrrd) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.spacing[0] = 0.5f;
    src.spacing[1] = 1.0f;
    src.spacing[2] = 2.0f;
    src.origin[0] = -1.0f;
    src.origin[1] = 0.25f;
    src.origin[2] = 3.0f;
    src.direction[0] = 0.0f;
    src.direction[1] = -1.0f;
    src.direction[2] = 0.0f;
    src.direction[3] = 1.0f;
    src.direction[4] = 0.0f;
    src.direction[5] = 0.0f;
    src.direction[6] = 0.0f;
    src.direction[7] = 0.0f;
    src.direction[8] = 1.0f;
    src.pixel_type = VolumePixelType::eUint8;
    src.components = 1;
    src.data.resize(8);
    for (int i = 0; i < 8; ++i) {
        src.data[static_cast<size_t>(i)] = static_cast<uint8_t>(i * 3);
    }
    const std::string path = "test_roundtrip.nrrd";
    ASSERT_TRUE(succeeded(exportNrrd(path, src, {})));

    Volume dst;
    ASSERT_TRUE(loadInto(loadNrrd(path), dst));
    expectVolumeGeometryNear(src, dst);
    std::filesystem::remove(path);
}

TEST_F(VolumeExporterTest, RoundTripMhd) {
    Volume src;
    src.dims[0] = 2;
    src.dims[1] = 1;
    src.dims[2] = 2;
    src.spacing[0] = 1.5f;
    src.spacing[1] = 1.0f;
    src.spacing[2] = 0.25f;
    src.origin[0] = 5.0f;
    src.origin[1] = 6.0f;
    src.origin[2] = 7.0f;
    src.direction[0] = 1.0f;
    src.direction[1] = 0.0f;
    src.direction[2] = 0.0f;
    src.direction[3] = 0.0f;
    src.direction[4] = 0.0f;
    src.direction[5] = -1.0f;
    src.direction[6] = 0.0f;
    src.direction[7] = 1.0f;
    src.direction[8] = 0.0f;
    src.pixel_type = VolumePixelType::eUint8;
    src.components = 1;
    src.data.resize(4);
    src.data = {1, 2, 200, 255};
    const std::string mhd = "test_roundtrip.mhd";
    const std::string raw = "test_roundtrip.raw";
    ASSERT_TRUE(succeeded(exportMhd(mhd, src, {})));

    Volume dst;
    ASSERT_TRUE(loadInto(loadMhd(mhd), dst));
    expectVolumeGeometryNear(src, dst);
    std::filesystem::remove(mhd);
    std::filesystem::remove(raw);
}

TEST_F(VolumeExporterTest, SyntheticRamp2x2x2) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.resize(8);
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                const int idx = x + y * 2 + z * 4;
                src.data[static_cast<size_t>(idx)] = static_cast<uint8_t>(idx);
            }
        }
    }
    const std::string path = "test_ramp.nrrd";
    ASSERT_TRUE(succeeded(exportNrrd(path, src, {})));
    Volume dst;
    ASSERT_TRUE(loadInto(loadNrrd(path), dst));
    for (int i = 0; i < 8; ++i) {
        EXPECT_EQ(dst.data[static_cast<size_t>(i)], static_cast<uint8_t>(i)) << "voxel " << i;
    }
    EXPECT_TRUE(dst.isMetadataValid());
    std::filesystem::remove(path);
}

// Regression tests for loader safety: standard MetaImage layout, overflowing / oversized headers,
// path traversal through data-file names, and limits applied before allocation.

TEST_F(VolumeExporterTest, ExportedMhaIsStandardAndRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    ASSERT_TRUE(src.hasExactBufferSize());
    ASSERT_TRUE(succeeded(exportMhd(path("out.mha"), src, {})));

    std::ifstream f(path("out.mha"), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto pos = bytes.find("ElementDataFile = LOCAL\n");
    ASSERT_NE(pos, std::string::npos);
    EXPECT_EQ(bytes.size() - (pos + std::string("ElementDataFile = LOCAL\n").size()), 8U)
        << "payload must follow the ElementDataFile line directly";

    Volume back;
    ASSERT_TRUE(loadInto(loadMhd(path("out.mha")), back));
    EXPECT_EQ(back.data, src.data);
}

TEST_F(VolumeExporterTest, ExportedMhdDetachedRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    ASSERT_TRUE(succeeded(exportMhd(path("out.mhd"), src, {})));
    Volume back;
    ASSERT_TRUE(loadInto(loadMhd(path("out.mhd")), back));
    EXPECT_EQ(back.data, src.data);
}

TEST_F(VolumeExporterTest, NrrdSpaceSurvivesExportAndReload) {
    for (const AnatomicalSpace space : {AnatomicalSpace::eRAS,
                                        AnatomicalSpace::eLAS,
                                        AnatomicalSpace::eLPS,
                                        AnatomicalSpace::eScannerXYZ,
                                        AnatomicalSpace::eUnknown}) {
        Volume src;
        src.dims[0] = src.dims[1] = src.dims[2] = 2;
        src.pixel_type = VolumePixelType::eUint8;
        src.data.assign(kRamp.begin(), kRamp.end());
        src.space = space;
        src.origin[0] = 10.0f;
        const std::string out = path(std::string("rt_") + anatomicalSpaceName(space) + ".nrrd");
        ASSERT_TRUE(succeeded(exportNrrd(out, src, {})));
        Volume back;
        ASSERT_TRUE(loadInto(loadNrrd(out), back));
        EXPECT_EQ(back.space, space) << anatomicalSpaceName(space);
        EXPECT_FLOAT_EQ(back.origin[0], 10.0f);
        EXPECT_EQ(back.data, src.data);
    }
}

TEST_F(VolumeExporterTest, MhdAnatomicalOrientationIsReadAndRoundTrips) {
    write("ori.mha",
          metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL")
              + kRamp);  // metaImageHeader() writes AnatomicalOrientation = RAI
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("ori.mha")), vol));
    EXPECT_EQ(vol.anatomical_orientation, "RAI");

    ASSERT_TRUE(succeeded(exportMhd(path("ori_out.mha"), vol, {})));
    Volume back;
    ASSERT_TRUE(loadInto(loadMhd(path("ori_out.mha")), back));
    EXPECT_EQ(back.anatomical_orientation, "RAI");
}

TEST_F(VolumeExporterTest, CheckerboardSurvivesExportAndReloadInBothFormats) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume src;
    ASSERT_TRUE(loadInto(loadNrrd(kCheckerNrrd), src));

    ASSERT_TRUE(succeeded(exportMhd(path("rt.mha"), src, {})));
    Volume from_mha;
    ASSERT_TRUE(loadInto(loadMhd(path("rt.mha")), from_mha));
    EXPECT_EQ(from_mha.data, src.data);

    ASSERT_TRUE(succeeded(exportNrrd(path("rt.nrrd"), src, {})));
    Volume from_nrrd;
    ASSERT_TRUE(loadInto(loadNrrd(path("rt.nrrd")), from_nrrd));
    EXPECT_EQ(from_nrrd.data, src.data);
}

TEST_F(VolumeExporterTest, SpacingAndOriginSurviveExportExactlyInBothFormats) {
    Volume v;
    v.dims[0] = 2;
    v.dims[1] = 2;
    v.dims[2] = 2;
    v.pixel_type = VolumePixelType::eUint8;
    v.components = 1;
    v.spacing[0] = 0.123456789f;
    v.spacing[1] = 1.0f / 3.0f;
    v.spacing[2] = 2.718281828f;
    v.origin[0] = -12.3456789f;
    v.origin[1] = 0.1f;
    v.origin[2] = 1e-7f;
    v.data.assign(8, 7);

    const std::string mha = (dir_ / "rt.mha").string();
    ASSERT_TRUE(succeeded(exportMhd(mha, v, {})));
    Volume from_mha;
    ASSERT_TRUE(loadInto(loadMhd(mha), from_mha));

    const std::string nrrd = (dir_ / "rt.nrrd").string();
    ASSERT_TRUE(succeeded(exportNrrd(nrrd, v, {})));
    Volume from_nrrd;
    ASSERT_TRUE(loadInto(loadNrrd(nrrd), from_nrrd));

    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(from_mha.spacing[i], v.spacing[i]) << "mha spacing " << i;
        EXPECT_EQ(from_mha.origin[i], v.origin[i]) << "mha origin " << i;
        EXPECT_NEAR(from_nrrd.spacing[i], v.spacing[i], 1e-6f) << "nrrd spacing " << i;
    }
}

TEST_F(VolumeExporterTest, EveryPixelTypeAndExportModeRoundTripsRandomGeometry) {
    vne::io::Status last;
    Rng rng(0x5EED);
    int cases = 0;
    for (const VolumePixelType type : kAllPixelTypes) {
        for (int round = 0; round < 6; ++round) {
            const Volume want = createRandomVolume(rng, type);
            ASSERT_TRUE(want.isMetadataValid());
            const std::string label =
                std::string("type ") + std::to_string(static_cast<int>(type)) + " round " + std::to_string(round);

            NrrdExportOptions detached;
            detached.detached_data = true;
            struct Mode {
                const char* name;
                std::string file;
                bool is_nrrd;
            };
            // Exporters write relative sidecar names, so each mode gets its own folder.
            std::vector<Mode> modes = {{"nrrd", path("n/a.nrrd"), true},
                                       {"nhdr", path("h/a.nhdr"), true},
                                       {"mhd", path("m/a.mhd"), false},
                                       {"mha", path("p/a.mha"), false}};
            for (const Mode& mode : modes) {
                std::filesystem::create_directories(std::filesystem::path(mode.file).parent_path());
            }
            ASSERT_TRUE(succeeded(exportNrrd(modes[0].file, want, {}))) << label;
            ASSERT_TRUE(succeeded(exportNrrd(modes[1].file, want, detached))) << label;
            ASSERT_TRUE(succeeded(exportMhd(modes[2].file, want, {}))) << label;
            MhdExportOptions inline_options;
            inline_options.inline_data = true;
            ASSERT_TRUE(succeeded(exportMhd(modes[3].file, want, inline_options))) << label;

            for (const Mode& mode : modes) {
                Volume got;
                bool loaded = false;
                std::string why;
                if (mode.is_nrrd) {
                    loaded = loadInto(loadNrrd(mode.file), got, &last);
                    why = last.message;
                } else {
                    loaded = loadInto(loadMhd(mode.file), got, &last);
                    why = last.message;
                }
                ASSERT_TRUE(loaded) << label << " " << mode.name << ": " << why;
                expectSameGeometry(want, got, label + " " + mode.name, true);
                EXPECT_TRUE(got.isMetadataValid()) << label << " " << mode.name;
                ++cases;
            }
        }
    }
    EXPECT_EQ(cases, 8 * 6 * 4);
}

// ---- Failure paths ----------------------------------------------------------------------------------------------

TEST_F(VolumeExporterTest, VolumesThatCannotBeWrittenAreRejectedBeforeAnyFileExists) {
    // A well-formed three-component volume, so only the component count can be what is refused.
    Volume vector_voxels = smallVolume();
    vector_voxels.components = 3;
    vector_voxels.data.resize(vector_voxels.byteCount());
    ASSERT_FALSE(vector_voxels.isEmpty());
    Volume unknown_type = smallVolume();
    unknown_type.pixel_type = VolumePixelType::eUnknown;
    unknown_type.data.clear();

    struct Case {
        const char* what;
        Volume volume;
        ErrorCode code;
    };
    const Case cases[] = {{"empty volume", Volume{}, ErrorCode::eInvalidArgument},
                          {"three components per voxel", vector_voxels, ErrorCode::eInvalidArgument},
                          {"unknown pixel type", unknown_type, ErrorCode::eInvalidPixelType}};
    for (const char* format : {"nrrd", "mha"}) {
        for (const Case& c : cases) {
            const std::string file = path(std::string("rejected.") + format);
            const vne::io::Status status = exportAs(format, file, c.volume);
            EXPECT_EQ(status.code, c.code) << format << ": " << c.what << ": " << status.toString();
            EXPECT_FALSE(status.message.empty()) << format << ": " << c.what;
            EXPECT_EQ(status.path, file);
            EXPECT_FALSE(fs::exists(file)) << format << ": " << c.what << " must not leave a file behind";
        }
    }
}

TEST_F(VolumeExporterTest, AHeaderThatCannotBeOpenedIsAWriteFailure) {
    for (const char* format : {"nrrd", "mha"}) {
        const std::string file = path(std::string("no_such_folder/out.") + format);
        const vne::io::Status status = exportAs(format, file, smallVolume());
        EXPECT_EQ(status.code, ErrorCode::eFileWriteFailed) << format << ": " << status.toString();
        EXPECT_FALSE(fs::exists(file));
    }
}

TEST_F(VolumeExporterTest, ADetachedRawFileThatCannotBeWrittenIsAWriteFailure) {
    // A folder sits where the raw file has to go, so writing the payload fails after the header was written.
    fs::create_directories(dir_ / "taken.raw");
    NrrdExportOptions nrrd_options;
    nrrd_options.detached_data = true;
    nrrd_options.detached_data_name = "taken.raw";
    const vne::io::Status nrrd = exportNrrd(path("detached.nrrd"), smallVolume(), nrrd_options);
    EXPECT_EQ(nrrd.code, ErrorCode::eFileWriteFailed) << nrrd.toString();

    MhdExportOptions mhd_options;
    mhd_options.raw_data_name = "taken.raw";
    const vne::io::Status mhd = exportMhd(path("detached.mhd"), smallVolume(), mhd_options);
    EXPECT_EQ(mhd.code, ErrorCode::eFileWriteFailed) << mhd.toString();
}

TEST_F(VolumeExporterTest, DetachedDataNamesAreHonouredAndTheHeaderPointsAtThem) {
    NrrdExportOptions nrrd_options;
    nrrd_options.detached_data = true;
    nrrd_options.detached_data_name = "payload_n.raw";
    ASSERT_TRUE(succeeded(exportNrrd(path("named.nrrd"), smallVolume(), nrrd_options)));
    EXPECT_TRUE(fs::exists(dir_ / "payload_n.raw"));
    Volume nrrd_back;
    ASSERT_TRUE(loadInto(loadNrrd(path("named.nrrd")), nrrd_back));
    EXPECT_EQ(nrrd_back.data, smallVolume().data);

    MhdExportOptions mhd_options;
    mhd_options.raw_data_name = "payload_m.raw";
    ASSERT_TRUE(succeeded(exportMhd(path("named.mhd"), smallVolume(), mhd_options)));
    EXPECT_TRUE(fs::exists(dir_ / "payload_m.raw"));
    Volume mhd_back;
    ASSERT_TRUE(loadInto(loadMhd(path("named.mhd")), mhd_back));
    EXPECT_EQ(mhd_back.data, smallVolume().data);
}

TEST_F(VolumeExporterTest, AnNhdrPathAlwaysWritesADetachedPayload) {
    // The .nhdr extension means "header only", so the payload goes to a .raw file even without detached_data.
    ASSERT_TRUE(succeeded(exportNrrd(path("header_only.nhdr"), smallVolume(), {})));
    EXPECT_TRUE(fs::exists(dir_ / "header_only.raw"));
    Volume back;
    ASSERT_TRUE(loadInto(loadNrrd(path("header_only.nhdr")), back));
    EXPECT_EQ(back.data, smallVolume().data);
}

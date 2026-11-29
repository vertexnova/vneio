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
 * @file volume_format_test.cpp
 * @brief Volume path classification and routing (volume_format.h, VolumeLoader hints).
 */

#include "common/test_paths.h"
#include "vertexnova/io/image/volume_format.h"
#include "vertexnova/io/image/volume_loader_dispatch.h"

#include <string>

#include <gtest/gtest.h>

using namespace vne::image;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;

TEST(VolumeFormat, SemanticFormatsAreRecognisedInAnyCase) {
    EXPECT_EQ(parseVolumePath("a/b/head.nrrd").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("HEAD.NRRD").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("x.nhdr").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("x.mhd").semantic, VolumeSemanticFormat::eMhd);
    EXPECT_EQ(parseVolumePath("x.MHA").semantic, VolumeSemanticFormat::eMhd);
    EXPECT_TRUE(parseVolumePath("x.nrrd").hasSemanticFormat());
    EXPECT_TRUE(parseVolumePath("x.nrrd").isRoutable());
}

TEST(VolumeFormat, ArchivesAndDenseGrids) {
    const VolumePathDescriptor targz = parseVolumePath("CThead.tar.gz");
    EXPECT_EQ(targz.archive, VolumeArchive::eTar);
    EXPECT_EQ(targz.compression, VolumeCompression::eGzip);
    EXPECT_EQ(targz.layout, VolumeVoxelLayout::eSliceStack);
    EXPECT_TRUE(targz.isRoutable());

    EXPECT_EQ(parseVolumePath("CThead.TGZ").archive, VolumeArchive::eTar);
    const VolumePathDescriptor tar = parseVolumePath("CThead.tar");
    EXPECT_EQ(tar.compression, VolumeCompression::eNone);
    EXPECT_TRUE(tar.isRoutable());

    const VolumePathDescriptor flat = parseVolumePath("brain_180x216x180.bin-gz");
    EXPECT_EQ(flat.layout, VolumeVoxelLayout::eDenseGrid);
    EXPECT_EQ(flat.compression, VolumeCompression::eGzip);
    EXPECT_EQ(flat.archive, VolumeArchive::eNone);
    EXPECT_TRUE(flat.isRoutable());
}

TEST(VolumeFormat, AmbiguousAndUnknownPathsAreNotRoutable) {
    for (const char* path : {"", "volume", "volume.gz", "volume.raw", "volume.nrrd.bak", "tar", "x.tar.bz2"}) {
        const VolumePathDescriptor d = parseVolumePath(path);
        EXPECT_FALSE(d.isRoutable()) << path;
        EXPECT_EQ(volumeLoadRouteFromDescriptor(d), VolumeLoadRoute::eUnknown) << path;
    }
}

TEST(VolumeFormat, RoutesAndNames) {
    EXPECT_EQ(volumeLoadRouteFromPath("a.nrrd"), VolumeLoadRoute::eNrrd);
    EXPECT_EQ(volumeLoadRouteFromPath("a.mha"), VolumeLoadRoute::eMhd);
    EXPECT_EQ(volumeLoadRouteFromPath("a.tar"), VolumeLoadRoute::eSliceStackArchive);
    EXPECT_EQ(volumeLoadRouteFromPath("a.tar.gz"), VolumeLoadRoute::eSliceStackArchive);
    EXPECT_EQ(volumeLoadRouteFromPath("a.bin-gz"), VolumeLoadRoute::eDenseGridGzip);
    EXPECT_EQ(volumeLoadRouteFromPath("a.gz"), VolumeLoadRoute::eUnknown);
    EXPECT_STRNE(volumeLoadRouteName(VolumeLoadRoute::eNrrd), volumeLoadRouteName(VolumeLoadRoute::eMhd));
    EXPECT_NE(std::string(volumeLoadRouteName(VolumeLoadRoute::eUnknown)), "");
    EXPECT_FALSE(describeVolumePath(parseVolumePath("a.tar.gz")).empty());
}

TEST(VolumeLoaderRouting, ExplicitHintMustAgreeWithThePath) {
    VolumeLoader loader;
    Volume v;
    VolumeLoadHints hints;
    hints.format = VolumeLoadRoute::eNrrd;
    // A .tar path hinted as NRRD is a contradiction, not something to guess about.
    EXPECT_FALSE(loader.load(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), v, hints));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidArgument);
    EXPECT_TRUE(v.data.empty());
}

TEST(VolumeLoaderRouting, EveryFailureIsReportedAsFailure) {
    // A failed load must never come back as ok(), whichever code path produced it.
    VolumeLoader loader;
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

TEST(StatusHelpers, FailureCodeNeverMeansSuccess) {
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eOk), ErrorCode::eUnknown);
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eFileNotFound), ErrorCode::eFileNotFound);
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eUnknown), ErrorCode::eUnknown);
}

TEST(VolumeLoaderRouting, EveryRouteLoadsItsFixture) {
    VolumeLoader loader;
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
        Volume v;
        EXPECT_TRUE(loader.load(getTestdataPath(c.path), v)) << c.path << ": " << loader.getLastError();
        EXPECT_FALSE(v.isEmpty()) << c.path;
        if (c.depth > 0) {
            EXPECT_EQ(v.dims[2], c.depth) << c.path;
        }
        EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eOk) << c.path;
    }
}

TEST(VolumeLoaderRouting, LoadRequestHintsSelectTheRoute) {
    VolumeLoader loader;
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

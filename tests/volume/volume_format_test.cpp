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
 * @brief parseVolumePath() and the load routes derived from a path.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_format.h"

#include <string>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;

TEST(VolumeFormatTest, SemanticFormatsAreRecognisedInAnyCase) {
    EXPECT_EQ(parseVolumePath("a/b/head.nrrd").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("HEAD.NRRD").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("x.nhdr").semantic, VolumeSemanticFormat::eNrrd);
    EXPECT_EQ(parseVolumePath("x.mhd").semantic, VolumeSemanticFormat::eMhd);
    EXPECT_EQ(parseVolumePath("x.MHA").semantic, VolumeSemanticFormat::eMhd);
    EXPECT_TRUE(parseVolumePath("x.nrrd").hasSemanticFormat());
    EXPECT_TRUE(parseVolumePath("x.nrrd").isRoutable());
}

TEST(VolumeFormatTest, ArchivesAndDenseGrids) {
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

TEST(VolumeFormatTest, AmbiguousAndUnknownPathsAreNotRoutable) {
    for (const char* path : {"", "volume", "volume.gz", "volume.raw", "volume.nrrd.bak", "tar", "x.tar.bz2"}) {
        const VolumePathDescriptor d = parseVolumePath(path);
        EXPECT_FALSE(d.isRoutable()) << path;
        EXPECT_EQ(volumeLoadRouteFromDescriptor(d), VolumeLoadRoute::eUnknown) << path;
    }
}

TEST(VolumeFormatTest, RoutesAndNames) {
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

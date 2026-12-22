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
 * @file volume_test.cpp
 * @brief The Volume value type: defaults, sizes and voxel access.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/volume.h"


#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;

TEST(VolumeTest, DefaultEmpty) {
    Volume vol;
    EXPECT_EQ(vol.width(), 0);
    EXPECT_EQ(vol.height(), 0);
    EXPECT_EQ(vol.depth(), 0);
    EXPECT_TRUE(vol.isEmpty());
    EXPECT_EQ(vol.voxelCount(), 0u);
    EXPECT_EQ(vol.byteCount(), 0u);
    EXPECT_FALSE(vol.hasExactBufferSize());
    EXPECT_TRUE(vol.hasScalarVoxels());
    EXPECT_TRUE(vol.hasIdentityDirection());
    EXPECT_FALSE(vol.isMetadataValid());
}

TEST(VolumeTest, BytesPerVoxel) {
    EXPECT_EQ(bytesPerVoxel(VolumePixelType::eUint8), 1);
    EXPECT_EQ(bytesPerVoxel(VolumePixelType::eUint16), 2);
    EXPECT_EQ(bytesPerVoxel(VolumePixelType::eFloat32), 4);
}

TEST(VolumeTest, VolumeHelpersFilledScalar) {
    Volume vol;
    vol.dims[0] = vol.dims[1] = vol.dims[2] = 2;
    vol.spacing[0] = vol.spacing[1] = vol.spacing[2] = 1.0f;
    vol.pixel_type = VolumePixelType::eUint8;
    vol.components = 1;
    vol.data.assign(8u, 0);
    for (int i = 0; i < 8; ++i) {
        vol.data[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
    }
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_TRUE(vol.hasScalarVoxels());
    EXPECT_TRUE(vol.hasIdentityDirection());
    EXPECT_TRUE(vol.isMetadataValid());
    EXPECT_EQ(vol.readVoxelAt<uint8_t>(7), 7);
}

TEST(VolumeTest, ReadVoxelAtOutOfRangeReturnsZero) {
    Volume vol;
    vol.dims[0] = vol.dims[1] = vol.dims[2] = 1;
    vol.pixel_type = VolumePixelType::eUint8;
    vol.components = 1;
    vol.data.assign(1u, 99);
    EXPECT_EQ(vol.readVoxelAt<uint8_t>(0), 99);
    EXPECT_EQ(vol.readVoxelAt<uint8_t>(1), 0);
    vol.pixel_type = VolumePixelType::eUint16;
    vol.data.assign(1u, 0);
    EXPECT_EQ(vol.readVoxelAt<uint16_t>(0), 0u);
}

TEST(VolumeTest, VolumeHelpersNonScalarComponents) {
    Volume vol;
    vol.dims[0] = vol.dims[1] = vol.dims[2] = 1;
    vol.pixel_type = VolumePixelType::eUint8;
    vol.components = 2;
    vol.data.assign(2u, 0);
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_FALSE(vol.hasScalarVoxels());
    EXPECT_FALSE(vol.isMetadataValid());
}

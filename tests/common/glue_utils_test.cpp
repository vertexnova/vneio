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
 * @file glue_utils_test.cpp
 * @brief Tests for the helpers applications used to re-implement: channel conversion, value ranges and
 *        windowing, archive variants, dataset presets, normal smoothing and material filtering.
 */

#include "common/test_paths.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/tar_slice_volume_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/image/volume_utils.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::image;
using namespace vne::mesh;
using vne::io::test::getTestdataPath;
namespace fs = std::filesystem;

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
    ASSERT_TRUE(direct.loadFromFile(path, false, 4));
    EXPECT_EQ(direct.getChannels(), 4);
    Image converted;
    ASSERT_TRUE(converted.loadFromFile(path, false));
    ASSERT_TRUE(converted.convertChannels(4));
    ASSERT_EQ(direct.getWidth(), converted.getWidth());
    const std::size_t bytes =
        static_cast<std::size_t>(direct.getWidth()) * static_cast<std::size_t>(direct.getHeight()) * 4U;
    EXPECT_EQ(std::memcmp(direct.getData(), converted.getData(), bytes), 0);

    Image bad;
    EXPECT_FALSE(bad.loadFromFile(path, false, 5));
}

// ---- Volume value range and windowing ----

namespace {

Volume makeVolume(VolumePixelType type, std::size_t voxels, const void* bytes, std::size_t byte_count) {
    Volume v;
    v.dims[0] = static_cast<int>(voxels);
    v.dims[1] = 1;
    v.dims[2] = 1;
    v.pixel_type = type;
    v.components = 1;
    v.data.resize(byte_count);
    std::memcpy(v.data.data(), bytes, byte_count);
    return v;
}

}  // namespace

TEST(VolumeRange, CoversEveryScalarType) {
    {
        const std::int16_t d[] = {-300, 5, 1200};
        const auto r = computeValueRange(makeVolume(VolumePixelType::eInt16, 3, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->min, -300.0);
        EXPECT_EQ(r->max, 1200.0);
    }
    {
        const std::uint16_t d[] = {40000, 3, 65535};
        const auto r = computeValueRange(makeVolume(VolumePixelType::eUint16, 3, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->min, 3.0);
        EXPECT_EQ(r->max, 65535.0);
    }
    {
        const float d[] = {0.5f, std::numeric_limits<float>::quiet_NaN(), -2.5f};
        const auto r = computeValueRange(makeVolume(VolumePixelType::eFloat32, 3, d, sizeof d));
        ASSERT_TRUE(r);  // NaN ignored
        EXPECT_EQ(r->min, -2.5);
        EXPECT_EQ(r->max, 0.5);
    }
    {
        const double d[] = {1e300, -1e300};
        const auto r = computeValueRange(makeVolume(VolumePixelType::eFloat64, 2, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->max, 1e300);
    }
}

TEST(VolumeRange, RejectsUnusableVolumes) {
    EXPECT_FALSE(computeValueRange(Volume{}));
    const std::uint8_t d[] = {1, 2, 3};
    Volume short_buffer = makeVolume(VolumePixelType::eUint8, 4, d, sizeof d);  // claims 4 voxels, holds 3
    EXPECT_FALSE(computeValueRange(short_buffer));
    Volume two_components = makeVolume(VolumePixelType::eUint8, 3, d, sizeof d);
    two_components.components = 2;
    EXPECT_FALSE(computeValueRange(two_components));
    Volume unknown = makeVolume(VolumePixelType::eUnknown, 3, d, sizeof d);
    EXPECT_FALSE(computeValueRange(unknown));
}

TEST(VolumeWindow, MapsLinearlyAndClamps) {
    const std::uint16_t d[] = {0, 100, 200, 300, 400};
    const Volume v = makeVolume(VolumePixelType::eUint16, 5, d, sizeof d);
    // Window [100, 300]: below -> 0, 100 -> 0, 200 -> 127 (127.5 truncated), 300 -> 255, above -> 255.
    EXPECT_EQ(windowToUint8(v, 100.0, 300.0), (std::vector<std::uint8_t>{0, 0, 127, 255, 255}));
    EXPECT_TRUE(windowToUint8(v, 300.0, 100.0).empty());  // inverted window
    EXPECT_TRUE(windowToUint8(v, 5.0, 5.0).empty());
    EXPECT_TRUE(windowToUint8(Volume{}, 0.0, 1.0).empty());
}

TEST(VolumeWindow, AutoWindowUsesOwnRangeAndHandlesConstant) {
    const std::int16_t d[] = {-1000, 0, 1000};
    EXPECT_EQ(autoWindowToUint8(makeVolume(VolumePixelType::eInt16, 3, d, sizeof d)),
              (std::vector<std::uint8_t>{0, 127, 255}));
    const std::uint8_t flat[] = {9, 9, 9, 9};
    EXPECT_EQ(autoWindowToUint8(makeVolume(VolumePixelType::eUint8, 4, flat, sizeof flat)),
              (std::vector<std::uint8_t>{0, 0, 0, 0}));
}

// ---- Archive variant lookup ----

class ArchiveVariantTest : public ::testing::Test {
   protected:
    void SetUp() override {
        dir_ = fs::temp_directory_path() / "vneio_archive_variant";
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }
    std::string touch(const std::string& name) const {
        const fs::path p = dir_ / name;
        std::ofstream(p) << "x";
        return p.string();
    }
    fs::path dir_;
};

TEST_F(ArchiveVariantTest, ExistingPathWins) {
    const std::string gz = touch("a.tar.gz");
    touch("a.tar");
    EXPECT_EQ(resolveVolumeArchiveVariant(gz), gz);
}

TEST_F(ArchiveVariantTest, FallsBackBetweenTarAndTarGz) {
    const std::string tar = touch("b.tar");
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "b.tar.gz").string()), tar);
    const std::string gz = touch("c.tar.gz");
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "c.tar").string()), gz);
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "Z.TAR.GZ").string()),
              (dir_ / "Z.TAR.GZ").string());  // no such file, any case
}

TEST_F(ArchiveVariantTest, ReturnsInputWhenNothingExists) {
    const std::string missing = (dir_ / "none.tar.gz").string();
    EXPECT_EQ(resolveVolumeArchiveVariant(missing), missing);
    const std::string other = (dir_ / "volume.nrrd").string();
    EXPECT_EQ(resolveVolumeArchiveVariant(other), other);
}

// ---- Dataset presets ----

TEST(VolumePresets, StanfordAndBrainWebLayouts) {
    const TarSliceVolumeLayout ct = volume_presets::stanfordCTHead();
    EXPECT_EQ(ct.member_prefix, "CThead.");
    EXPECT_EQ(ct.width, 256);
    EXPECT_EQ(ct.height, 256);
    EXPECT_EQ(ct.depth, 113);
    EXPECT_EQ(ct.pixel_type, VolumePixelType::eUint16);
    EXPECT_TRUE(ct.big_endian);
    EXPECT_EQ(ct.spacing[2], 2.0f);
    const TarSliceVolumeLayout mr = volume_presets::stanfordMRBrain();
    EXPECT_EQ(mr.member_prefix, "MRbrain.");
    EXPECT_EQ(mr.depth, 109);
    const FlatVolumeLayout bw = volume_presets::brainWebT1();
    EXPECT_EQ(bw.width, 180);
    EXPECT_EQ(bw.height, 216);
    EXPECT_EQ(bw.depth, 180);
    EXPECT_EQ(bw.pixel_type, VolumePixelType::eUint8);
}

TEST(VolumePresets, PresetWithOverriddenSizeLoadsAnArchive) {
    // The preset's field set is a valid, complete tar layout: only the numbers change for a smaller archive.
    TarSliceVolumeLayout layout = volume_presets::stanfordCTHead();
    layout.member_prefix = "s";
    layout.member_subdirectory = "slices/";
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    TarSliceVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), layout, v))
        << loader.getLastError();
    EXPECT_EQ(v.spacing[2], 2.0f);  // preset spacing carried through
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint16);
}

// ---- Mesh helpers ----

namespace {

/** Two triangles sharing an edge at the given dihedral angle; vertices are duplicated per face (flat shading). */
Mesh makeFoldedQuad(float fold_degrees) {
    const float a = fold_degrees * 3.14159265358979F / 180.0F;
    // Face 1 lies in the XY plane (z=0); face 2 is rotated about the shared edge x=0 (the Y axis).
    const float bx = std::cos(a);
    const float bz = std::sin(a);
    Mesh m;
    m.vertices.resize(6);
    const float pos[6][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 1, 0}, {-bx, 0, bz}};
    for (int i = 0; i < 6; ++i) {
        for (int k = 0; k < 3; ++k) {
            m.vertices[static_cast<std::size_t>(i)].position[k] = pos[i][k];
        }
    }
    m.indices = {0, 1, 2, 3, 4, 5};
    Material mat;
    mat.name = "m";
    m.materials.push_back(mat);
    m.parts.push_back(Submesh{0, 6, 0});
    // Flat per-face normals.
    for (std::size_t f = 0; f < 2; ++f) {
        const auto& p0 = m.vertices[f * 3].position;
        const auto& p1 = m.vertices[f * 3 + 1].position;
        const auto& p2 = m.vertices[f * 3 + 2].position;
        const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (std::size_t k = 0; k < 3; ++k) {
            for (int c = 0; c < 3; ++c) {
                m.vertices[f * 3 + k].normal[c] = n[c] / len;
            }
        }
    }
    m.has_normals = true;
    return m;
}

float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

}  // namespace

TEST(MeshSmooth, GentleFoldIsAveragedAcrossTheSharedEdge) {
    Mesh m = makeFoldedQuad(20.0f);  // normals differ by 20 degrees
    smoothNormals(m, 30.0f);
    // The shared-edge vertices 0 (face 1) and 3 (face 2) sit at the same position: they now agree.
    EXPECT_NEAR(dot(m.vertices[0].normal, m.vertices[3].normal), 1.0f, 1e-5f);
    // Vertex 1 touches only face 1, so it keeps that face's normal (0,0,1).
    EXPECT_NEAR(m.vertices[1].normal[2], 1.0f, 1e-5f);
}

TEST(MeshSmooth, SharpCreaseStaysHard) {
    Mesh m = makeFoldedQuad(80.0f);  // 80 degrees apart, above the 30 degree limit
    const float before0[3] = {m.vertices[0].normal[0], m.vertices[0].normal[1], m.vertices[0].normal[2]};
    smoothNormals(m, 30.0f);
    EXPECT_NEAR(dot(m.vertices[0].normal, before0), 1.0f, 1e-5f);
    EXPECT_LT(dot(m.vertices[0].normal, m.vertices[3].normal), 0.9f);  // still different
}

TEST(MeshSmooth, InvalidAngleLeavesMeshUntouched) {
    Mesh m = makeFoldedQuad(20.0f);
    const Mesh copy = m;
    smoothNormals(m, 0.0f);
    smoothNormals(m, -5.0f);
    smoothNormals(m, 181.0f);
    smoothNormals(m, std::numeric_limits<float>::quiet_NaN());
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_EQ(std::memcmp(m.vertices[i].normal, copy.vertices[i].normal, sizeof(float) * 3), 0);
    }
}

namespace {

/** Two separate triangles, one per material ("body" and "Glass"). */
Mesh makeTwoMaterialMesh() {
    Mesh m;
    m.vertices.resize(6);
    for (std::size_t i = 0; i < 6; ++i) {
        m.vertices[i].position[0] = static_cast<float>(i);
        m.vertices[i].position[1] = static_cast<float>(i) * 2.0f;
    }
    m.indices = {0, 1, 2, 3, 4, 5};
    Material body;
    body.name = "body";
    Material glass;
    glass.name = "Glass";
    m.materials = {body, glass};
    m.parts = {Submesh{0, 3, 0}, Submesh{3, 3, 1}};
    m.has_normals = true;
    return m;
}

}  // namespace

TEST(MeshFilter, ExtractMaterialCompactsVerticesAndIgnoresCase) {
    const Mesh m = makeTwoMaterialMesh();
    const Mesh glass = extractMaterial(m, "glass");
    ASSERT_EQ(glass.vertices.size(), 3U);
    EXPECT_EQ(glass.indices, (std::vector<std::uint32_t>{0, 1, 2}));
    ASSERT_EQ(glass.parts.size(), 1U);
    EXPECT_EQ(glass.parts[0].first_index, 0U);
    EXPECT_EQ(glass.parts[0].index_count, 3U);
    EXPECT_EQ(glass.parts[0].material_index, 1U);  // still indexes the (unchanged) material table
    EXPECT_EQ(glass.materials.size(), 2U);
    EXPECT_EQ(glass.vertices[0].position[0], 3.0f);  // came from source vertex 3
    EXPECT_EQ(glass.aabb_min[0], 3.0f);
    EXPECT_EQ(glass.aabb_max[0], 5.0f);
    EXPECT_EQ(glass.aabb_max[1], 10.0f);
}

TEST(MeshFilter, ExcludeMaterialsKeepsTheRestAndNothingKeptGivesEmpty) {
    const Mesh m = makeTwoMaterialMesh();
    const Mesh rest = excludeMaterials(m, {"GLASS"});
    ASSERT_EQ(rest.parts.size(), 1U);
    EXPECT_EQ(rest.parts[0].material_index, 0U);
    EXPECT_EQ(rest.vertices.size(), 3U);
    EXPECT_TRUE(excludeMaterials(m, {"body", "glass"}).isEmpty());
    EXPECT_TRUE(extractMaterial(m, "nope").isEmpty());
    EXPECT_TRUE(filterByMaterial(m, nullptr).isEmpty());
}

TEST(MeshFilter, SharedVerticesAreKeptOnceAndBadIndicesSkipped) {
    Mesh m = makeTwoMaterialMesh();
    m.indices = {0, 1, 2, 2, 1, 99};  // second submesh reuses vertices 1,2 and has an out-of-range index
    const Mesh glass = extractMaterial(m, "Glass");
    EXPECT_EQ(glass.vertices.size(), 2U);
    EXPECT_EQ(glass.indices.size(), 2U);  // index 99 skipped
}

TEST(MeshBounds, RecomputeHandlesEmptyAndFilled) {
    Mesh m = makeTwoMaterialMesh();
    recomputeBounds(m);
    EXPECT_EQ(m.aabb_min[0], 0.0f);
    EXPECT_EQ(m.aabb_max[0], 5.0f);
    Mesh empty;
    empty.aabb_min[0] = 7.0f;
    recomputeBounds(empty);
    EXPECT_EQ(empty.aabb_min[0], 0.0f);
}

TEST(MeshSmooth, LoaderOptionSmoothsCubeOnLoad) {
    const std::string path = getTestdataPath("meshes/minimal.stl");
    AssimpLoader loader;
    AssimpLoaderOptions flat;
    AssimpLoaderOptions smooth;
    smooth.smooth_normals_max_angle_deg = 60.0f;
    Mesh a;
    Mesh b;
    ASSERT_TRUE(loader.loadFile(path, a, flat)) << loader.getLastError();
    ASSERT_TRUE(loader.loadFile(path, b, smooth)) << loader.getLastError();
    EXPECT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_TRUE(b.has_normals);
}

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
 * @brief Volumes: NRRD/MetaImage loading and export, hostile headers, tar-slice and gzip-flat archives, routing, value
 * ranges and presets.
 */

#include "test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/gzip_flat_volume_loader.h"
#include "vertexnova/io/image/mhd_loader.h"
#include "vertexnova/io/image/nrrd_loader.h"
#include "vertexnova/io/image/tar_slice_volume_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/image/volume_exporter.h"
#include "vertexnova/io/image/volume_format.h"
#include "vertexnova/io/image/volume_loader_dispatch.h"
#include "vertexnova/io/image/volume_utils.h"
#include "vertexnova/io/load_request.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::image;
using vne::io::ErrorCode;
using vne::io::LoadRequest;
using vne::io::test::getTestdataPath;
namespace fs = std::filesystem;
using vne::io::test::TempDirTest;

namespace {

constexpr float kNearEqualDefaultEpsilon = 5e-4f;

bool nearEqual(float a, float b, float eps = kNearEqualDefaultEpsilon) {
    return std::fabs(a - b) < eps;
}

void expectVolumeGeometryNear(const Volume& a, const Volume& b) {
    EXPECT_EQ(a.dims[0], b.dims[0]);
    EXPECT_EQ(a.dims[1], b.dims[1]);
    EXPECT_EQ(a.dims[2], b.dims[2]);
    EXPECT_EQ(a.pixel_type, b.pixel_type);
    EXPECT_EQ(a.components, b.components);
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(nearEqual(a.spacing[i], b.spacing[i])) << "spacing[" << i << "]";
        EXPECT_TRUE(nearEqual(a.origin[i], b.origin[i])) << "origin[" << i << "]";
    }
    for (int i = 0; i < 9; ++i) {
        EXPECT_TRUE(nearEqual(a.direction[i], b.direction[i])) << "direction[" << i << "]";
    }
    ASSERT_EQ(a.data.size(), b.data.size());
    EXPECT_EQ(0, std::memcmp(a.data.data(), b.data.data(), a.data.size()));
}

/** Per-test scratch folder, removed afterwards. */
class VolumeSafetyTest : public TempDirTest {
   protected:
    /** Standard MetaImage header: the ElementDataFile line is the last line, no blank line after it. */
    static std::string header(const std::string& dim,
                              const std::string& type,
                              const std::string& data_file,
                              const std::string& extra = "") {
        return "ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\n"
               "CompressedData = False\nTransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\n"
               "CenterOfRotation = 0 0 0\nAnatomicalOrientation = RAI\nElementSpacing = 1 1 1\n"
               "DimSize = "
               + dim + "\nElementType = " + type + "\n" + extra + "ElementDataFile = " + data_file + "\n";
    }
};

const std::string kRamp("\x0a\x0b\x0c\x0d\x0e\x0f\x10\x11", 8);

const std::string kCheckerNrrd = getTestdataPath("volumes/checkerboard/checkerboard.nrrd");
const std::string kCheckerMhd = getTestdataPath("volumes/checkerboard/checkerboard.mhd");

const std::string kTar = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar");
const std::string kTarGz = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar.gz");
const std::string kTarFrom3 = getTestdataPath("volumes/archives/slices_from3_4x4x4_u16be.tar");
const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

std::vector<std::uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

std::uint16_t u16At(const Volume& v, int x, int y, int z) {
    const std::size_t i =
        (static_cast<std::size_t>(z) * 16U + static_cast<std::size_t>(y) * 4U + static_cast<std::size_t>(x)) * 2U;
    std::uint16_t value = 0;
    std::memcpy(&value, v.data.data() + i, sizeof(value));
    return value;
}

/** Minimal ustar member: only the fields the loader reads (name, size, type) need to be right. */
void appendTarMember(std::string& tar, const std::string& name, const std::string& data) {
    std::string header(512, '\0');
    std::memcpy(header.data(), name.data(), std::min<std::size_t>(name.size(), 100U));
    char size_field[12];
    std::snprintf(size_field, sizeof(size_field), "%011o", static_cast<unsigned>(data.size()));
    std::memcpy(header.data() + 124, size_field, 12);
    header[156] = '0';
    std::memcpy(header.data() + 257, "ustar", 5);
    tar += header;
    tar += data;
    tar.append((512U - data.size() % 512U) % 512U, '\0');
}

class ArchiveTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("vneio_archive_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }

    std::string write(const std::string& name, const std::string& bytes) const {
        const std::string p = (dir_ / name).string();
        std::ofstream f(p, std::ios::binary);
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return p;
    }
    std::string write(const std::string& name, const std::vector<std::uint8_t>& bytes) const {
        return write(name, std::string(bytes.begin(), bytes.end()));
    }

    fs::path dir_;
};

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

/** A complete inline MetaImage (2x2x2 uint8) whose geometry lines are replaced by @p geometry. */
std::string mhaWithGeometry(const std::string& geometry) {
    return "ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\nCompressedData = False\n"
           + geometry + "DimSize = 2 2 2\nElementType = MET_UCHAR\nElementDataFile = LOCAL\n"
           + std::string("\x01\x02\x03\x04\x05\x06\x07\x08", 8);
}

constexpr const char* kIdentityGeometry =
    "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n";

class MetadataValidationTest : public TempDirTest {};

using vne::io::test::Rng;

constexpr VolumePixelType kAllPixelTypes[] = {VolumePixelType::eUint8,
                                              VolumePixelType::eInt8,
                                              VolumePixelType::eUint16,
                                              VolumePixelType::eInt16,
                                              VolumePixelType::eUint32,
                                              VolumePixelType::eInt32,
                                              VolumePixelType::eFloat32,
                                              VolumePixelType::eFloat64};

/** A random orthonormal basis (Gram-Schmidt in double), optionally mirrored, in the row-major layout of Volume. */
void randomDirection(Rng& rng, bool mirrored, float out[kVolumeDirectionMatrixElements]) {
    double m[3][3];
    for (auto& row : m) {
        for (double& v : row) {
            v = static_cast<double>(rng.between(-1000, 1000)) / 1000.0;
        }
    }
    auto dot = [](const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    auto normalize = [&](double* a) {
        const double len = std::sqrt(dot(a, a));
        for (int k = 0; k < 3; ++k) {
            a[k] /= len;
        }
    };
    m[0][0] += 2.0;  // keep the first row well away from zero
    normalize(m[0]);
    const double d1 = dot(m[1], m[0]);
    for (int k = 0; k < 3; ++k) {
        m[1][k] -= d1 * m[0][k];
    }
    if (dot(m[1], m[1]) < 1e-3) {
        m[1][1] += 1.0;
        const double d = dot(m[1], m[0]);
        for (int k = 0; k < 3; ++k) {
            m[1][k] -= d * m[0][k];
        }
    }
    normalize(m[1]);
    m[2][0] = m[0][1] * m[1][2] - m[0][2] * m[1][1];  // cross product keeps it right-handed
    m[2][1] = m[0][2] * m[1][0] - m[0][0] * m[1][2];
    m[2][2] = m[0][0] * m[1][1] - m[0][1] * m[1][0];
    for (int k = 0; k < 3 && mirrored; ++k) {
        m[2][k] = -m[2][k];
    }
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            out[r * 3 + c] = static_cast<float>(m[r][c]);
        }
    }
}

Volume randomVolume(Rng& rng, VolumePixelType type) {
    Volume v;
    for (int& d : v.dims) {
        d = static_cast<int>(rng.between(1, 5));
    }
    v.pixel_type = type;
    v.components = 1;
    for (int i = 0; i < 3; ++i) {
        v.spacing[i] = static_cast<float>(rng.between(1, 5000)) / 1000.0f;
        v.origin[i] = static_cast<float>(rng.between(-100000, 100000)) / 100.0f;
    }
    randomDirection(rng, rng.chance(3), v.direction);
    v.data = rng.bytes(v.byteCount());
    return v;
}

void expectSameGeometry(const Volume& want, const Volume& got, const std::string& label, bool check_direction) {
    ASSERT_EQ(got.dims[0], want.dims[0]) << label;
    ASSERT_EQ(got.dims[1], want.dims[1]) << label;
    ASSERT_EQ(got.dims[2], want.dims[2]) << label;
    ASSERT_EQ(got.pixel_type, want.pixel_type) << label;
    ASSERT_EQ(got.data, want.data) << label << ": voxel bytes differ";
    for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(got.spacing[i], want.spacing[i], 1e-5f * std::max(1.0f, want.spacing[i]))
            << label << " spacing " << i;
        EXPECT_NEAR(got.origin[i], want.origin[i], 1e-4f * std::max(1.0f, std::fabs(want.origin[i])))
            << label << " origin " << i;
    }
    if (check_direction) {
        for (int i = 0; i < 9; ++i) {
            EXPECT_NEAR(got.direction[i], want.direction[i], 2e-5f) << label << " direction " << i;
        }
    }
}

class VolumePropertyTest : public TempDirTest {};

/** Reference: what a tar-slice load must produce for the given raw slices (big-endian slices are byte-swapped). */
std::vector<std::uint8_t> expectedFromSlices(const std::vector<std::vector<std::uint8_t>>& slices,
                                             int bytes_per_voxel,
                                             bool is_big_endian) {
    std::vector<std::uint8_t> out;
    for (const auto& slice : slices) {
        for (std::size_t i = 0; i < slice.size(); i += static_cast<std::size_t>(bytes_per_voxel)) {
            for (int b = 0; b < bytes_per_voxel; ++b) {
                const int source = is_big_endian ? bytes_per_voxel - 1 - b : b;
                out.push_back(slice[i + static_cast<std::size_t>(source)]);
            }
        }
    }
    return out;
}

std::string toString(const std::vector<std::uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

/** One of several random edits that corrupt @p bytes in place. */
void mutate(Rng& rng, std::string& bytes) {
    if (bytes.empty()) {
        bytes.push_back(static_cast<char>(rng.next()));
        return;
    }
    const std::size_t pos = static_cast<std::size_t>(rng.below(bytes.size()));
    switch (rng.below(8)) {
        case 0:
            bytes[pos] =
                static_cast<char>(static_cast<unsigned char>(bytes[pos]) ^ (1U << static_cast<unsigned>(rng.below(8))));
            break;
        case 1:
            bytes[pos] = static_cast<char>(rng.next());
            break;
        case 2:
            bytes.resize(pos);
            break;
        case 3:
            bytes.erase(pos, static_cast<std::size_t>(rng.below(16)) + 1U);
            break;
        case 4:
            bytes.insert(pos, bytes.substr(pos, static_cast<std::size_t>(rng.below(24)) + 1U));
            break;
        case 5: {
            std::string junk;
            for (std::size_t i = 0, n = static_cast<std::size_t>(rng.below(8)) + 1U; i < n; ++i) {
                junk.push_back(static_cast<char>(rng.next()));
            }
            bytes.insert(pos, junk);
            break;
        }
        case 6:  // turn a digit into another digit: this is what reaches the numeric header fields
            for (std::size_t i = pos; i < bytes.size(); ++i) {
                if (bytes[i] >= '0' && bytes[i] <= '9') {
                    bytes[i] = static_cast<char>('0' + rng.below(10));
                    break;
                }
            }
            break;
        default:
            if (pos + 1U < bytes.size()) {
                std::swap(bytes[pos], bytes[pos + 1U]);
            }
            break;
    }
}

}  // namespace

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

TEST(VolumeTest, NrrdLoaderExtensionSupport) {
    NrrdLoader loader;
    EXPECT_TRUE(loader.isExtensionSupported("test.nrrd"));
    EXPECT_TRUE(loader.isExtensionSupported("x.nhdr"));
    EXPECT_FALSE(loader.isExtensionSupported("x.raw"));
    EXPECT_FALSE(loader.isExtensionSupported("x.mhd"));
}

TEST(VolumeTest, MhdLoaderExtensionSupport) {
    MhdLoader loader;
    EXPECT_TRUE(loader.isExtensionSupported("test.mhd"));
    EXPECT_TRUE(loader.isExtensionSupported("x.mha"));
    EXPECT_FALSE(loader.isExtensionSupported("x.nrrd"));
}

TEST(VolumeTest, NrrdLoaderLoadMinimalSynthetic) {
    NrrdLoader loader;
    Volume vol;

    std::string path = "test_minimal.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 3\n";
        f << "sizes: 2 2 2\n";
        f << "encoding: raw\n";
        f << "\n";
        uint8_t data[8] = {0, 1, 2, 3, 4, 5, 6, 7};
        f.write(reinterpret_cast<const char*>(data), 8);
    }

    EXPECT_TRUE(loader.load(path, vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.width(), 2);
    EXPECT_EQ(vol.height(), 2);
    EXPECT_EQ(vol.depth(), 2);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 8u);
    EXPECT_EQ(vol.data.size(), 8u);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[7], 7);

    std::filesystem::remove(path);
}

TEST(VolumeTest, NrrdLoaderGeometrySynthetic) {
    NrrdLoader loader;
    Volume vol;
    const std::string path = "test_nrrd_geometry.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 3\n";
        f << "sizes: 2 2 2\n";
        f << "space dimension: 3\n";
        f << "space origin: (1,2,3)\n";
        f << "space directions: (2,0,0) (0,3,0) (0,0,4)\n";
        f << "encoding: raw\n";
        f << "endian: little\n";
        f << "\n";
        uint8_t data[8] = {0};
        f.write(reinterpret_cast<const char*>(data), 8);
    }
    ASSERT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_TRUE(nearEqual(vol.spacing[0], 2.0f));
    EXPECT_TRUE(nearEqual(vol.spacing[1], 3.0f));
    EXPECT_TRUE(nearEqual(vol.spacing[2], 4.0f));
    EXPECT_TRUE(nearEqual(vol.origin[0], 1.0f));
    EXPECT_TRUE(nearEqual(vol.origin[1], 2.0f));
    EXPECT_TRUE(nearEqual(vol.origin[2], 3.0f));
    EXPECT_TRUE(nearEqual(vol.direction[0], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[4], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[8], 1.0f));
    EXPECT_TRUE(vol.isMetadataValid());
    std::filesystem::remove(path);
}

TEST(VolumeTest, NrrdLoaderRejectDimension4) {
    NrrdLoader loader;
    Volume vol;
    const std::string path = "test_nrrd_dim4.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 4\n";
        f << "sizes: 2 2 2 2\n";
        f << "encoding: raw\n";
        f << "\n";
        char buf[16] = {};
        f.write(buf, 16);
    }
    EXPECT_FALSE(loader.load(path, vol));
    EXPECT_FALSE(loader.getLastError().empty());
    std::filesystem::remove(path);
}

TEST(VolumeTest, NrrdLoaderLoadNonexistent) {
    NrrdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load("/nonexistent/path.nrrd", vol));
    EXPECT_TRUE(vol.isEmpty());
    EXPECT_FALSE(loader.getLastError().empty());
}

TEST(VolumeTest, NrrdLoaderLoadTestdataVolume) {
    // Use a small 1D NRRD from testdata (loader supports 1D, 2D, 3D)
    std::string path = getTestdataPath("volumes/an-hist.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    NrrdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_GT(vol.width(), 0);
    EXPECT_GT(vol.height(), 0);
    EXPECT_GT(vol.depth(), 0);
    EXPECT_GT(vol.voxelCount(), 0u);
    EXPECT_GT(vol.byteCount(), 0u);
    EXPECT_NE(vol.getData(), nullptr);
}

TEST(VolumeTest, NrrdLoaderLoadFoolNrrd) {
    // 2D NRRD from testdata (fool.nrrd), loaded as 3D with depth padded to 1
    std::string path = getTestdataPath("volumes/fool.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    NrrdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_GT(vol.width(), 0);
    EXPECT_GT(vol.height(), 0);
    EXPECT_EQ(vol.depth(), 1) << "fool.nrrd is 2D, depth should be padded to 1";
    EXPECT_GT(vol.voxelCount(), 0u);
    EXPECT_GT(vol.byteCount(), 0u);
    EXPECT_NE(vol.getData(), nullptr);
    EXPECT_EQ(vol.voxelCount(),
              static_cast<size_t>(vol.width()) * static_cast<size_t>(vol.height()) * static_cast<size_t>(vol.depth()));
    EXPECT_EQ(vol.byteCount(), vol.voxelCount() * static_cast<size_t>(bytesPerVoxel(vol.pixel_type)));
}

TEST(VolumeTest, NrrdLoaderLoadSmall3dNrrd) {
    // 3D NRRD from testdata (small3d.nrrd), Teem-style: 4x4x4 uchar raw
    std::string path = getTestdataPath("volumes/small3d.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    NrrdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 64u);
    EXPECT_EQ(vol.byteCount(), 64u);
    EXPECT_NE(vol.getData(), nullptr);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST(VolumeTest, MhdLoaderLoadSmall3dMhd) {
    // Detached MetaImage in testdata (small3d.mhd + small3d.raw), same 4x4x4 uchar ramp as small3d.nrrd
    std::string path = getTestdataPath("volumes/small3d.mhd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    MhdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 64u);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST(VolumeTest, MhdLoaderLoadSmall3dMha) {
    std::string path = getTestdataPath("volumes/small3d.mha");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    MhdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST(VolumeTest, MhdLoaderDetachedMinimal) {
    MhdLoader loader;
    const std::string base = "test_mhd_detached";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 2 2 2\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
        mh << "\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t d[8] = {10, 11, 12, 13, 14, 15, 16, 17};
        rf.write(reinterpret_cast<const char*>(d), 8);
    }
    Volume vol;
    ASSERT_TRUE(loader.load(mhd_path, vol)) << loader.getLastError();
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 10);
    EXPECT_EQ(vol.getData()[7], 17);
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST(VolumeTest, MhdLoaderMhaInline) {
    MhdLoader loader;
    const std::string path = "test_inline.mha";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "ObjectType = Image\n";
        f << "NDims = 3\n";
        f << "DimSize = 1 1 1\n";
        f << "ElementType = MET_UCHAR\n";
        f << "ElementSpacing = 1 1 1\n";
        f << "ElementDataFile = LOCAL\n";
        f << "\n";
        uint8_t v = 42;
        f.write(reinterpret_cast<const char*>(&v), 1);
    }
    Volume vol;
    ASSERT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 42);
    std::filesystem::remove(path);
}

TEST(VolumeTest, MhdLoaderMsbUshortInline) {
    MhdLoader loader;
    const std::string path = "test_msb.mha";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "ObjectType = Image\n";
        f << "NDims = 3\n";
        f << "DimSize = 1 1 1\n";
        f << "ElementType = MET_USHORT\n";
        f << "ElementSpacing = 1 1 1\n";
        f << "ElementByteOrderMSB = True\n";
        f << "ElementDataFile = LOCAL\n";
        f << "\n";
        uint8_t be[2] = {0x01, 0x02};
        f.write(reinterpret_cast<const char*>(be), 2);
    }
    Volume vol;
    ASSERT_TRUE(loader.load(path, vol)) << loader.getLastError();
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint16);
    ASSERT_GE(vol.data.size(), sizeof(uint16_t));
    uint16_t value = 0;
    std::memcpy(&value, vol.getData(), sizeof(value));
    EXPECT_EQ(value, 258u);
    std::filesystem::remove(path);
}

TEST(VolumeTest, MhdLoaderPositionTransformMatrix) {
    MhdLoader loader;
    const std::string base = "test_mhd_meta";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 2 2 2\n";
        mh << "Position = 10 20 30\n";
        mh << "TransformMatrix = 0 -1 0 1 0 0 0 0 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
        mh << "\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t z = 9;
        rf.write(reinterpret_cast<const char*>(&z), 1);
    }
    Volume vol;
    ASSERT_TRUE(loader.load(mhd_path, vol)) << loader.getLastError();
    EXPECT_TRUE(nearEqual(vol.origin[0], 10.0f));
    EXPECT_TRUE(nearEqual(vol.origin[1], 20.0f));
    EXPECT_TRUE(nearEqual(vol.origin[2], 30.0f));
    EXPECT_TRUE(nearEqual(vol.direction[0], 0.0f));
    EXPECT_TRUE(nearEqual(vol.direction[1], -1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[3], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[4], 0.0f));
    EXPECT_TRUE(nearEqual(vol.direction[8], 1.0f));
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST(VolumeTest, MhdLoaderMissingRawFile) {
    MhdLoader loader;
    const std::string mhd_path = "test_mhd_missing_raw.mhd";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = does_not_exist.raw\n";
    }
    Volume vol;
    EXPECT_FALSE(loader.load(mhd_path, vol));
    EXPECT_FALSE(loader.getLastError().empty());
    std::filesystem::remove(mhd_path);
}

TEST(VolumeTest, MhdLoaderShortRawFile) {
    MhdLoader loader;
    const std::string base = "test_mhd_short";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 2 2 2\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t one = 1;
        rf.write(reinterpret_cast<const char*>(&one), 1);
    }
    Volume vol;
    EXPECT_FALSE(loader.load(mhd_path, vol));
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST(VolumeTest, MhdLoaderInvalidElementNumberOfChannels) {
    MhdLoader loader;
    const std::string path = "test_mhd_bad_channels.mhd";
    {
        std::ofstream mh(path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementNumberOfChannels = not_an_int\n";
        mh << "ElementDataFile = LOCAL\n\n";
        mh << static_cast<char>(0);
    }
    Volume vol;
    EXPECT_FALSE(loader.load(path, vol));
    EXPECT_NE(loader.getLastError().find("ElementNumberOfChannels"), std::string::npos);
    std::filesystem::remove(path);
}

TEST(VolumeTest, MhdLoaderRejectMultiChannel) {
    MhdLoader loader;
    const std::string path = "test_mhd_channels.mhd";
    {
        std::ofstream mh(path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementNumberOfChannels = 3\n";
        mh << "ElementDataFile = unused.raw\n";
    }
    Volume vol;
    EXPECT_FALSE(loader.load(path, vol));
    EXPECT_FALSE(loader.getLastError().empty());
    std::filesystem::remove(path);
}

TEST(VolumeTest, RoundTripNrrd) {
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
    std::string err;
    ASSERT_TRUE(exportNrrd(path, src, {}, &err)) << err;

    NrrdLoader loader;
    Volume dst;
    ASSERT_TRUE(loader.load(path, dst)) << loader.getLastError();
    expectVolumeGeometryNear(src, dst);
    std::filesystem::remove(path);
}

TEST(VolumeTest, RoundTripMhd) {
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
    std::string err;
    ASSERT_TRUE(exportMhd(mhd, src, {}, &err)) << err;

    MhdLoader loader;
    Volume dst;
    ASSERT_TRUE(loader.load(mhd, dst)) << loader.getLastError();
    expectVolumeGeometryNear(src, dst);
    std::filesystem::remove(mhd);
    std::filesystem::remove(raw);
}

TEST(VolumeTest, SyntheticRamp2x2x2) {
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
    std::string err;
    ASSERT_TRUE(exportNrrd(path, src, {}, &err)) << err;
    NrrdLoader loader;
    Volume dst;
    ASSERT_TRUE(loader.load(path, dst)) << loader.getLastError();
    for (int i = 0; i < 8; ++i) {
        EXPECT_EQ(dst.data[static_cast<size_t>(i)], static_cast<uint8_t>(i)) << "voxel " << i;
    }
    EXPECT_TRUE(dst.isMetadataValid());
    std::filesystem::remove(path);
}

// Regression tests for loader safety: standard MetaImage layout, overflowing / oversized headers,
// path traversal through data-file names, and limits applied before allocation.

// ---- D1: standard MetaImage layout (no blank line after ElementDataFile) ----

TEST_F(VolumeSafetyTest, StandardInlineMhaLoads) {
    write("std.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mha"), vol)) << loader.getLastError();
    ASSERT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, StandardDetachedMhdLoads) {
    write("std.mhd", header("2 2 2", "MET_UCHAR", "std.raw"));
    write("std.raw", kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mhd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, StandardMhdWithoutTrailingNewlineLoads) {
    std::string h = header("2 2 2", "MET_UCHAR", "std.raw");
    h.pop_back();  // header file ends right after the file name
    write("std.mhd", h);
    write("std.raw", kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mhd"), vol)) << loader.getLastError();
}

TEST_F(VolumeSafetyTest, InlinePayloadStartingWithNewlinesIsNotSkipped) {
    // A payload whose first bytes are 0x0A 0x0A must not be mistaken for a blank header line.
    const std::string payload("\x0a\x0a\x63\x63\x63\x63\x63\x63", 8);
    write("nl.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + payload);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("nl.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[1], 0x0a);
    EXPECT_EQ(vol.getData()[2], 0x63);
}

TEST_F(VolumeSafetyTest, CrLfHeaderLoads) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    std::string crlf;
    for (char c : h) {
        if (c == '\n') {
            crlf += '\r';
        }
        crlf += c;
    }
    write("crlf.mha", crlf + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("crlf.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
}

TEST_F(VolumeSafetyTest, LegacyBlankLineAfterElementDataFileStillLoads) {
    // Files written by earlier vneio versions carry a blank line before the payload.
    write("legacy.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + "\n" + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("legacy.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, ExportedMhaIsStandardAndRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    ASSERT_TRUE(src.hasExactBufferSize());
    std::string err;
    ASSERT_TRUE(exportMhd(path("out.mha"), src, {}, &err)) << err;

    std::ifstream f(path("out.mha"), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto pos = bytes.find("ElementDataFile = LOCAL\n");
    ASSERT_NE(pos, std::string::npos);
    EXPECT_EQ(bytes.size() - (pos + std::string("ElementDataFile = LOCAL\n").size()), 8U)
        << "payload must follow the ElementDataFile line directly";

    MhdLoader loader;
    Volume back;
    ASSERT_TRUE(loader.load(path("out.mha"), back)) << loader.getLastError();
    EXPECT_EQ(back.data, src.data);
}

TEST_F(VolumeSafetyTest, ExportedMhdDetachedRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    std::string err;
    ASSERT_TRUE(exportMhd(path("out.mhd"), src, {}, &err)) << err;
    MhdLoader loader;
    Volume back;
    ASSERT_TRUE(loader.load(path("out.mhd"), back)) << loader.getLastError();
    EXPECT_EQ(back.data, src.data);
}

// ---- D2 / D3: declared size is checked before anything is allocated ----

TEST_F(VolumeSafetyTest, HugeDimSizeIsRejectedWithoutThrowing) {
    write("huge.mha", header("2000000000 2000000000 2000000000", "MET_DOUBLE", "LOCAL"));
    MhdLoader loader;
    Volume vol;
    bool ok = true;
    EXPECT_NO_THROW(ok = loader.load(path("huge.mha"), vol));
    EXPECT_FALSE(ok);
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(vol.data.empty());
}

TEST_F(VolumeSafetyTest, SizeProductOverflowIsRejected) {
    // 2^32 * 2^32 would wrap to 0 with unchecked 64-bit math.
    write("wrap.mha", header("2147483647 2147483647 8", "MET_DOUBLE", "LOCAL"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("wrap.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(VolumeSafetyTest, SmallFileDeclaringLargeVolumeFailsAsTruncated) {
    write("lie.mha", header("1024 1024 512", "MET_UCHAR", "LOCAL") + "x");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("lie.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U) << "no voxel buffer may be allocated for a truncated file";
}

TEST_F(VolumeSafetyTest, DetachedFileTooSmallFailsAsTruncatedBeforeAllocating) {
    write("lie.mhd", header("1024 1024 512", "MET_UCHAR", "lie.raw"));
    write("lie.raw", "x");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("lie.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U);
}

TEST_F(VolumeSafetyTest, HeaderWithoutNewlinesIsBoundedNotSlurped) {
    write("blob.mha", std::string(3 * 1024 * 1024, 'A'));  // 3 MiB, no newline anywhere
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("blob.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

// ---- D4: ElementDataFile cannot escape the folder ----

TEST_F(VolumeSafetyTest, ParentTraversalIsRejected) {
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.mhd", header("2 2 2", "MET_UCHAR", "../secret.raw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("scans/a.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

TEST_F(VolumeSafetyTest, AbsoluteDataFileIsRejected) {
    write("secret.raw", kRamp);
    write("abs.mhd", header("2 2 2", "MET_UCHAR", path("secret.raw")));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("abs.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

// ---- Other MetaImage header handling ----

TEST_F(VolumeSafetyTest, ByteOrderMsbIsCaseInsensitive) {
    const std::string payload("\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f\x10", 16);
    write("msb.mha", header("2 2 2", "MET_USHORT", "LOCAL", "ElementByteOrderMSB = true\n") + payload);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("msb.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x02);  // first uint16 was 0x0102 big-endian
    EXPECT_EQ(vol.getData()[1], 0x01);
}

TEST_F(VolumeSafetyTest, NonPositiveSpacingIsRejected) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    const auto pos = h.find("ElementSpacing = 1 1 1");
    h.replace(pos, std::string("ElementSpacing = 1 1 1").size(), "ElementSpacing = 1 0 1");
    write("sp.mha", h + kRamp);
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("sp.mha"), vol));
}

TEST_F(VolumeSafetyTest, MultiFileElementDataFileIsRefused) {
    write("list.mhd", header("2 2 2", "MET_UCHAR", "LIST"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("list.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eUnsupportedFeature);
}

// ---- NRRD: declared size and detached data file names ----

TEST_F(VolumeSafetyTest, NrrdDeclaringMoreThanTheCapIsRejectedBeforeLoading) {
    write("big.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 100000 100000 100000\nencoding: raw\n\nx");
    NrrdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("big.nrrd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(VolumeSafetyTest, NrrdDetachedDataFileTraversalIsRejected) {
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: ../secret.raw\n\n");
    NrrdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("scans/a.nhdr"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

TEST_F(VolumeSafetyTest, NrrdDetachedDataFileInsideFolderLoads) {
    write("a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: a.raw\n\n");
    write("a.raw", kRamp);
    NrrdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path("a.nhdr"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[7], 0x11);
}

// ---- Anatomical coordinate system is carried through load and export ----

TEST_F(VolumeSafetyTest, NrrdSpaceIsReadFromHeader) {
    write("lps.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: left-posterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("ras.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: right-anterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("none.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n\n" + kRamp);
    NrrdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("lps.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eLPS);
    ASSERT_TRUE(loader.load(path("ras.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eRAS);
    ASSERT_TRUE(loader.load(path("none.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eUnknown);
}

TEST_F(VolumeSafetyTest, NrrdSpaceSurvivesExportAndReload) {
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
        std::string err;
        ASSERT_TRUE(exportNrrd(out, src, {}, &err)) << err;
        NrrdLoader loader;
        Volume back;
        ASSERT_TRUE(loader.load(out, back)) << loader.getLastError();
        EXPECT_EQ(back.space, space) << anatomicalSpaceName(space);
        EXPECT_FLOAT_EQ(back.origin[0], 10.0f);
        EXPECT_EQ(back.data, src.data);
    }
}

TEST_F(VolumeSafetyTest, MhdAnatomicalOrientationIsReadAndRoundTrips) {
    write("ori.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + kRamp);  // header() writes AnatomicalOrientation = RAI
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("ori.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.anatomical_orientation, "RAI");

    std::string err;
    ASSERT_TRUE(exportMhd(path("ori_out.mha"), vol, {}, &err)) << err;
    Volume back;
    ASSERT_TRUE(loader.load(path("ori_out.mha"), back)) << loader.getLastError();
    EXPECT_EQ(back.anatomical_orientation, "RAI");
}

TEST_F(VolumeSafetyTest, MhdWithoutAnatomicalOrientationLeavesItEmpty) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    const std::string line = "AnatomicalOrientation = RAI\n";
    h.erase(h.find(line), line.size());
    write("noori.mha", h + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("noori.mha"), vol)) << loader.getLastError();
    EXPECT_TRUE(vol.anatomical_orientation.empty());
}

// ---- Real data: testdata/volumes/checkerboard (32^3 shorts, stored as gzip NRRD and as zlib-compressed MetaImage)
// ----

TEST_F(VolumeSafetyTest, CheckerboardNrrdLoads) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    NrrdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerNrrd, vol)) << loader.getLastError();
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.dims[1], 32);
    EXPECT_EQ(vol.dims[2], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[0], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(VolumeSafetyTest, CheckerboardCompressedMhdLoads) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerMhd, vol)) << loader.getLastError();
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[1], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(VolumeSafetyTest, CheckerboardNrrdAndMhdHoldTheSameVoxels) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Two independent files (different container, different compression) describe one volume.
    NrrdLoader nrrd;
    MhdLoader mhd;
    Volume a, b;
    ASSERT_TRUE(nrrd.load(kCheckerNrrd, a)) << nrrd.getLastError();
    ASSERT_TRUE(mhd.load(kCheckerMhd, b)) << mhd.getLastError();
    EXPECT_EQ(a.data, b.data);
}

TEST_F(VolumeSafetyTest, CheckerboardHasTwoValuesAndAlternatesAlongX) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerMhd, vol)) << loader.getLastError();
    auto voxel = [&](std::size_t index) {
        std::int16_t v = 0;
        std::memcpy(&v, &vol.data[index * 2], 2);
        return v;
    };
    std::set<std::int16_t> all_values;
    for (std::size_t i = 0; i < vol.data.size() / 2; ++i) {
        all_values.insert(voxel(i));
    }
    EXPECT_EQ(all_values.size(), 2U) << "a checkerboard has exactly two distinct values";

    std::set<std::int16_t> first_row;  // the 32 voxels along x at y = 0, z = 0
    for (std::size_t x = 0; x < 32; ++x) {
        first_row.insert(voxel(x));
    }
    EXPECT_EQ(first_row.size(), 2U) << "a row crosses from one square to the next";
}

TEST_F(VolumeSafetyTest, CheckerboardSurvivesExportAndReloadInBothFormats) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    NrrdLoader nrrd;
    MhdLoader mhd;
    Volume src;
    ASSERT_TRUE(nrrd.load(kCheckerNrrd, src)) << nrrd.getLastError();
    std::string err;

    ASSERT_TRUE(exportMhd(path("rt.mha"), src, {}, &err)) << err;
    Volume from_mha;
    ASSERT_TRUE(mhd.load(path("rt.mha"), from_mha)) << mhd.getLastError();
    EXPECT_EQ(from_mha.data, src.data);

    ASSERT_TRUE(exportNrrd(path("rt.nrrd"), src, {}, &err)) << err;
    Volume from_nrrd;
    ASSERT_TRUE(nrrd.load(path("rt.nrrd"), from_nrrd)) << nrrd.getLastError();
    EXPECT_EQ(from_nrrd.data, src.data);
}

TEST_F(VolumeSafetyTest, CompressedMhdWithTruncatedDataFileIsRejected) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    const std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    ASSERT_GT(packed.size(), 100U);
    write("t.mhd", header);
    write("checkerboard.zraw", packed.substr(0, packed.size() / 2));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("t.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(VolumeSafetyTest, CompressedMhdWithOversizedDataFileIsRejectedBeforeReadingIt) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // The header declares 32^3 int16 (64 KiB). A compressed stream far larger than that is not a valid payload.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    write("big.mhd", header);
    write("checkerboard.zraw", std::string(1U << 20U, 'x'));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("big.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
    EXPECT_NE(loader.getLastError().find("larger than any valid stream"), std::string::npos) << loader.getLastError();
    EXPECT_TRUE(vol.data.empty());
}

TEST_F(VolumeSafetyTest, CompressedMhdWithCorruptedDataIsRejected) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    packed[packed.size() / 2] = static_cast<char>(packed[packed.size() / 2] ^ 0xFF);
    write("c.mhd", header);
    write("checkerboard.zraw", packed);
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("c.mhd"), vol));
}

TEST_F(VolumeSafetyTest, CompressedMhdDeclaringMoreVoxelsThanItHoldsIsRejected) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Same compressed data, header claims 64^3 instead of 32^3.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header.replace(header.find("DimSize = 32 32 32"), std::string("DimSize = 32 32 32").size(), "DimSize = 64 64 64");
    write("more.mhd", header);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("more.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(VolumeSafetyTest, CompressedMhdDeclaringFewerVoxelsThanItHoldsIsRejected) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Header claims 16^3: the stream would keep going past the declared size, which must not be written anywhere.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header.replace(header.find("DimSize = 32 32 32"), std::string("DimSize = 32 32 32").size(), "DimSize = 16 16 16");
    write("less.mhd", header);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("less.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

TEST_F(VolumeSafetyTest, LargeCompressedVolumeWithEmptyDataFileFailsWithoutAllocating) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Like testdata/volumes/sphere: a 512x512x275 volume whose data file is empty (72 MB would be needed).
    write("sphere.mhd",
          "NDims = 3\nDimSize = 512 512 275\nElementSpacing = 0.5 0.5 0.5\nElementByteOrderMSB = False\n"
          "ElementType = MET_UCHAR\nCompressedData = True\nElementDataFile = sphere.zraw\n");
    write("sphere.zraw", "");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("sphere.mhd"), vol));
    EXPECT_EQ(vol.data.capacity(), 0U);
}

// ---- Tar slices: real data ----

TEST(TarSliceVolume, LoadsTarWithBigEndianSwapAndSliceOrder) {
    TarSliceVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kTar, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[1], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint16);
    ASSERT_EQ(v.data.size(), 4U * 4U * 4U * 2U);
    EXPECT_EQ(u16At(v, 0, 0, 0), 0);
    EXPECT_EQ(u16At(v, 3, 2, 1), 100 + 8 + 3);
    EXPECT_EQ(u16At(v, 3, 3, 3), 300 + 12 + 3);
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eOk);
}

TEST(TarSliceVolume, TarGzMatchesTar) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    TarSliceVolumeLoader loader;
    Volume plain;
    Volume gz;
    ASSERT_TRUE(loader.load(kTar, plain)) << loader.getLastError();
    ASSERT_TRUE(loader.load(kTarGz, gz)) << loader.getLastError();
    EXPECT_EQ(plain.data, gz.data);
}

TEST(TarSliceVolume, DetectsFirstSliceNumber) {
    // Slices are numbered s3..s6; the default layout used to assume they start at 1.
    TarSliceVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kTarFrom3, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(u16At(v, 1, 0, 0), 1);
    EXPECT_EQ(u16At(v, 0, 0, 3), 300);
}

TEST(TarSliceVolume, MissingFileReportsNotFound) {
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(getTestdataPath("volumes/archives/does_not_exist.tar"), v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound);
    EXPECT_TRUE(v.data.empty());
}

// ---- Tar slices: hostile inputs ----

TEST_F(ArchiveTest, TarWithHugeSliceNumberGapIsRefusedQuickly) {
    // Two real members and one numbered two billion: auto-detect used to take depth = 2e9 and allocate it.
    std::string tar;
    appendTarMember(tar, "s1", std::string(1, '\x01'));
    appendTarMember(tar, "s2", std::string(1, '\x02'));
    appendTarMember(tar, "s2000000000", std::string(1, '\x03'));
    tar.append(1024, '\0');
    const std::string p = write("gap.tar", tar);

    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_NE(loader.getLastErrorCode(), ErrorCode::eOutOfMemory);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(ArchiveTest, TarLayoutDeeperThanMemberCountIsRefusedBeforeAllocation) {
    std::string tar;
    appendTarMember(tar, "s1", std::string(1, '\x01'));
    tar.append(1024, '\0');
    const std::string p = write("short.tar", tar);

    TarSliceVolumeLayout layout;
    layout.width = 1;
    layout.height = 1;
    layout.depth = 2000000000;  // 2 GB of uint8 slices: under the 4 GiB cap, but only one member exists
    layout.member_prefix = "s";
    layout.pixel_type = VolumePixelType::eUint8;
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(ArchiveTest, TarLayoutOverflowIsRefused) {
    TarSliceVolumeLayout layout;
    layout.width = INT_MAX;
    layout.height = INT_MAX;
    layout.depth = 4;
    layout.member_prefix = "slices/s";
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(kTar, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(ArchiveTest, TarMemberRunningPastEndIsCorrupt) {
    std::string tar;
    appendTarMember(tar, "s1", std::string(600, '\x01'));
    tar.resize(512 + 100);  // cut inside the member's data
    const std::string p = write("cut.tar", tar);
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

// ---- Gzip flat: real data ----

TEST(GzipFlatVolume, LoadsFlatGrid) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    GzipFlatVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kFlat, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint8);
    ASSERT_EQ(v.data.size(), 64U);
    for (std::size_t i = 0; i < v.data.size(); ++i) {
        EXPECT_EQ(v.data[i], static_cast<std::uint8_t>(i));
    }
}

// ---- Gzip flat: hostile inputs ----

TEST_F(ArchiveTest, GzipFlatHugeFileNameDimensionsAreRefused) {
    // 2^21 x 2^21 x 2^22 bytes = 2^64: the unchecked product used to wrap to 0 and "load" an empty volume.
    const std::string p = write("v_2097152x2097152x4194304_uint8.bin-gz", readAll(kFlat));
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(v.data.empty());
}

TEST(GzipFlatVolume, BombIsRefusedWithoutInflatingIt) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Declares 64 bytes, inflates to 1 MiB.
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(kBomb, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

TEST_F(ArchiveTest, GzipFlatMissingTrailerIsTruncated) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::vector<std::uint8_t> bytes = readAll(kFlat);
    ASSERT_GT(bytes.size(), 8U);
    bytes.resize(bytes.size() - 8U);  // drop CRC32 + ISIZE
    const std::string p = write("cut_4x4x4_uint8.bin-gz", bytes);
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST(GzipFlatVolume, MissingFileReportsNotFound) {
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(getTestdataPath("volumes/archives/missing_4x4x4_uint8.bin-gz"), v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound);
}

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

class ExportRoundTripTest : public TempDirTest {};

TEST_F(ExportRoundTripTest, SpacingAndOriginSurviveExportExactlyInBothFormats) {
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

    std::string err;
    const std::string mha = (dir_ / "rt.mha").string();
    ASSERT_TRUE(exportMhd(mha, v, {}, &err)) << err;
    Volume from_mha;
    MhdLoader mhd;
    ASSERT_TRUE(mhd.load(mha, from_mha)) << mhd.getLastError();

    const std::string nrrd = (dir_ / "rt.nrrd").string();
    ASSERT_TRUE(exportNrrd(nrrd, v, {}, &err)) << err;
    Volume from_nrrd;
    NrrdLoader nl;
    ASSERT_TRUE(nl.load(nrrd, from_nrrd)) << nl.getLastError();

    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(from_mha.spacing[i], v.spacing[i]) << "mha spacing " << i;
        EXPECT_EQ(from_mha.origin[i], v.origin[i]) << "mha origin " << i;
        EXPECT_NEAR(from_nrrd.spacing[i], v.spacing[i], 1e-6f) << "nrrd spacing " << i;
    }
}

// ---- Specific error codes through VolumeLoader (every route) ----

TEST(VolumeLoaderErrors, MissingFileIsNotFoundOnEveryRoute) {
    for (const char* name : {"missing.nrrd",
                             "missing.mhd",
                             "missing.mha",
                             "missing.tar",
                             "missing.tar.gz",
                             "missing_4x4x4_uint8.bin-gz"}) {
        VolumeLoader loader;
        Volume v;
        EXPECT_FALSE(loader.load(getTestdataPath(std::string("volumes/") + name), v)) << name;
        EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound) << name << ": " << loader.getLastError();
    }
}

TEST(VolumeLoaderErrors, UnknownExtensionIsUnsupportedFormat) {
    VolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load("volume.xyz", v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eUnsupportedFormat);
    EXPECT_FALSE(loader.load("", v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidArgument);
}

TEST(VolumeLoaderErrors, SuccessResetsTheCode) {
    VolumeLoader loader;
    Volume v;
    ASSERT_FALSE(loader.load("volume.xyz", v));
    ASSERT_TRUE(loader.load(getTestdataPath("volumes/small3d.nrrd"), v)) << loader.getLastError();
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eOk);
}

TEST(Concurrency, ParallelNrrdLoadsAreIndependent) {
    const std::string path = getTestdataPath("volumes/small3d.nrrd");
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < 20; ++i) {
                NrrdLoader loader;
                Volume v;
                if (!loader.load(path, v) || v.data.empty()) {
                    ++failures;
                }
                // A failing load must report its own error, never another thread's.
                NrrdLoader bad;
                Volume none;
                if (bad.load(path + ".missing", none) || bad.getLastErrorCode() != ErrorCode::eFileNotFound) {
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

// ---- Volume value range and windowing ----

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

class ArchiveVariantTest : public TempDirTest {
   protected:
    std::string touch(const std::string& name) const { return write(name, std::string("x")); }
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

// ---- Metadata validation: every loader must reject geometry it cannot use ----

TEST_F(MetadataValidationTest, ReferenceFileLoadsAndIsValid) {
    MhdLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(write("ok.mha", mhaWithGeometry(kIdentityGeometry)), v)) << loader.getLastError();
    EXPECT_TRUE(v.isMetadataValid());
}

TEST_F(MetadataValidationTest, MetaImageRejectsUnusableGeometry) {
    struct Case {
        const char* what;
        std::string geometry;
    };
    const std::vector<Case> cases = {
        {"zero spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 0 1 1\n"},
        {"negative spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 -1 1\n"},
        {"NaN spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 nan 1\n"},
        {"infinite spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = inf 1 1\n"},
        {"NaN offset", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = nan 0 0\nElementSpacing = 1 1 1\n"},
        {"infinite offset", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 inf 0\nElementSpacing = 1 1 1\n"},
        {"zero direction", "TransformMatrix = 0 0 0 0 0 0 0 0 0\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
        {"singular direction", "TransformMatrix = 1 0 0 1 0 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
        {"NaN direction", "TransformMatrix = 1 0 0 0 nan 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
    };
    for (const Case& c : cases) {
        MhdLoader loader;
        Volume v;
        EXPECT_FALSE(loader.load(write("bad.mha", mhaWithGeometry(c.geometry)), v)) << c.what << " was accepted";
        EXPECT_NE(loader.getLastErrorCode(), ErrorCode::eOk) << c.what;
        EXPECT_TRUE(v.data.empty()) << c.what << ": a failed load must not return voxels";
    }
}

TEST_F(MetadataValidationTest, MetaImageAcceptsScaledAndMirroredDirections) {
    // Rows that are not unit length are normalised (the scale belongs in the spacing), and a mirrored (negative
    // determinant) basis is legitimate: flipping an axis is how many scanners store data.
    for (const char* geometry :
         {"TransformMatrix = 2 0 0 0 2 0 0 0 2\nOffset = 0 0 0\nElementSpacing = 1 1 1\n",
          "TransformMatrix = 1 0 0 0 1 0 0 0 -1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n",
          "TransformMatrix = 0 1 0 1 0 0 0 0 1\nOffset = 5 -3 2.5\nElementSpacing = 0.5 0.5 3\n"}) {
        MhdLoader loader;
        Volume v;
        ASSERT_TRUE(loader.load(write("odd.mha", mhaWithGeometry(geometry)), v)) << geometry << loader.getLastError();
        EXPECT_TRUE(v.isMetadataValid()) << geometry;
    }
}

TEST(MetadataValidation, TarAndFlatLayoutsRejectBadSpacingFromTheCaller) {
    for (const float bad :
         {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        TarSliceVolumeLayout tar;
        tar.member_prefix = "s";
        tar.member_subdirectory = "slices/";
        tar.width = 4;
        tar.height = 4;
        tar.depth = 4;
        tar.spacing[1] = bad;
        TarSliceVolumeLoader tar_loader;
        Volume v;
        EXPECT_FALSE(tar_loader.load(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), tar, v)) << bad;
        EXPECT_TRUE(v.data.empty());

        FlatVolumeLayout flat;
        flat.width = 4;
        flat.height = 4;
        flat.depth = 4;
        flat.spacing[2] = bad;
        GzipFlatVolumeLoader flat_loader;
        Volume w;
        EXPECT_FALSE(flat_loader.load(getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz"), flat, w)) << bad;
        EXPECT_TRUE(w.data.empty());
    }
}

TEST_F(MetadataValidationTest, NrrdRejectsNonFiniteOrDegenerateGeometry) {
    auto nrrd = [](const std::string& geometry) {
        return "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: right-anterior-superior\n"
               + geometry + "\n" + std::string("\x01\x02\x03\x04\x05\x06\x07\x08", 8);
    };
    const std::vector<std::pair<const char*, std::string>> bad = {
        {"zero direction vector", "space directions: (0,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"singular directions", "space directions: (1,0,0) (1,0,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"NaN origin", "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (nan,0,0)\n"},
        {"NaN direction", "space directions: (1,0,0) (0,nan,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"infinite direction", "space directions: (1,0,0) (0,inf,0) (0,0,1)\nspace origin: (0,0,0)\n"},
    };
    for (const auto& [what, geometry] : bad) {
        NrrdLoader loader;
        Volume v;
        EXPECT_FALSE(loader.load(write("bad.nrrd", nrrd(geometry)), v)) << what << " was accepted";
        EXPECT_NE(loader.getLastErrorCode(), ErrorCode::eOk) << what;
        EXPECT_TRUE(v.data.empty()) << what;
    }
    NrrdLoader loader;
    Volume v;
    ASSERT_TRUE(
        loader.load(write("ok.nrrd", nrrd("space directions: (2,0,0) (0,3,0) (0,0,4)\nspace origin: (1,2,3)\n")), v))
        << loader.getLastError();
    EXPECT_TRUE(v.isMetadataValid());
    EXPECT_EQ(v.spacing[0], 2.0f);
    EXPECT_EQ(v.spacing[1], 3.0f);
    EXPECT_EQ(v.spacing[2], 4.0f);
    EXPECT_EQ(v.origin[2], 3.0f);
}

// ---- Property tests: round trips, differential loading and mutation fuzzing (deterministic seeds) ----

TEST_F(VolumePropertyTest, EveryPixelTypeAndExportModeRoundTripsRandomGeometry) {
    Rng rng(0x5EED);
    int cases = 0;
    for (const VolumePixelType type : kAllPixelTypes) {
        for (int round = 0; round < 6; ++round) {
            const Volume want = randomVolume(rng, type);
            ASSERT_TRUE(want.isMetadataValid());
            const std::string label =
                std::string("type ") + std::to_string(static_cast<int>(type)) + " round " + std::to_string(round);
            std::string error;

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
            ASSERT_TRUE(exportNrrd(modes[0].file, want, {}, &error)) << label << ": " << error;
            ASSERT_TRUE(exportNrrd(modes[1].file, want, detached, &error)) << label << ": " << error;
            ASSERT_TRUE(exportMhd(modes[2].file, want, {}, &error)) << label << ": " << error;
            MhdExportOptions inline_options;
            inline_options.inline_data = true;
            ASSERT_TRUE(exportMhd(modes[3].file, want, inline_options, &error)) << label << ": " << error;

            for (const Mode& mode : modes) {
                Volume got;
                bool loaded = false;
                std::string why;
                if (mode.is_nrrd) {
                    NrrdLoader loader;
                    loaded = loader.load(mode.file, got);
                    why = loader.getLastError();
                } else {
                    MhdLoader loader;
                    loaded = loader.load(mode.file, got);
                    why = loader.getLastError();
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

TEST_F(VolumePropertyTest, ExportedFilesLoadThroughTheDispatcherToo) {
    Rng rng(0xD15);
    VolumeLoader loader;
    for (int i = 0; i < 20; ++i) {
        const Volume want = randomVolume(rng, kAllPixelTypes[rng.below(8)]);
        std::string error;
        const std::string nrrd = path("d" + std::to_string(i) + ".nrrd");
        ASSERT_TRUE(exportNrrd(nrrd, want, {}, &error)) << error;
        Volume got;
        ASSERT_TRUE(loader.load(nrrd, got)) << loader.getLastError();
        expectSameGeometry(want, got, "dispatch " + std::to_string(i), true);
    }
}

TEST_F(VolumePropertyTest, TarSliceLoadingMatchesAnIndependentConstruction) {
    Rng rng(0x7A12);
    const VolumePixelType types[] = {VolumePixelType::eUint8,
                                     VolumePixelType::eInt16,
                                     VolumePixelType::eUint16,
                                     VolumePixelType::eInt32,
                                     VolumePixelType::eUint32,
                                     VolumePixelType::eFloat32};
    for (int round = 0; round < 60; ++round) {
        TarSliceVolumeLayout layout;
        layout.pixel_type = types[rng.below(6)];
        layout.big_endian = rng.chance(2);
        layout.width = static_cast<int>(rng.between(1, 7));
        layout.height = static_cast<int>(rng.between(1, 7));
        layout.depth = static_cast<int>(rng.between(1, 6));
        layout.first_slice_index = static_cast<int>(rng.between(0, 9));
        layout.member_prefix = rng.chance(2) ? "s" : "CThead.";
        layout.member_subdirectory = rng.chance(2) ? "" : "slices/";
        layout.spacing[2] = static_cast<float>(rng.between(1, 40)) / 10.0f;
        const int bpv = bytesPerVoxel(layout.pixel_type);
        const std::size_t slice_bytes = static_cast<std::size_t>(layout.width) * static_cast<std::size_t>(layout.height)
                                        * static_cast<std::size_t>(bpv);
        std::vector<std::vector<std::uint8_t>> slices;
        for (int z = 0; z < layout.depth; ++z) {
            slices.push_back(rng.bytes(slice_bytes));
        }
        // Members in a shuffled order, plus unrelated members that must be ignored.
        std::vector<int> order(static_cast<std::size_t>(layout.depth));
        for (int z = 0; z < layout.depth; ++z) {
            order[static_cast<std::size_t>(z)] = z;
        }
        for (std::size_t i = order.size(); i > 1; --i) {
            std::swap(order[i - 1], order[static_cast<std::size_t>(rng.below(i))]);
        }
        std::string tar;
        appendTarMember(tar, "README", "not a slice");
        for (const int z : order) {
            appendTarMember(
                tar,
                layout.member_subdirectory + layout.member_prefix + std::to_string(layout.first_slice_index + z),
                std::string(slices[static_cast<std::size_t>(z)].begin(), slices[static_cast<std::size_t>(z)].end()));
        }
        tar.append(1024, '\0');
        const std::string plain = write("t.tar", tar);
        const std::vector<std::uint8_t> tar_bytes(tar.begin(), tar.end());
        const std::string zipped = write("t.tar.gz", vne::io::test::gzipStored(tar_bytes));

        const std::vector<std::uint8_t> want = expectedFromSlices(slices, bpv, layout.big_endian);
        for (const std::string& file : {plain, zipped}) {
            if (file == zipped && !vne::io::compression::gzipSupported()) {
                continue;
            }
            TarSliceVolumeLoader loader;
            Volume got;
            ASSERT_TRUE(loader.load(file, layout, got))
                << "round " << round << " " << file << ": " << loader.getLastError();
            ASSERT_EQ(got.dims[0], layout.width) << round;
            ASSERT_EQ(got.dims[2], layout.depth) << round;
            ASSERT_EQ(got.data, want) << "round " << round << " " << file << " voxel order or byte order is wrong";
            ASSERT_EQ(got.spacing[2], layout.spacing[2]);
        }
    }
}

TEST_F(VolumePropertyTest, GzipFlatLoadingMatchesAnIndependentConstruction) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Rng rng(0xF1A7);
    struct TypeName {
        VolumePixelType type;
        const char* name;
    };
    const TypeName types[] = {{VolumePixelType::eUint8, "uint8"},
                              {VolumePixelType::eUint16, "uint16"},
                              {VolumePixelType::eFloat32, "float32"}};
    for (int round = 0; round < 40; ++round) {
        const TypeName type = types[rng.below(3)];
        const int w = static_cast<int>(rng.between(1, 9)), h = static_cast<int>(rng.between(1, 9)),
                  d = static_cast<int>(rng.between(1, 9));
        const std::vector<std::uint8_t> raw =
            rng.bytes(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(d)
                      * static_cast<std::size_t>(bytesPerVoxel(type.type)));
        const std::string file = write(
            "v_" + std::to_string(w) + "x" + std::to_string(h) + "x" + std::to_string(d) + "_" + type.name + ".bin-gz",
            vne::io::test::gzipStored(raw));
        GzipFlatVolumeLoader loader;
        Volume got;
        ASSERT_TRUE(loader.load(file, got)) << "round " << round << ": " << loader.getLastError();
        ASSERT_EQ(got.dims[0], w);
        ASSERT_EQ(got.dims[1], h);
        ASSERT_EQ(got.dims[2], d);
        ASSERT_EQ(got.pixel_type, type.type);
        ASSERT_EQ(got.data, raw) << "round " << round;
    }
}

TEST_F(VolumePropertyTest, MutatedFilesEitherLoadAsAValidVolumeOrFailCleanly) {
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
    std::string error;
    ASSERT_TRUE(exportMhd(path("seed.mha"), small, MhdExportOptions{true, {}}, &error)) << error;
    ASSERT_TRUE(exportNrrd(path("seed.nrrd"), small, {}, &error)) << error;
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
                                     {"t.tar.gz", toString(vne::io::test::gzipStored(tar_bytes))},
                                     {"v_2x2x2_uint8.bin-gz", toString(vne::io::test::gzipStored(flat))}};
    VolumeLoader loader;
    int loaded = 0;
    int refused = 0;
    for (const Seed& seed : seeds) {
        for (int i = 0; i < 1500; ++i) {
            std::string bytes = seed.bytes;
            for (std::uint64_t edits = 1U + rng.below(3U); edits > 0U; --edits) {
                mutate(rng, bytes);
            }
            const std::string file = write(seed.name, bytes);
            Volume v;
            const bool is_ok = loader.load(file, v);
            if (is_ok) {
                ++loaded;
                std::string reason;
                ASSERT_TRUE(v.isMetadataValid(&reason))
                    << seed.name << " #" << i << " loaded an unusable volume: " << reason;
                ASSERT_GT(v.dims[0], 0);
                ASSERT_EQ(v.data.size(), v.byteCount()) << seed.name << " #" << i;
                ASSERT_LE(v.data.size(), vne::io::kMaxVolumeBytes);
                ASSERT_EQ(loader.getLastErrorCode(), ErrorCode::eOk) << seed.name << " #" << i;
            } else {
                ++refused;
                ASSERT_TRUE(v.data.empty()) << seed.name << " #" << i << " returned voxels from a failed load";
                ASSERT_NE(loader.getLastErrorCode(), ErrorCode::eOk) << seed.name << " #" << i;
                ASSERT_FALSE(loader.getLastError().empty()) << seed.name << " #" << i;
            }
        }
    }
    EXPECT_GT(loaded, 500)
        << "the mutations should leave plenty of loadable files too (e.g. changes inside voxel data)";
    EXPECT_GT(refused, 1500);
}

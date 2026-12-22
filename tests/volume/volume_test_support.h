#pragma once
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
 * @file volume_test_support.h
 * @brief Fixture paths, volume builders and byte-level helpers shared by the volume tests.
 */

#include "test_support.h"

#include "vertexnova/io/volume/volume.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace vne::io::test {

using vne::io::volume::kVolumeDirectionMatrixElements;
using vne::io::volume::Volume;
using vne::io::volume::VolumePixelType;

/** Standard MetaImage header: the ElementDataFile line is the last line, no blank line after it. */
inline std::string metaImageHeader(const std::string& dim,
                                   const std::string& type,
                                   const std::string& data_file,
                                   const std::string& extra = "") {
    return "ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\n"
           "CompressedData = False\nTransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\n"
           "CenterOfRotation = 0 0 0\nAnatomicalOrientation = RAI\nElementSpacing = 1 1 1\n"
           "DimSize = "
           + dim + "\nElementType = " + type + "\n" + extra + "ElementDataFile = " + data_file + "\n";
}

inline constexpr float kNearEqualDefaultEpsilon = 5e-4f;

inline bool nearEqual(float a, float b, float eps = kNearEqualDefaultEpsilon) {
    return std::fabs(a - b) < eps;
}

inline void expectVolumeGeometryNear(const Volume& a, const Volume& b) {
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

inline const std::string kRamp("\x0a\x0b\x0c\x0d\x0e\x0f\x10\x11", 8);

inline const std::string kCheckerNrrd = getTestdataPath("volumes/checkerboard/checkerboard.nrrd");
inline const std::string kCheckerMhd = getTestdataPath("volumes/checkerboard/checkerboard.mhd");

inline const std::string kTar = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar");
inline const std::string kTarGz = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar.gz");
inline const std::string kTarFrom3 = getTestdataPath("volumes/archives/slices_from3_4x4x4_u16be.tar");
inline const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
inline const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

inline std::vector<std::uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

inline std::uint16_t u16At(const Volume& v, int x, int y, int z) {
    const std::size_t i =
        (static_cast<std::size_t>(z) * 16U + static_cast<std::size_t>(y) * 4U + static_cast<std::size_t>(x)) * 2U;
    std::uint16_t value = 0;
    std::memcpy(&value, v.data.data() + i, sizeof(value));
    return value;
}

/** Minimal ustar member: only the fields the loader reads (name, size, type) need to be right. */
inline void appendTarMember(std::string& tar, const std::string& name, const std::string& data) {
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

inline Volume createVolume(VolumePixelType type, std::size_t voxels, const void* bytes, std::size_t byte_count) {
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
inline std::string inlineMhaWithGeometry(const std::string& geometry) {
    return "ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\nCompressedData = False\n"
           + geometry + "DimSize = 2 2 2\nElementType = MET_UCHAR\nElementDataFile = LOCAL\n"
           + std::string("\x01\x02\x03\x04\x05\x06\x07\x08", 8);
}

inline constexpr const char* kIdentityGeometry =
    "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n";

inline constexpr VolumePixelType kAllPixelTypes[] = {VolumePixelType::eUint8,
                                                     VolumePixelType::eInt8,
                                                     VolumePixelType::eUint16,
                                                     VolumePixelType::eInt16,
                                                     VolumePixelType::eUint32,
                                                     VolumePixelType::eInt32,
                                                     VolumePixelType::eFloat32,
                                                     VolumePixelType::eFloat64};

/** A random orthonormal basis (Gram-Schmidt in double), optionally mirrored, in the row-major layout of Volume. */
inline void fillRandomDirection(Rng& rng, bool mirrored, float out[kVolumeDirectionMatrixElements]) {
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

inline Volume createRandomVolume(Rng& rng, VolumePixelType type) {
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
    fillRandomDirection(rng, rng.chance(3), v.direction);
    v.data = rng.bytes(v.byteCount());
    return v;
}

inline void expectSameGeometry(const Volume& want, const Volume& got, const std::string& label, bool check_direction) {
    ASSERT_EQ(got.dims[0], want.dims[0]) << label;
    ASSERT_EQ(got.dims[1], want.dims[1]) << label;
    ASSERT_EQ(got.dims[2], want.dims[2]) << label;
    ASSERT_EQ(got.pixel_type, want.pixel_type) << label;
    ASSERT_EQ(got.data, want.data) << label << ": voxel bytes differ";
    for (int i = 0; i < 3; ++i) {
        // Relative tolerances: text headers round-trip floats to about six significant digits.
        const float spacing_tolerance = 1e-5f * std::max(1.0f, want.spacing[i]);
        const float origin_tolerance = 1e-4f * std::max(1.0f, std::fabs(want.origin[i]));
        EXPECT_NEAR(got.spacing[i], want.spacing[i], spacing_tolerance) << label << " spacing " << i;
        EXPECT_NEAR(got.origin[i], want.origin[i], origin_tolerance) << label << " origin " << i;
    }
    if (check_direction) {
        for (int i = 0; i < 9; ++i) {
            EXPECT_NEAR(got.direction[i], want.direction[i], 2e-5f) << label << " direction " << i;
        }
    }
}

/** Reference: what a tar-slice load must produce for the given raw slices (big-endian slices are byte-swapped). */
inline std::vector<std::uint8_t> expectedFromSlices(const std::vector<std::vector<std::uint8_t>>& slices,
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

inline std::string bytesToString(const std::vector<std::uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

/** One of several random edits that corrupt @p bytes in place. */
inline void mutateBytes(Rng& rng, std::string& bytes) {
    if (bytes.empty()) {
        bytes.push_back(static_cast<char>(rng.next()));
        return;
    }
    const std::size_t pos = rng.below(bytes.size());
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
            bytes.erase(pos, rng.below(std::size_t{16}) + 1U);
            break;
        case 4:
            bytes.insert(pos, bytes.substr(pos, rng.below(std::size_t{24}) + 1U));
            break;
        case 5: {
            std::string junk;
            for (std::size_t i = 0, n = rng.below(std::size_t{8}) + 1U; i < n; ++i) {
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

}  // namespace vne::io::test

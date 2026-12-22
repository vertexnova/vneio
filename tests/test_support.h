#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file test_support.h
 * @brief Shared test helpers: paths to testdata and the output folder, and TempDirTest, a fixture that gives each
 *        test its own empty temporary directory.
 *
 * tests/CMakeLists.txt defines VNEIO_TESTDATA_DIR and VNEIO_TEST_OUTPUT_DIR (absolute paths) for the test executable.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "vertexnova/io/common/status.h"

namespace vne::io::test {

/** @brief Success, or a failure that carries the Status text, for `ASSERT_TRUE(succeeded(exportNrrd(...)))`. */
[[nodiscard]] inline ::testing::AssertionResult succeeded(const vne::io::Status& status) {
    if (status.ok()) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << status.toString();
}

/**
 * @brief Moves the value of a loader result into @p out and reports success or the failure reason.
 *
 * Lets a test write `ASSERT_TRUE(loadInto(loadNrrd(path), volume));` and see "[NrrdLoader] ... (path) [ParseError]" in
 * the failure output. On failure @p out is left default-constructed by the loader. Pass @p status to also keep the
 * Status for assertions on the error code or message.
 */
template<typename T>
[[nodiscard]] ::testing::AssertionResult loadInto(vne::io::Result<T> result,
                                                  T& out,
                                                  vne::io::Status* status = nullptr) {
    out = std::move(result.value);
    if (status != nullptr) {
        *status = result.status;
    }
    if (result.ok()) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << result.status.toString();
}

/** @brief Absolute path of the repository's testdata/ folder. */
[[nodiscard]] inline std::string testdataRoot() {
    return VNEIO_TESTDATA_DIR;
}

/** @brief Writable folder for files a test creates (under the build tree). */
[[nodiscard]] inline std::string testOutputDir() {
    return VNEIO_TEST_OUTPUT_DIR;
}

/**
 * @brief testdataRoot() + "/" + @p subpath, with leading slashes in @p subpath ignored.
 *        Example: getTestdataPath("meshes/minimal.stl").
 */
[[nodiscard]] inline std::string getTestdataPath(const std::string& subpath) {
    std::string p = subpath;
    while (!p.empty() && (p.front() == '/' || p.front() == '\\')) {
        p.erase(0, 1);
    }
    std::string root = testdataRoot();
    if (p.empty()) {
        return root;
    }
    if (root.back() != '/' && root.back() != '\\') {
        root += '/';
    }
    return root + p;
}

/** @brief Fixture with an empty per-test directory (dir_) that is removed afterwards. */
class TempDirTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        // The per-process id keeps parallel test processes (ctest -j, several build trees) out of each other's way.
        static const std::string run_id = std::to_string(std::random_device{}());
        dir_ = std::filesystem::temp_directory_path()
               / (std::string("vneio_") + run_id + "_" + info->test_suite_name() + "_" + info->name());
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
    }
    void TearDown() override { std::filesystem::remove_all(dir_); }

    /** @return Absolute path of @p name inside the temp directory (the file need not exist). */
    [[nodiscard]] std::string path(const std::string& name) const { return (dir_ / name).string(); }

    /** @brief Writes @p bytes to @p name inside the temp directory and returns its path. */
    std::string write(const std::string& name, const std::string& bytes) const {
        const std::string p = path(name);
        std::ofstream f(p, std::ios::binary);
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return p;
    }
    std::string write(const std::string& name, const std::vector<std::uint8_t>& bytes) const {
        return write(name, std::string(bytes.begin(), bytes.end()));
    }

    std::filesystem::path dir_;
};

/**
 * @brief Small deterministic random generator (splitmix64) for property and mutation tests.
 *
 * The standard distributions are implementation-defined, so tests that must see the same cases on every compiler
 * and platform use this instead. The same seed always produces the same sequence.
 */
class Rng {
   public:
    explicit Rng(std::uint64_t seed)
        : state_(seed) {}

    [[nodiscard]] std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31U);
    }
    /** @return A value in [0, bound) (0 when bound is 0). The result has the same type as @p bound. */
    template<typename T>
    [[nodiscard]] T below(T bound) {
        static_assert(std::is_integral_v<T>, "below() needs an integer bound");
        if (bound <= T{0}) {
            return T{0};
        }
        std::uint64_t limit = 0;
        if constexpr (std::is_unsigned_v<T> && sizeof(T) >= sizeof(std::uint64_t)) {
            limit = bound;
        } else {
            limit = static_cast<std::uint64_t>(bound);
        }
        const std::uint64_t value = next() % limit;
        if constexpr (std::is_same_v<T, std::uint64_t>) {
            return value;
        } else {
            return static_cast<T>(value);
        }
    }
    /** @return A value in [lo, hi]. */
    [[nodiscard]] std::int64_t between(std::int64_t lo, std::int64_t hi) {
        return lo + static_cast<std::int64_t>(below(static_cast<std::uint64_t>(hi - lo) + 1U));
    }
    [[nodiscard]] bool chance(std::uint64_t one_in) { return below(one_in) == 0U; }
    [[nodiscard]] std::vector<std::uint8_t> bytes(std::size_t count) {
        std::vector<std::uint8_t> out(count);
        for (auto& b : out) {
            b = static_cast<std::uint8_t>(next());
        }
        return out;
    }

   private:
    std::uint64_t state_;
};

/** @brief CRC-32 (IEEE) of @p data, as stored in a gzip trailer. */
[[nodiscard]] inline std::uint32_t crc32Of(const std::vector<std::uint8_t>& data) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::uint8_t byte : data) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

/**
 * @brief A valid gzip stream holding @p data in "stored" (uncompressed) deflate blocks.
 *
 * Lets tests build compressed inputs without a compressor, so they work in builds that have no zlib to write with.
 */
[[nodiscard]] inline std::vector<std::uint8_t> gzipStored(const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> out = {0x1F, 0x8B, 0x08, 0x00, 0, 0, 0, 0, 0x00, 0xFF};
    std::size_t pos = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535U, data.size() - pos);
        const bool is_last = pos + n == data.size();
        out.push_back(is_last ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(n & 0xFFU));
        out.push_back(static_cast<std::uint8_t>(n >> 8U));
        out.push_back(static_cast<std::uint8_t>(~n & 0xFFU));
        out.push_back(static_cast<std::uint8_t>((~n >> 8U) & 0xFFU));
        out.insert(out.end(),
                   data.begin() + static_cast<std::ptrdiff_t>(pos),
                   data.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
    } while (pos < data.size());
    const std::uint32_t crc = crc32Of(data);
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(crc >> (8 * i)));
    }
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(data.size()) >> (8 * i)));
    }
    return out;
}

/** @brief Full 128-bit product of two 64-bit values, written portably (no compiler extensions). */
inline void mulFull(std::uint64_t a, std::uint64_t b, std::uint64_t& hi, std::uint64_t& lo) {
    const std::uint64_t a_lo = a & 0xFFFFFFFFULL, a_hi = a >> 32U, b_lo = b & 0xFFFFFFFFULL, b_hi = b >> 32U;
    const std::uint64_t p0 = a_lo * b_lo, p1 = a_lo * b_hi, p2 = a_hi * b_lo, p3 = a_hi * b_hi;
    const std::uint64_t carry = ((p0 >> 32U) + (p1 & 0xFFFFFFFFULL) + (p2 & 0xFFFFFFFFULL)) >> 32U;
    lo = a * b;
    hi = p3 + (p1 >> 32U) + (p2 >> 32U) + carry;
}

}  // namespace vne::io::test

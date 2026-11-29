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

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace vne::io::test {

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
        dir_ = std::filesystem::temp_directory_path()
               / (std::string("vneio_") + info->test_suite_name() + "_" + info->name());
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

}  // namespace vne::io::test

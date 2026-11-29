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
 * @file test_paths.h
 * @brief Test-only helpers for locating files under testdata/ and the writable test output folder.
 *
 * tests/CMakeLists.txt defines VNEIO_TESTDATA_DIR and VNEIO_TEST_OUTPUT_DIR (absolute paths) for the test
 * executable. This used to be the public header vertexnova/io/utils/path_utils.h, whose implementation was
 * never part of any library.
 */

#include <string>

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

}  // namespace vne::io::test

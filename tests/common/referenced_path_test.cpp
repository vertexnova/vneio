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
 * @file referenced_path_test.cpp
 * @brief Tests for resolveReferencedPath (sidecar file names must stay beside the source file).
 */

#include "vertexnova/io/common/referenced_path.h"

#include <filesystem>
#include <string>

#include <gtest/gtest.h>

using vne::io::ErrorCode;
using vne::io::resolveReferencedPath;
namespace fs = std::filesystem;

TEST(ReferencedPath, SiblingFile) {
    const auto r = resolveReferencedPath("data/scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/scan.raw"));
}

TEST(ReferencedPath, FileInSubfolder) {
    const auto r = resolveReferencedPath("data/scan.mhd", "raw/scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/raw/scan.raw"));
}

TEST(ReferencedPath, SourceWithoutFolder) {
    const auto r = resolveReferencedPath("scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value).filename(), fs::path("scan.raw"));
}

TEST(ReferencedPath, RefusesParentFolder) {
    for (const char* name : {"../secret.raw", "a/../../secret.raw", "../../../../../etc/hosts", "a/../b.raw"}) {
        const auto r = resolveReferencedPath("data/scan.mhd", name);
        EXPECT_FALSE(r.ok()) << name;
        EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid) << name;
    }
}

TEST(ReferencedPath, RefusesAbsolutePath) {
    const auto r = resolveReferencedPath("data/scan.mhd", "/etc/hosts");
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid);
}

TEST(ReferencedPath, RefusesEmptyAndNul) {
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", "").ok());
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", std::string("a\0b", 3)).ok());
}

TEST(ReferencedPath, DotsInsideNamesAreFine) {
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "scan..v2.raw").ok());
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "./scan.raw").ok());
}

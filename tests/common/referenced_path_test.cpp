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
 * @brief resolveReferencedPath(): files named inside a header may only point next to or below it.
 */

#include "test_support.h"
#include "vertexnova/io/common/referenced_path.h"
#include "vertexnova/io/common/status.h"

#include <cstdint>
#include <filesystem>
#include <string>

#include <gtest/gtest.h>

using vne::io::ErrorCode;
using vne::io::resolveReferencedPath;
namespace fs = std::filesystem;

TEST(ReferencedPathTest, SiblingFile) {
    const auto r = resolveReferencedPath("data/scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/scan.raw"));
}

TEST(ReferencedPathTest, FileInSubfolder) {
    const auto r = resolveReferencedPath("data/scan.mhd", "raw/scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/raw/scan.raw"));
}

TEST(ReferencedPathTest, SourceWithoutFolder) {
    const auto r = resolveReferencedPath("scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value).filename(), fs::path("scan.raw"));
}

TEST(ReferencedPathTest, RefusesParentFolder) {
    for (const char* name : {"../secret.raw", "a/../../secret.raw", "../../../../../etc/hosts", "a/../b.raw"}) {
        const auto r = resolveReferencedPath("data/scan.mhd", name);
        EXPECT_FALSE(r.ok()) << name;
        EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid) << name;
    }
}

TEST(ReferencedPathTest, RefusesAbsolutePath) {
    const auto r = resolveReferencedPath("data/scan.mhd", "/etc/hosts");
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid);
}

TEST(ReferencedPathTest, RefusesEmptyAndNul) {
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", "").ok());
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", std::string("a\0b", 3)).ok());
}

TEST(ReferencedPathTest, DotsInsideNamesAreFine) {
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "scan..v2.raw").ok());
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "./scan.raw").ok());
}

// ---- Compression ----

TEST(ReferencedPathTest, AcceptsExactlyThePlainRelativeNames) {
    vne::io::test::Rng rng(0x9A7);
    const char alphabet[] = {'a', 'b', '.', '/', '.'};
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string name;
        const std::size_t length = rng.below(std::size_t{9});
        for (std::size_t k = 0; k < length; ++k) {
            name.push_back(alphabet[rng.below(sizeof alphabet)]);
        }
        // Reference rule: non-empty, not absolute, and no ".." component.
        bool expect_ok = !name.empty() && name.front() != '/';
        std::size_t start = 0;
        while (expect_ok && start <= name.size()) {
            const std::size_t end = name.find('/', start);
            const std::string part = name.substr(start, end == std::string::npos ? std::string::npos : end - start);
            expect_ok = part != "..";
            start = end == std::string::npos ? name.size() + 1U : end + 1U;
        }
        const auto r = vne::io::resolveReferencedPath("dir/sub/file.mhd", name);
        ASSERT_EQ(r.ok(), expect_ok) << "name '" << name << "'";
        if (r.ok()) {
            ++accepted;
            // Whatever is accepted stays inside the source file's folder.
            const std::filesystem::path normal = std::filesystem::path(r.value).lexically_normal();
            const std::string text = normal.generic_string();
            ASSERT_EQ(text.rfind("dir/sub/", 0), 0U) << "name '" << name << "' escaped to " << text;
        }
    }
    EXPECT_GT(accepted, 500) << "the generator should produce plenty of acceptable names";
    EXPECT_FALSE(vne::io::resolveReferencedPath("a/b.mhd", std::string("x\0y", 3)).ok());
}

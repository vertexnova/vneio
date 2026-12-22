/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file paths_test.cpp
 * @brief Path and ASCII helpers: extensions, suffix checks, joining, archive fallback.
 */

#include "test_support.h"

#include "vertexnova/io/common/paths.h"

#include <string>

#include <gtest/gtest.h>

using namespace vne::io;
using vne::io::test::TempDirTest;

TEST(Paths, ToLowerIsAsciiOnly) {
    EXPECT_EQ(toLower("MiXeD.PNG"), "mixed.png");
    EXPECT_EQ(toLower(""), "");
}

TEST(Paths, ExtensionLower) {
    EXPECT_EQ(extensionLower("a/b/c.PNG"), ".png");
    EXPECT_EQ(extensionLower("vol.nrrd"), ".nrrd");
    EXPECT_EQ(extensionLower("archive.tar.gz"), ".gz");
    EXPECT_EQ(extensionLower("noext"), "");
    EXPECT_EQ(extensionLower(""), "");
}

TEST(Paths, DotInDirectoryIsNotAnExtension) {
    EXPECT_EQ(extensionLower("dir.v2/file"), "");
    EXPECT_EQ(extensionLower("dir.v2\\file"), "");
    EXPECT_EQ(extensionLower("dir.v2/file.obj"), ".obj");
}

TEST(Paths, EndsWithIgnoreCase) {
    EXPECT_TRUE(endsWithIgnoreCase("CThead.TAR.GZ", ".tar.gz"));
    EXPECT_TRUE(endsWithIgnoreCase("x.bin-gz", ".BIN-GZ"));
    EXPECT_FALSE(endsWithIgnoreCase("x.tar", ".tar.gz"));
    EXPECT_FALSE(endsWithIgnoreCase("", ".tar"));
    EXPECT_TRUE(endsWithIgnoreCase("abc", ""));
}

TEST(Paths, JoinPathAddsExactlyOneSeparator) {
    EXPECT_EQ(joinPath("root", "a/b.txt"), "root/a/b.txt");
    EXPECT_EQ(joinPath("root/", "a/b.txt"), "root/a/b.txt");
    EXPECT_EQ(joinPath("root\\", "a.txt"), "root\\a.txt");
}

TEST(Paths, JoinPathHandlesEmptyParts) {
    EXPECT_EQ(joinPath("", "a.txt"), "a.txt");
    EXPECT_EQ(joinPath("root", ""), "root");
    EXPECT_EQ(joinPath("", ""), "");
}

TEST(Paths, JoinPathKeepsAbsoluteRelative) {
    EXPECT_EQ(joinPath("root", "/abs/file"), "/abs/file");
    EXPECT_EQ(joinPath("root", "C:/abs/file"), "C:/abs/file");
}

class ResolveArchiveTest : public TempDirTest {};

TEST_F(ResolveArchiveTest, ReturnsGivenPathWhenItExists) {
    const std::string gz = write("a.tar.gz", "x");
    write("a.tar", "y");
    EXPECT_EQ(resolveArchive(gz), gz);
}

TEST_F(ResolveArchiveTest, FallsBackFromTarGzToTar) {
    const std::string tar = write("a.tar", "y");
    EXPECT_EQ(resolveArchive(path("a.tar.gz")), tar);
}

TEST_F(ResolveArchiveTest, FallsBackFromTarToTarGz) {
    const std::string gz = write("a.tar.gz", "x");
    EXPECT_EQ(resolveArchive(path("a.tar")), gz);
}

TEST_F(ResolveArchiveTest, ReturnsOriginalWhenNothingExists) {
    EXPECT_EQ(resolveArchive(path("none.tar.gz")), path("none.tar.gz"));
    EXPECT_EQ(resolveArchive(path("none.bin")), path("none.bin"));
}

TEST_F(ResolveArchiveTest, DirectoryIsNotAnArchive) {
    // A directory with the archive's name must not be picked over a real sibling file.
    std::filesystem::create_directories(path("d.tar.gz"));
    const std::string tar = write("d.tar", "y");
    EXPECT_EQ(resolveArchive(path("d.tar.gz")), tar);
}

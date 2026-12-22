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
 * @brief Path and ASCII helpers: extensions, suffix checks, joining.
 */

#include "vertexnova/io/common/paths.h"

#include <string>

#include <gtest/gtest.h>

using namespace vne::io;

TEST(PathsTest, ToLowerIsAsciiOnly) {
    EXPECT_EQ(toLower("MiXeD.PNG"), "mixed.png");
    EXPECT_EQ(toLower(""), "");
}

TEST(PathsTest, ExtensionLower) {
    EXPECT_EQ(extensionLower("a/b/c.PNG"), ".png");
    EXPECT_EQ(extensionLower("vol.nrrd"), ".nrrd");
    EXPECT_EQ(extensionLower("archive.tar.gz"), ".gz");
    EXPECT_EQ(extensionLower("noext"), "");
    EXPECT_EQ(extensionLower(""), "");
}

TEST(PathsTest, DotInDirectoryIsNotAnExtension) {
    EXPECT_EQ(extensionLower("dir.v2/file"), "");
    EXPECT_EQ(extensionLower("dir.v2\\file"), "");
    EXPECT_EQ(extensionLower("dir.v2/file.obj"), ".obj");
}

TEST(PathsTest, EndsWithIgnoreCase) {
    EXPECT_TRUE(endsWithIgnoreCase("CThead.TAR.GZ", ".tar.gz"));
    EXPECT_TRUE(endsWithIgnoreCase("x.bin-gz", ".BIN-GZ"));
    EXPECT_FALSE(endsWithIgnoreCase("x.tar", ".tar.gz"));
    EXPECT_FALSE(endsWithIgnoreCase("", ".tar"));
    EXPECT_TRUE(endsWithIgnoreCase("abc", ""));
}

TEST(PathsTest, JoinPathAddsExactlyOneSeparator) {
    EXPECT_EQ(joinPath("root", "a/b.txt"), "root/a/b.txt");
    EXPECT_EQ(joinPath("root/", "a/b.txt"), "root/a/b.txt");
    EXPECT_EQ(joinPath("root\\", "a.txt"), "root\\a.txt");
}

TEST(PathsTest, JoinPathHandlesEmptyParts) {
    EXPECT_EQ(joinPath("", "a.txt"), "a.txt");
    EXPECT_EQ(joinPath("root", ""), "root");
    EXPECT_EQ(joinPath("", ""), "");
}

TEST(PathsTest, JoinPathKeepsAbsoluteRelative) {
    EXPECT_EQ(joinPath("root", "/abs/file"), "/abs/file");
    EXPECT_EQ(joinPath("root", "C:/abs/file"), "C:/abs/file");
}

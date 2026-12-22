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
 * @file tar_reader_test.cpp
 * @brief vne::io::archive::TarReader: member listing, lookups, member data and malformed archives.
 */

#include "test_support.h"
#include "vertexnova/io/archive/tar_reader.h"
#include "vertexnova/io/common/status.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using vne::io::ErrorCode;
using vne::io::archive::TarEntry;
using vne::io::archive::TarReader;
using vne::io::test::getTestdataPath;

namespace {

std::vector<std::uint8_t> readFileBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

/** One member with only the fields TarReader reads (name, size, type); the data is padded to 512 bytes. */
void appendMember(std::vector<std::uint8_t>& tar, const std::string& name, const std::string& data, char type = '0') {
    std::vector<std::uint8_t> header(512, 0U);
    std::memcpy(header.data(), name.data(), std::min<std::size_t>(name.size(), 100U));
    char size_field[12];
    std::snprintf(size_field, sizeof(size_field), "%011o", static_cast<unsigned>(data.size()));
    std::memcpy(header.data() + 124, size_field, 12);
    header[156] = static_cast<std::uint8_t>(type);
    std::memcpy(header.data() + 257, "ustar", 5);
    tar.insert(tar.end(), header.begin(), header.end());
    tar.insert(tar.end(), data.begin(), data.end());
    tar.insert(tar.end(), (512U - data.size() % 512U) % 512U, 0U);
}

void appendEnd(std::vector<std::uint8_t>& tar) {
    tar.insert(tar.end(), 1024U, 0U);
}

std::string entryText(const TarReader& reader, const TarEntry& entry) {
    const auto bytes = reader.entryBytes(entry);
    return {bytes.begin(), bytes.end()};
}

}  // namespace

TEST(TarReaderTest, ListsTheSliceFixture) {
    const auto tar = TarReader::fromBytes(readFileBytes(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar")));
    ASSERT_TRUE(tar.ok()) << tar.status.message;
    const std::vector<TarEntry>& entries = tar.value.entries();
    ASSERT_EQ(entries.size(), 4U);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        EXPECT_EQ(entries[i].name, "slices/s" + std::to_string(i + 1U));
        EXPECT_EQ(entries[i].size, 32U);
        EXPECT_EQ(tar.value.entryBytes(entries[i]).size(), 32U);
    }
    ASSERT_NE(tar.value.find("slices/s3"), nullptr);
    EXPECT_EQ(tar.value.find("slices/s3"), &entries[2]);
    EXPECT_EQ(tar.value.find("s3"), nullptr);
}

TEST(TarReaderTest, GivesEachMembersData) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "a.txt", "hello");
    appendMember(tar, "dir/b.bin", std::string(700, 'x'));  // spans two blocks
    appendMember(tar, "empty", "");
    appendEnd(tar);
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    ASSERT_EQ(reader.value.entries().size(), 3U);
    EXPECT_EQ(entryText(reader.value, *reader.value.find("a.txt")), "hello");
    EXPECT_EQ(entryText(reader.value, *reader.value.find("dir/b.bin")), std::string(700, 'x'));
    const TarEntry* empty = reader.value.find("empty");
    ASSERT_NE(empty, nullptr);
    EXPECT_EQ(empty->size, 0U);
    EXPECT_TRUE(reader.value.entryBytes(*empty).empty());
}

TEST(TarReaderTest, ListsOnlyRegularFiles) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "dir/", "", '5');
    appendMember(tar, "link", "", '2');
    appendMember(tar, "old_style", "data", '\0');
    appendMember(tar, "regular", "data", '0');
    appendEnd(tar);
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    ASSERT_EQ(reader.value.entries().size(), 2U);
    EXPECT_EQ(reader.value.entries()[0].name, "old_style");
    EXPECT_EQ(reader.value.entries()[1].name, "regular");
    EXPECT_EQ(reader.value.find("dir/"), nullptr);
    EXPECT_EQ(reader.value.find("link"), nullptr);
}

TEST(TarReaderTest, ARepeatedNameIsListedTwiceAndFindsTheLast) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "a", "first");
    appendMember(tar, "b", "other");
    appendMember(tar, "a", "second");
    appendEnd(tar);
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    EXPECT_EQ(reader.value.entries().size(), 3U);
    ASSERT_NE(reader.value.find("a"), nullptr);
    EXPECT_EQ(entryText(reader.value, *reader.value.find("a")), "second");
}

TEST(TarReaderTest, AZeroBlockOrAShortTailEndsTheArchive) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "kept", "1");
    appendEnd(tar);
    appendMember(tar, "after_end", "2");
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    ASSERT_EQ(reader.value.entries().size(), 1U);
    EXPECT_EQ(reader.value.entries()[0].name, "kept");

    std::vector<std::uint8_t> no_end;
    appendMember(no_end, "only", "1");
    no_end.insert(no_end.end(), 100U, 0xFFU);  // less than a block: not a header
    const auto short_tail = TarReader::fromBytes(no_end);
    ASSERT_TRUE(short_tail.ok()) << short_tail.status.message;
    EXPECT_EQ(short_tail.value.entries().size(), 1U);
}

TEST(TarReaderTest, EmptyInputHasNoEntries) {
    const auto reader = TarReader::fromBytes({});
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    EXPECT_TRUE(reader.value.entries().empty());
}

TEST(TarReaderTest, TheLastMembersPaddingMayBeCutOff) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "a", "abc");
    tar.resize(512U + 3U);  // header and data, no padding, no end blocks
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    ASSERT_NE(reader.value.find("a"), nullptr);
    EXPECT_EQ(entryText(reader.value, *reader.value.find("a")), "abc");
}

TEST(TarReaderTest, AMemberPastTheEndIsCorrupt) {
    std::vector<std::uint8_t> tar;
    appendMember(tar, "a", std::string(600, 'x'));
    tar.resize(512U + 100U);  // the header says 600 bytes; 100 remain
    const auto reader = TarReader::fromBytes(tar);
    EXPECT_FALSE(reader.ok());
    EXPECT_EQ(reader.status.code, ErrorCode::eDataCorrupt);
    EXPECT_TRUE(reader.value.entries().empty());
}

TEST(TarReaderTest, AnyMemberTypePastTheEndIsCorrupt) {
    // The size of a skipped member (here a directory) is still checked, as it decides where the next header is.
    std::vector<std::uint8_t> tar;
    appendMember(tar, "dir/", std::string(600, 'x'), '5');
    tar.resize(512U + 100U);
    EXPECT_EQ(TarReader::fromBytes(tar).status.code, ErrorCode::eDataCorrupt);
}

TEST(TarReaderTest, ReadsASpacePaddedSizeField) {
    // Old tar writers end the octal size with a space instead of a NUL.
    std::vector<std::uint8_t> tar;
    appendMember(tar, "a", "hello");
    std::memcpy(tar.data() + 124, "00000000005 ", 12);
    appendEnd(tar);
    const auto reader = TarReader::fromBytes(tar);
    ASSERT_TRUE(reader.ok()) << reader.status.message;
    ASSERT_NE(reader.value.find("a"), nullptr);
    EXPECT_EQ(entryText(reader.value, *reader.value.find("a")), "hello");
}

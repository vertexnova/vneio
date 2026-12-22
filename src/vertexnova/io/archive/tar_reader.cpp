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
 * @file tar_reader.cpp
 * @brief TarReader: indexes the regular files of an in-memory tar archive.
 */

#include "vertexnova/io/archive/tar_reader.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr std::size_t kTarBlock = 512U;
constexpr std::size_t kTarNameLen = 100U;
constexpr std::size_t kTarSizeOffset = 124U;
constexpr std::size_t kTarSizeLen = 12U;
constexpr std::size_t kTarTypeOffset = 156U;

/** Parses a NUL- or space-terminated octal header field; an empty or non-numeric field reads as 0. */
[[nodiscard]] std::uint64_t parseOctalField(const char* field, const std::size_t len) {
    std::string s(field, len);
    const auto end = s.find('\0');
    if (end != std::string::npos) {
        s.resize(end);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) {
        s.pop_back();
    }
    if (s.empty()) {
        return 0;
    }
    char* endptr = nullptr;
    const unsigned long long v = std::strtoull(s.c_str(), &endptr, 8);
    if (endptr == s.c_str()) {
        return 0;
    }
    return static_cast<std::uint64_t>(v);
}

[[nodiscard]] bool isZeroBlock(const std::uint8_t* block) {
    return std::all_of(block, block + kTarBlock, [](const std::uint8_t b) { return b == 0U; });
}

}  // namespace

namespace vne::io::archive {

Result<TarReader> TarReader::fromBytes(std::vector<std::uint8_t> bytes) {
    TarReader reader;
    reader.bytes_ = std::move(bytes);
    const std::uint8_t* const data = reader.bytes_.data();
    const std::size_t size = reader.bytes_.size();

    std::size_t offset = 0;
    while (offset + kTarBlock <= size) {
        const std::uint8_t* hdr = data + offset;
        if (isZeroBlock(hdr)) {
            break;
        }

        char name[kTarNameLen + 1U];
        std::memcpy(name, hdr, kTarNameLen);
        name[kTarNameLen] = '\0';

        const char typeflag = static_cast<char>(hdr[kTarTypeOffset]);
        const std::uint64_t file_size =
            parseOctalField(reinterpret_cast<const char*>(hdr + kTarSizeOffset), kTarSizeLen);
        offset += kTarBlock;

        const std::size_t remaining = size - offset;
        const std::uint64_t data_blocks = (file_size + kTarBlock - 1U) / kTarBlock;
        if (file_size > static_cast<std::uint64_t>(remaining) || data_blocks > remaining / kTarBlock + 1U) {
            return Result<TarReader>::failure(Status::create(ErrorCode::eDataCorrupt,
                                                             "tar member runs past the end of the archive",
                                                             {},
                                                             "TarReader"));
        }
        // The last member's padding may be cut off; its data is complete (checked above).
        const std::uint64_t data_bytes = std::min<std::uint64_t>(data_blocks * kTarBlock, remaining);

        if (typeflag == '0' || typeflag == '\0') {
            reader.last_by_name_[name] = reader.entries_.size();
            reader.entries_.push_back(TarEntry{name, offset, file_size});
        }
        offset += static_cast<std::size_t>(data_bytes);  // data_bytes <= remaining, a size_t
    }
    return Result<TarReader>::success(std::move(reader));
}

const TarEntry* TarReader::find(const std::string_view name) const {
    const auto it = last_by_name_.find(std::string(name));
    return it == last_by_name_.end() ? nullptr : &entries_[it->second];
}

std::span<const std::uint8_t> TarReader::entryBytes(const TarEntry& entry) const noexcept {
    return {bytes_.data() + entry.data_offset, static_cast<std::size_t>(entry.size)};
}

}  // namespace vne::io::archive

#pragma once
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
 * @file tar_reader.h
 * @brief TarReader: lists the regular files of a tar archive held in memory and gives access to their bytes.
 *
 * Internal to vneio (not installed): today only the volume readers use it. VNEIO_API exports it from a shared build
 * so the tests can call it.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vne::io::archive {

/** @brief One regular file in a tar archive. */
struct TarEntry {
    std::string name;               //!< Member name from the 100-byte header field, for example "slices/s12".
    std::uint64_t data_offset = 0;  //!< Where the member's data starts in the archive bytes.
    std::uint64_t size = 0;         //!< Size of the member's data in bytes.
};

/**
 * @brief An indexed tar archive in memory.
 *
 * Reads the classic tar header: the member name comes from the 100-byte name field (the USTAR prefix field is not
 * used yet), and the size from the octal size field. Only regular files (type '0' or NUL) are listed; directories,
 * links and other types are skipped. A block of zeros, or fewer than 512 bytes left, ends the archive. A member
 * whose data runs past the end of the bytes makes the whole archive eDataCorrupt.
 *
 * The archive is read whole into memory. Whether it must be gunzipped first is the caller's choice.
 */
class VNEIO_API TarReader {
   public:
    /** @brief An empty archive with no entries. */
    TarReader() = default;

    /** @brief Index @p bytes, a whole tar archive. The reader keeps the bytes. */
    [[nodiscard]] static Result<TarReader> fromBytes(std::vector<std::uint8_t> bytes);

    /** @brief Every regular file in archive order. A name stored twice is listed twice. */
    [[nodiscard]] const std::vector<TarEntry>& entries() const noexcept { return entries_; }

    /**
     * @brief The regular file named @p name, or nullptr.
     *
     * When the archive stores the name more than once, this is the last one, as tar extraction would leave it.
     */
    [[nodiscard]] const TarEntry* find(std::string_view name) const;

    /** @brief The data of @p entry, which must come from this reader's entries(). */
    [[nodiscard]] std::span<const std::uint8_t> entryBytes(const TarEntry& entry) const noexcept;

   private:
    std::vector<std::uint8_t> bytes_;
    std::vector<TarEntry> entries_;
    std::unordered_map<std::string, std::size_t> last_by_name_;
};

}  // namespace vne::io::archive

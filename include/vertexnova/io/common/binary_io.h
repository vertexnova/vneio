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

#include "vertexnova/io/common/status.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

namespace vne {
namespace io {
namespace binaryio {

/** Default upper bound for a text header read by readHeaderThroughKey: 1 MiB. */
inline constexpr std::size_t kDefaultMaxHeaderBytes = 1U << 20U;

/**
 * @file binary_io.h
 * @brief Small IO helpers: read/write full buffers, read header until blank line, byte swap.
 */

/**
 * @brief Read entire file into a byte vector.
 * @param path File path.
 * @param out Output vector (cleared and filled).
 * @return Status (eOk on success).
 */
[[nodiscard]] inline Status readFile(const std::string& path, std::vector<uint8_t>& out) {
    out.clear();
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::error_code ec;
        const bool does_exist = std::filesystem::exists(path, ec);
        if (!does_exist && !ec) {
            return Status::create(ErrorCode::eFileNotFound, "File not found", path, "BinaryIO");
        }
        return Status::create(ErrorCode::eFileOpenFailed, "Cannot open file", path, "BinaryIO");
    }
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    if (size < 0) {
        return Status::create(ErrorCode::eFileReadFailed, "Failed to determine file size", path, "BinaryIO");
    }
    // On 32-bit targets (wasm32) both size_t and std::streamsize are narrower than std::streamoff: refuse files
    // that do not fit instead of silently truncating the size.
    if (static_cast<unsigned long long>(size) > static_cast<unsigned long long>(std::numeric_limits<size_t>::max())
        || size > std::numeric_limits<std::streamsize>::max()) {
        return Status::create(ErrorCode::eDataCorrupt, "File too large for this platform", path, "BinaryIO");
    }
    const auto byte_count = static_cast<std::streamsize>(size);
    f.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(byte_count));
    if (!out.empty()) {
        f.read(reinterpret_cast<char*>(out.data()), byte_count);
        const std::streamsize n = f.gcount();
        if (n != byte_count) {
            out.clear();
            if (f.bad()) {
                return Status::create(ErrorCode::eFileReadFailed, "Failed to read file", path, "BinaryIO");
            }
            return Status::create(ErrorCode::eDataTruncated,
                                  "Short read (" + std::to_string(static_cast<unsigned long long>(n)) + " of "
                                      + std::to_string(static_cast<unsigned long long>(size)) + " bytes)",
                                  path,
                                  "BinaryIO");
        }
    }
    return Status::okStatus();
}

/**
 * @brief Write a buffer to a file.
 * @param path File path.
 * @param data Pointer to data (may be nullptr only if size is 0).
 * @param size Number of bytes to write.
 * @return Status (eOk on success).
 */
[[nodiscard]] inline Status writeFile(const std::string& path, const void* data, size_t size) {
    if (size > 0 && data == nullptr) {
        return Status::create(ErrorCode::eInvalidArgument, "writeFile: data is null", path, "BinaryIO");
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        return Status::create(ErrorCode::eFileOpenFailed, "Cannot open file for writing", path, "BinaryIO");
    }
    if (size > 0) {
        f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!f) {
            return Status::create(ErrorCode::eFileWriteFailed, "Failed to write file", path, "BinaryIO");
        }
    }
    return Status::okStatus();
}

/**
 * @brief Read a text header terminated by the first blank line.
 * @param f Open input stream (positioned at start of header).
 * @param header_text Output: all header bytes up to and including the blank line.
 * @param data_offset Output: absolute offset in file where the binary payload starts.
 * @return Status (eOk when blank line found, eDataTruncated if EOF before blank line).
 *
 * Trailing @c '\\r' is stripped from each line so CRLF-encoded headers recognize a blank line
 * (otherwise @c std::getline yields @c "\\r" and the binary offset is wrong on Windows).
 */
[[nodiscard]] inline Status readHeaderUntilBlankLine(std::ifstream& f,
                                                     std::string& header_text,
                                                     std::streamoff& data_offset) {
    header_text.clear();
    data_offset = 0;
    if (!f) {
        return Status::create(ErrorCode::eFileReadFailed, "readHeaderUntilBlankLine: invalid stream", {}, "BinaryIO");
    }
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        header_text += line;
        header_text += "\n";
        if (line.empty()) {
            data_offset = f.tellg();
            if (data_offset < 0) {
                data_offset = 0;
            }
            return Status::okStatus();
        }
    }
    return Status::create(ErrorCode::eDataTruncated, "Header not terminated with blank line", {}, "BinaryIO");
}

/**
 * @brief Reads a text header line by line, stopping right after the line whose key equals @p stop_key
 *        (case-insensitive, key = text before '='), or after a blank line, whichever comes first.
 *
 * MetaImage headers end with the `ElementDataFile` line: for an inline `.mha` the binary payload starts
 * on the very next byte, with no blank separator line. The header is read byte by byte with a hard
 * limit, so a binary file with no newlines cannot be pulled into memory as one huge "line".
 *
 * @param f Open binary stream positioned at the start of the file.
 * @param header_text Receives the header lines (CR removed, each ending in '\n').
 * @param data_offset Receives the byte offset of the first byte after the terminating line.
 * @param stop_key Key that ends the header (for example "ElementDataFile").
 * @param max_header_bytes Maximum header size; eDataCorrupt if exceeded.
 * @return Status::ok on success; eDataTruncated if neither the key nor a blank line was found.
 */
[[nodiscard]] inline Status readHeaderThroughKey(std::ifstream& f,
                                                 std::string& header_text,
                                                 std::streamoff& data_offset,
                                                 const std::string& stop_key,
                                                 std::size_t max_header_bytes = kDefaultMaxHeaderBytes) {
    header_text.clear();
    data_offset = 0;
    if (!f) {
        return Status::create(ErrorCode::eFileReadFailed, "readHeaderThroughKey: invalid stream", {}, "BinaryIO");
    }
    auto lower = [](std::string v) {
        for (char& c : v) {
            c = static_cast<char>((c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c);
        }
        return v;
    };
    auto trimmed = [](const std::string& v) {
        const auto b = v.find_first_not_of(" \t");
        if (b == std::string::npos) {
            return std::string();
        }
        return v.substr(b, v.find_last_not_of(" \t") - b + 1);
    };
    const std::string wanted = lower(stop_key);

    std::string line;
    std::streamoff consumed = 0;
    char c = 0;
    bool eof = false;
    while (!eof) {
        line.clear();
        bool got_newline = false;
        while (f.get(c)) {
            ++consumed;
            if (c == '\n') {
                got_newline = true;
                break;
            }
            line.push_back(c);
            if (static_cast<std::size_t>(consumed) > max_header_bytes) {
                return Status::create(ErrorCode::eDataCorrupt, "Header exceeds size limit", {}, "BinaryIO");
            }
        }
        if (!got_newline) {
            eof = true;
        }
        while (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() && !got_newline) {
            break;  // end of file, nothing pending
        }
        header_text += line;
        header_text += "\n";
        const std::size_t eq = line.find('=');
        const bool is_stop_line = eq != std::string::npos && lower(trimmed(line.substr(0, eq))) == wanted;
        if (is_stop_line || line.empty()) {
            data_offset = consumed;
            return Status::okStatus();
        }
    }
    return Status::create(ErrorCode::eDataTruncated,
                          "Header not terminated (no " + stop_key + " line)",
                          {},
                          "BinaryIO");
}

/**
 * @brief Byte-swap a single element in place (e.g. for big-endian data).
 * @param bytes Pointer to element bytes.
 * @param elem_size Element size in bytes (e.g. 2 for uint16).
 */
inline void byteSwapInPlace(uint8_t* bytes, int elem_size) {
    for (int j = 0; j < elem_size / 2; ++j) {
        const int k = elem_size - 1 - j;
        std::swap(bytes[j], bytes[k]);
    }
}

/**
 * @brief Byte-swap all elements in a buffer in place.
 * @param buf Buffer of contiguous elements.
 * @param elem_size Size of each element in bytes.
 */
inline void byteSwapBufferInPlace(std::vector<uint8_t>& buf, int elem_size) {
    if (elem_size <= 1) {
        return;
    }
    const size_t n = buf.size() / static_cast<size_t>(elem_size);
    for (size_t i = 0; i < n; ++i) {
        byteSwapInPlace(buf.data() + i * static_cast<size_t>(elem_size), elem_size);
    }
}

}  // namespace binaryio
}  // namespace io
}  // namespace vne

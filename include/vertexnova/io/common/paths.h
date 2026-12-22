#pragma once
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
 * @file paths.h
 * @brief Small path and ASCII string helpers shared by the loaders and by applications that locate assets.
 *
 * Header-only and dependency-free. Paths are treated as plain strings: no normalisation, no symlink
 * resolution. Both '/' and '\\' count as directory separators.
 */

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>

namespace vne::io {

/** @brief ASCII lower-case copy of @p s. */
[[nodiscard]] inline std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

/** @brief Lower-case file extension of @p path including the dot (".png"), or empty when there is none. */
[[nodiscard]] inline std::string extensionLower(const std::string& path) {
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) {
        return {};
    }
    // A dot inside a directory name is not an extension.
    const std::size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos && slash > dot) {
        return {};
    }
    return toLower(path.substr(dot));
}

/** @brief True when @p path ends with @p suffix, ignoring ASCII case. */
[[nodiscard]] inline bool endsWithIgnoreCase(std::string_view path, std::string_view suffix) {
    if (path.size() < suffix.size()) {
        return false;
    }
    return toLower(std::string(path.substr(path.size() - suffix.size()))) == toLower(std::string(suffix));
}

/**
 * @brief Join @p root and @p relative with exactly one '/' between them.
 *
 * An empty @p root returns @p relative unchanged, and an absolute @p relative (leading '/' or "X:") is returned
 * as is, so a caller can pass either kind of path.
 */
[[nodiscard]] inline std::string joinPath(const std::string& root, const std::string& relative) {
    if (root.empty()) {
        return relative;
    }
    if (relative.empty()) {
        return root;
    }
    const bool absolute =
        relative.front() == '/' || relative.front() == '\\' || (relative.size() > 1U && relative[1] == ':');
    if (absolute) {
        return relative;
    }
    const char last = root.back();
    if (last == '/' || last == '\\') {
        return root + relative;
    }
    return root + '/' + relative;
}

/**
 * @brief Pick the archive that exists on disk when a slice-stack tarball may be stored compressed or not.
 *
 * Returns @p path when that file exists. Otherwise it tries the sibling: "x.tar.gz" falls back to "x.tar"
 * (already decompressed locally) and "x.tar" to "x.tar.gz". When nothing exists, @p path is returned so the
 * loader reports the missing file by the name the caller asked for.
 */
[[nodiscard]] inline std::string resolveArchive(const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) {
        return path;
    }
    std::string sibling;
    if (endsWithIgnoreCase(path, ".tar.gz")) {
        sibling = path.substr(0, path.size() - 3U);
    } else if (endsWithIgnoreCase(path, ".tar")) {
        sibling = path + ".gz";
    }
    if (!sibling.empty() && fs::is_regular_file(sibling, ec)) {
        return sibling;
    }
    return path;
}

}  // namespace vne::io

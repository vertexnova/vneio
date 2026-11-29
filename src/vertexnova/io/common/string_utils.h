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
 * @file string_utils.h
 * @brief Internal ASCII string helpers shared by the loaders (not installed, not public API).
 */

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace vne::io::detail {

/** @brief ASCII lower-case copy of @p s. */
[[nodiscard]] inline std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

/** @brief Lower-case file extension of @p path including the dot (".png"), or empty when there is none. */
[[nodiscard]] inline std::string lowerExtension(const std::string& path) {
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

}  // namespace vne::io::detail

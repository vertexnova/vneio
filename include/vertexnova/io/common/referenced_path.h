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
 * @file referenced_path.h
 * @brief Where may a file name found inside a data file point?
 *
 * Some formats name a second file: MetaImage `ElementDataFile = scan.raw`, NRRD `data file: scan.raw`.
 * That name is read from the file being loaded, so it is untrusted. The rule is one line:
 * **the referenced file must sit in the same folder as the file that names it, or below it.**
 * Absolute names and any `..` are refused. The check is purely textual (no disk access).
 */

#include "vertexnova/io/common/status.h"

#include <filesystem>
#include <string>

namespace vne {
namespace io {

/**
 * @brief Joins @p name onto the folder of @p source_file if @p name stays inside that folder.
 * @return the path on success, ePathInvalid if @p name is empty, contains NUL, is absolute, or has a `..` part.
 */
[[nodiscard]] inline Result<std::string> resolveReferencedPath(const std::string& source_file,
                                                               const std::string& name) {
    Result<std::string> result;
    const std::filesystem::path ref(name);
    bool has_parent_part = false;
    for (const auto& part : ref) {
        has_parent_part = has_parent_part || part == "..";
    }
    if (name.empty() || name.find('\0') != std::string::npos || ref.has_root_name() || ref.has_root_directory()
        || has_parent_part) {
        result.status =
            Status::create(ErrorCode::ePathInvalid,
                           "referenced file must be in the same folder as the file that names it (no absolute "
                           "path, no '..')",
                           name,
                           "Path");
        return result;
    }
    result.value = (std::filesystem::path(source_file).parent_path() / ref).string();
    result.status = Status::okStatus();
    return result;
}

}  // namespace io
}  // namespace vne

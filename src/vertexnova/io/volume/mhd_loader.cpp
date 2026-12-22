/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file mhd_loader.cpp
 * @brief The public MetaImage (.mhd/.mha) functions: each call uses a fresh MhdReader and reports failures through
 * Result.
 */

#include "vertexnova/io/volume/mhd_loader.h"

#include "mhd_reader.h"

#include "vertexnova/io/common/status.h"

#include <string>
#include <utility>

namespace vne::io::volume {

bool isMhdPath(const std::string& path) {
    return MhdReader().isExtensionSupported(path);
}

vne::io::Result<Volume> loadMhd(const std::string& path) {
    MhdReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "MhdLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

}  // namespace vne::io::volume

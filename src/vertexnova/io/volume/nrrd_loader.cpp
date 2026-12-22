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
 * @file nrrd_loader.cpp
 * @brief The public NRRD functions: each call uses a fresh NrrdReader and reports failures through Result.
 */

#include "vertexnova/io/volume/nrrd_loader.h"

#include "nrrd_reader.h"

#include "vertexnova/io/common/status.h"

#include <string>
#include <utility>

namespace vne::io::volume {

bool isNrrdPath(const std::string& path) {
    return NrrdReader().isExtensionSupported(path);
}

vne::io::Result<Volume> loadNrrd(const std::string& path) {
    NrrdReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "NrrdLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

}  // namespace vne::io::volume

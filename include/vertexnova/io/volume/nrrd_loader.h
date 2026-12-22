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
 * @file nrrd_loader.h
 * @brief Load NRRD / NHDR volumes (via NrrdIO).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/volume.h"

#include <string>

namespace vne::io::volume {

/** @brief True when @p path has a ".nrrd" or ".nhdr" extension (case-insensitive). Does not touch the file. */
[[nodiscard]] VNEIO_API bool isNrrdPath(const std::string& path);

/**
 * @brief Loads a NRRD volume.
 *
 * Stateless and exception-free: every failure (missing file, bad header, unsupported feature, hostile sizes,
 * out of memory) is reported through the returned status, never by a half-built volume. NrrdIO keeps global
 * state, so concurrent calls are serialised internally.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadNrrd(const std::string& path);

}  // namespace vne::io::volume

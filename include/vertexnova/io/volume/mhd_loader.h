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
 * @file mhd_loader.h
 * @brief Load MetaImage (.mhd with a detached raw file, or self-contained .mha) volumes.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/volume.h"

#include <string>

namespace vne::io::volume {

/** @brief True when @p path has a ".mhd" or ".mha" extension (case-insensitive). Does not touch the file. */
[[nodiscard]] VNEIO_API bool isMhdPath(const std::string& path);

/**
 * @brief Loads a MetaImage volume.
 *
 * Stateless and exception-free. A detached data file must be a plain relative name inside the header's own
 * folder (no "..", no absolute paths), so a hostile header cannot make the loader read arbitrary files.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadMhd(const std::string& path);

}  // namespace vne::io::volume

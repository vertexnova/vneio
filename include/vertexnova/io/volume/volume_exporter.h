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
#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/volume.h"

#include <string>

namespace vne::io::volume {

/**
 * @file volume_exporter.h
 * @brief Export 3D volumes to NRRD and MHD/MHA (for tests and tools).
 */

/**
 * @struct NrrdExportOptions
 * @brief Options for NRRD export (detached vs attached data file).
 */
struct VNEIO_API NrrdExportOptions {
    bool detached_data = false;      //!< If true, write .nhdr + separate .raw file.
    std::string detached_data_name;  //!< Override name for the raw file (optional).
};

/**
 * @struct MhdExportOptions
 * @brief Options for MHD/MHA export (inline vs separate raw file).
 */
struct VNEIO_API MhdExportOptions {
    bool inline_data = false;   //!< If true, write .mha (ElementDataFile = LOCAL).
    std::string raw_data_name;  //!< Name for raw file when inline_data is false.
};

/**
 * @brief Export volume to NRRD (.nrrd, or .nhdr + a raw file when NrrdExportOptions::detached_data is set).
 * @return ok, or eInvalidArgument (empty volume or more than one component), eInvalidPixelType, eFileWriteFailed.
 *         Nothing is left half-written on a validation failure.
 */
[[nodiscard]] VNEIO_API vne::io::Status exportNrrd(const std::string& nrrd_or_nhdr_path,
                                                   const Volume& vol,
                                                   const NrrdExportOptions& opts = {});

/**
 * @brief Export volume to MetaImage (.mhd + raw file, or a self-contained .mha when inline_data is set).
 * @return ok, or eInvalidArgument (empty volume or more than one component), eInvalidPixelType, eFileWriteFailed.
 */
[[nodiscard]] VNEIO_API vne::io::Status exportMhd(const std::string& mhd_or_mha_path,
                                                  const Volume& vol,
                                                  const MhdExportOptions& opts = {});

}  // namespace vne::io::volume

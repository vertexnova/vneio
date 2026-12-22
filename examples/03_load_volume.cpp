/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   April 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file 03_load_volume.cpp
 * @brief Example 03: load volumes of every supported kind through the single loadVolume() entry point.
 *
 * Usage: 03_LoadVolume [volume [dataset]]   (default: a tour of the volumes under testdata/volumes)
 *   dataset: ct-head, mr-brain or brainweb-t1 (sample_volume_datasets.h) gives the layout of that raw dataset.
 */

#include "example_utils.h"
#include "sample_volume_datasets.h"

#include "vertexnova/io/volume/volume_format.h"
#include "vertexnova/io/volume/volume_file_loader.h"
#include "vertexnova/io/volume/volume_utils.h"

#include <string>
#include <vector>

namespace {

bool loadAndPrint(const std::string& path, const vne::io::volume::VolumeLoadHints& hints = {}) {
    using namespace vne::io;
    VNE_LOG_INFO << path << "  [" << volume::volumeLoadRouteName(volume::volumeLoadRouteFromPath(path)) << "]";
    const Result<volume::Volume> loaded = volume::loadVolume(path, hints);
    if (!examples::succeeded(loaded.status, "loadVolume")) {
        return false;
    }
    examples::printVolumeInfo(*loaded, "  volume");
    if (const auto range = volume::computeValueRange(*loaded)) {
        VNE_LOG_INFO << "  values " << range->min << " .. " << range->max;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;

    if (argc > 2) {
        const auto hints = examples::sampleDatasetHints(argv[2]);
        if (!hints) {
            VNE_LOG_ERROR << "unknown dataset '" << argv[2] << "' (expected ct-head, mr-brain or brainweb-t1)";
            return 1;
        }
        return loadAndPrint(argv[1], *hints) ? 0 : 1;
    }
    if (argc > 1) {
        return loadAndPrint(argv[1]) ? 0 : 1;
    }

    examples::printSection("Self-describing headers: NRRD and MetaImage");
    bool ok = true;
    for (const char* rel : {"volumes/small3d.nrrd",
                            "volumes/small3d.mhd",
                            "volumes/small3d.mha",
                            "volumes/checkerboard/checkerboard.nrrd",
                            "volumes/checkerboard/checkerboard.mhd"}) {
        ok = loadAndPrint(examples::testdataPath(rel)) && ok;
    }

    examples::printSection("Slice stack in a tar archive (layout detected from the member names)");
    // resolveVolumeArchiveVariant picks whichever of .tar.gz / .tar exists on disk.
    const std::string tar =
        volume::resolveVolumeArchiveVariant(examples::testdataPath("volumes/archives/slices_4x4x4_u16be.tar.gz"));
    ok = loadAndPrint(tar) && ok;

    examples::printSection("Dense grid in gzip, with an explicit layout hint");
    volume::VolumeLoadHints hints;
    hints.flat.width = 4;
    hints.flat.height = 4;
    hints.flat.depth = 4;
    hints.flat.pixel_type = volume::VolumePixelType::eUint8;
    ok = loadAndPrint(examples::testdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz"), hints) && ok;

    examples::printSection("Failures name the path and the reason");
    const auto bad = volume::loadVolume(examples::testdataPath("volumes/missing.nrrd"));
    VNE_LOG_INFO << "  " << bad.status.toString();
    return ok && !bad.ok() ? 0 : 1;
}

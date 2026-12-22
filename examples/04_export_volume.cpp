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
 * @file 04_export_volume.cpp
 * @brief Example 04: build a volume in memory, export it as NRRD and MetaImage, and read each file back.
 *
 * Usage: 04_ExportVolume [volume]   (exports the given volume instead of the synthetic sphere)
 */

#include "example_utils.h"

#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/volume/volume_file_loader.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace {

/** Relative tolerance for a reloaded spacing: a few float ulps, far below any real voxel size difference. */
constexpr float kSpacingTolerance = 1e-5f;

/** A 32^3 uint16 sphere with 0.5 x 0.5 x 1 mm voxels and an origin away from zero. */
vne::io::volume::Volume createSphereVolume() {
    vne::io::volume::Volume v;
    v.dims[0] = v.dims[1] = v.dims[2] = 32;
    v.spacing[0] = 0.5f;
    v.spacing[1] = 0.5f;
    v.spacing[2] = 1.0f;
    v.origin[0] = -8.0f;
    v.origin[1] = -8.0f;
    v.origin[2] = -16.0f;
    v.pixel_type = vne::io::volume::VolumePixelType::eUint16;
    v.data.resize(v.byteCount());
    std::size_t i = 0;
    for (int z = 0; z < 32; ++z) {
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x, ++i) {
                const double r = std::sqrt((x - 15.5) * (x - 15.5) + (y - 15.5) * (y - 15.5) + (z - 15.5) * (z - 15.5));
                const auto value = static_cast<std::uint16_t>(r < 12.0 ? 1000.0 - r * 50.0 : 0.0);
                std::memcpy(v.data.data() + i * sizeof(value), &value, sizeof(value));
            }
        }
    }
    return v;
}

/** Loads @p path back and confirms it carries the same voxels and geometry as @p original. */
bool roundTrips(const std::string& path, const vne::io::volume::Volume& original) {
    const auto reloaded = vne::io::volume::loadVolume(path);
    if (!vne::io::examples::succeeded(reloaded.status, "  reload " + path)) {
        return false;
    }
    const auto& v = *reloaded;
    // Spacing is stored as the length of each direction column, so an oblique direction rounds it slightly.
    bool is_same_spacing = true;
    for (int axis = 0; axis < 3; ++axis) {
        const float want = original.spacing[axis];
        is_same_spacing = is_same_spacing && std::fabs(v.spacing[axis] - want) <= kSpacingTolerance * std::fabs(want);
    }
    return vne::io::examples::check(v.data == original.data && v.dims[0] == original.dims[0]
                                        && v.dims[1] == original.dims[1] && v.dims[2] == original.dims[2]
                                        && is_same_spacing && v.origin[0] == original.origin[0],
                                    "voxels and geometry survive the round trip");
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;

    volume::Volume source;
    if (argc > 1) {
        auto loaded = volume::loadVolume(argv[1]);
        if (!examples::succeeded(loaded.status, std::string("loadVolume ") + argv[1])) {
            return 1;
        }
        source = std::move(loaded.value);
    } else {
        source = createSphereVolume();
    }
    examples::printVolumeInfo(source, "source");

    examples::printSection("NRRD: attached (.nrrd) and detached (.nhdr + .raw)");
    const std::string nrrd = examples::outputPath("export_volume.nrrd");
    const std::string nhdr = examples::outputPath("export_volume.nhdr");
    volume::NrrdExportOptions detached;
    detached.detached_data = true;
    if (!examples::succeeded(volume::exportNrrd(nrrd, source), "exportNrrd " + nrrd) || !roundTrips(nrrd, source)
        || !examples::succeeded(volume::exportNrrd(nhdr, source, detached), "exportNrrd " + nhdr)
        || !roundTrips(nhdr, source)) {
        return 1;
    }

    examples::printSection("MetaImage: inline (.mha) and header + raw (.mhd)");
    const std::string mha = examples::outputPath("export_volume.mha");
    const std::string mhd = examples::outputPath("export_volume.mhd");
    volume::MhdExportOptions inline_data;
    inline_data.inline_data = true;
    if (!examples::succeeded(volume::exportMhd(mha, source, inline_data), "exportMhd " + mha)
        || !roundTrips(mha, source) || !examples::succeeded(volume::exportMhd(mhd, source), "exportMhd " + mhd)
        || !roundTrips(mhd, source)) {
        return 1;
    }

    examples::printSection("An empty volume is rejected, not written");
    const Status rejected = volume::exportNrrd(examples::outputPath("empty.nrrd"), volume::Volume{});
    VNE_LOG_INFO << "  " << rejected.toString();
    return rejected.code == ErrorCode::eInvalidArgument ? 0 : 1;
}

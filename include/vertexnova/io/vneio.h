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

/**
 * @file vneio.h
 * @brief Umbrella header for VneIo: mesh, image, volume, font, video, and asset IO.
 */

// Common (Status, BinaryIO)
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/compression.h"

// Asset io (LoadRequest, registry, loader interfaces)
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/asset_loader.h"
#include "vertexnova/io/asset_io.h"

// Mesh (requires Assimp when building)
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_loader.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/mesh/mesh_utils.h"

// Image (stb_image and NrrdIO are built in; gzip-flat and compressed volumes need zlib)
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/image/image_loader.h"
#include "vertexnova/io/volume/volume_loader.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/volume_format.h"
#include "vertexnova/io/volume/volume_loader_dispatch.h"
#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/volume/volume_utils.h"
#include "vertexnova/io/font/font_atlas.h"
#include "vertexnova/io/font/msdf_atlas_loader.h"
#include "vertexnova/io/font/sdf_atlas_generator.h"
#include "vertexnova/io/video/video_source.h"

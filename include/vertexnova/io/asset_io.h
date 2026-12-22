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

#include "vertexnova/io/export.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/image_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_loader.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_loader.h"

#include <memory>
#include <vector>

namespace vne {
namespace io {

/**
 * @file asset_io.h
 * @brief Unified asset IO: register loaders and load by request (CPU decode only).
 */

/**
 * @class AssetIO
 * @brief Unified asset io: register loaders and load by request.
 *
 * Decode on CPU only; upload to GPU lives in a separate module (e.g. engine).
 *
 * @warning Not thread-safe: register loaders during setup, before loading. Load calls reach the registered loader
 *       instances, which are not thread-safe (see their documentation), so give each thread its own AssetIO or
 *       serialise the calls.
 */
class VNEIO_API AssetIO {
   public:
    AssetIO() = default;
    ~AssetIO() = default;

    AssetIO(const AssetIO&) = delete;
    AssetIO& operator=(const AssetIO&) = delete;
    AssetIO(AssetIO&&) noexcept = default;
    AssetIO& operator=(AssetIO&&) noexcept = default;

    /** @brief Register an image loader. Called first is tried first. */
    void registerImageLoader(std::unique_ptr<vne::io::image::IImageLoader> loader);
    /** @brief Register a mesh loader. */
    void registerMeshLoader(std::unique_ptr<vne::io::mesh::IMeshLoader> loader);
    /** @brief Register a volume loader. */
    void registerVolumeLoader(std::unique_ptr<vne::io::volume::IVolumeLoader> loader);

    /**
     * @brief Load an image from the given request.
     * @param request Load request (uri = file path).
     * @return Load result with Image on success, Status on failure.
     */
    LoadResult<vne::io::image::Image> loadImage(const LoadRequest& request);
    /**
     * @brief Load a mesh from the given request.
     * @param request Load request (uri = file path).
     * @return Load result with Mesh on success, Status on failure.
     */
    LoadResult<vne::io::mesh::Mesh> loadMesh(const LoadRequest& request);
    /**
     * @brief Load a volume from the given request.
     * @param request Load request (uri = file path).
     * @return Load result with Volume on success, Status on failure.
     */
    LoadResult<vne::io::volume::Volume> loadVolume(const LoadRequest& request);

   private:
    std::vector<std::unique_ptr<vne::io::image::IImageLoader>> image_loaders_;
    std::vector<std::unique_ptr<vne::io::mesh::IMeshLoader>> mesh_loaders_;
    std::vector<std::unique_ptr<vne::io::volume::IVolumeLoader>> volume_loaders_;
};

}  // namespace io
}  // namespace vne

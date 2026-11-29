#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2025
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

#include "vertexnova/io/export.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_loader.h"

#include <string>

namespace vne {
namespace mesh {

/**
 * @file assimp_loader.h
 * @brief Loader for 3D meshes using Assimp (implements IMeshLoader).
 */

/** Default fill ratio when normalizing mesh to unit sphere (slightly inside 1.0 to avoid clipping). */
constexpr float kAssimpNormalizeFillDefault = 0.999f;

/**
 * @struct AssimpLoaderOptions
 * @brief Options for Assimp mesh loading (UV flip, tangents, triangulation, etc.).
 */
struct VNEIO_API AssimpLoaderOptions {
    bool flip_uvs = true;                                //!< Flip texture V coordinate.
    bool gen_tangents = true;                            //!< Generate tangent/bitangent for normal mapping.
    bool triangulate = true;                             //!< Convert to triangles.
    bool calc_normals_if_missing = false;                //!< Compute normals if absent.
    bool pre_transform_vertices = true;                  //!< Apply node transforms to vertices.
    bool ensure_ccw_winding = true;                      //!< Ensure counter-clockwise winding.
    bool normalize_to_unit_sphere = false;               //!< Scale mesh to fit unit sphere.
    float normalize_target_radius = 1.0f;                //!< Target radius when normalizing.
    float normalize_fill = kAssimpNormalizeFillDefault;  //!< Fill ratio when normalizing.
    bool generate_barycentrics = false;                  //!< Generate barycentric coordinates (e.g. for wireframe).
    /**
     * Crease angle in degrees for normal smoothing after loading (see mesh::smoothNormals); 0 = off.
     * Hard edges sharper than this stay hard. Runs before barycentric generation.
     */
    float smooth_normals_max_angle_deg = 0.0f;
};

/**
 * @class AssimpLoader
 * @brief Loader for 3D meshes using Assimp (implements IMeshLoader).
 *
 * Construct with options pre-baked and register with AssetIO:
 * @code
 * AssimpLoaderOptions opts;
 * opts.generate_barycentrics = true;
 * io.registerMeshLoader(std::make_unique<AssimpLoader>(opts));
 * @endcode
 *
 * @warning Not thread-safe: a loader instance keeps its last error, so one instance must not be used from two threads
 *       at once. Separate instances may load concurrently.
 */
class VNEIO_API AssimpLoader : public IMeshLoader {
   public:
    AssimpLoader() = default;
    /** @brief Construct with options applied to every load call. */
    explicit AssimpLoader(AssimpLoaderOptions opts)
        : options_(opts) {}
    ~AssimpLoader() override = default;

    [[nodiscard]] vne::io::LoadResult<Mesh> loadMesh(const vne::io::LoadRequest& request) override;

    /**
     * @fn bool AssimpLoader::loadFile(const std::string& path, Mesh& out_mesh)
     * @brief Load a mesh from file directly (bypasses AssetIO).
     *
     * Uses the loader options from construction (`AssimpLoaderOptions` passed to
     * `AssimpLoader(AssimpLoaderOptions)`, or default-constructed options for `AssimpLoader()`).
     * @param path Path to the mesh file.
     * @param out_mesh Mesh to fill on success.
     * @return `true` on success, `false` on failure; see getLastError() for a diagnostic message.
     */
    [[nodiscard]] bool loadFile(const std::string& path, Mesh& out_mesh);

    /**
     * @fn bool AssimpLoader::loadFile(const std::string& path, Mesh& out_mesh, const AssimpLoaderOptions& opts)
     * @brief Load a mesh from file directly (bypasses AssetIO) with per-call options.
     * @param path Path to the mesh file.
     * @param out_mesh Mesh to fill on success.
     * @param opts Assimp loader options for this call only (does not change construction-time defaults).
     * @return `true` on success, `false` on failure; see getLastError() for a diagnostic message.
     */
    [[nodiscard]] bool loadFile(const std::string& path, Mesh& out_mesh, const AssimpLoaderOptions& opts);

    [[nodiscard]] bool isExtensionSupported(const std::string& path) const override;
    [[nodiscard]] const std::string& getLastError() const noexcept override { return last_error_; }
    /** @brief Error code of the last failed load (ErrorCode::eOk after a success). */
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

   private:
    [[nodiscard]] bool loadFileImpl(const std::string& path, Mesh& out_mesh, const AssimpLoaderOptions& opts);

    AssimpLoaderOptions options_{};
    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace mesh
}  // namespace vne

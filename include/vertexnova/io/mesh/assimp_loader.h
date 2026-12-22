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

namespace vne::io::mesh {

/**
 * @file assimp_loader.h
 * @brief Mesh loading through Assimp: loadMesh() and the IMeshLoader adapter.
 */

/** Default fill ratio when normalizing mesh to unit sphere (slightly inside 1.0 to avoid clipping). */
constexpr float kMeshNormalizeFillDefault = 0.999f;

/**
 * @struct MeshLoadOptions
 * @brief Options for Assimp mesh loading (UV flip, tangents, triangulation, etc.).
 */
struct VNEIO_API MeshLoadOptions {
    bool flip_uvs = true;                              //!< Flip texture V coordinate.
    bool gen_tangents = true;                          //!< Generate tangent/bitangent for normal mapping.
    bool triangulate = true;                           //!< Convert to triangles.
    bool calc_normals_if_missing = false;              //!< Compute normals if absent.
    bool pre_transform_vertices = true;                //!< Apply node transforms to vertices.
    bool ensure_ccw_winding = true;                    //!< Ensure counter-clockwise winding.
    bool normalize_to_unit_sphere = false;             //!< Scale mesh to fit unit sphere.
    float normalize_target_radius = 1.0f;              //!< Target radius when normalizing.
    float normalize_fill = kMeshNormalizeFillDefault;  //!< Fill ratio when normalizing.
    bool generate_barycentrics = false;                //!< Generate barycentric coordinates (e.g. for wireframe).
    /**
     * Crease angle in degrees for normal smoothing after loading (see mesh::smoothNormals); 0 = off.
     * Hard edges sharper than this stay hard. Runs before barycentric generation.
     */
    float smooth_normals_max_angle_deg = 0.0f;
};

/**
 * @brief Loads a 3D mesh file (OBJ, PLY, STL, glTF/GLB, and USD when built) through Assimp.
 *
 * Stateless, exception-free and safe to call from several threads. All meshes in the file are merged into one
 * Mesh with per-material submeshes. Failures come back in the status: eFileNotFound, eUnsupportedFormat,
 * eParseError, eDataCorrupt (no usable geometry), eOutOfMemory.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Mesh> loadMesh(const std::string& path, const MeshLoadOptions& options = {});

/** @brief True when the extension of @p path is one Assimp was built to import. Does not touch the file. */
[[nodiscard]] VNEIO_API bool isSupportedMeshPath(const std::string& path);

/**
 * @class AssimpLoader
 * @brief IMeshLoader over loadMesh() with fixed options, for registration with AssetIO.
 *
 * Stateless, so one instance may be used from several threads.
 * @code
 * MeshLoadOptions opts;
 * opts.generate_barycentrics = true;
 * io.registerMeshLoader(std::make_unique<AssimpLoader>(opts));
 * @endcode
 */
class VNEIO_API AssimpLoader final : public IMeshLoader {
   public:
    AssimpLoader() = default;
    explicit AssimpLoader(MeshLoadOptions options)
        : options_(options) {}

    [[nodiscard]] bool canLoad(const vne::io::LoadRequest& request) const override;
    [[nodiscard]] vne::io::LoadResult<Mesh> loadMesh(const vne::io::LoadRequest& request) override;

   private:
    MeshLoadOptions options_{};
};

}  // namespace vne::io::mesh

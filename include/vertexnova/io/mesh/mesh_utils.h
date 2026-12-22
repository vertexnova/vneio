#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file mesh_utils.h
 * @brief CPU-side mesh helpers: bounds, crease-angle normal smoothing, and splitting a mesh by material.
 *
 * All functions work on a vne::io::mesh::Mesh in memory (no GPU types) and are safe to call from any thread on
 * separate meshes. Indices that point outside the vertex buffer are skipped, never read.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/mesh/mesh.h"

#include <functional>
#include <string>
#include <vector>

namespace vne::io::mesh {

/** @brief Recomputes @c aabb_min / @c aabb_max from the vertex positions (zeros for an empty mesh). */
VNEIO_API void recomputeBounds(Mesh& mesh) noexcept;

/**
 * @brief Replaces vertex normals by area-weighted averages over faces that meet at the same position and whose
 *        normals differ by at most @p max_angle_degrees from the vertex's own face.
 *
 * Vertices that share a position but sit on opposite sides of a crease keep distinct normals, so hard edges stay
 * hard. A vertex with no face inside the angle keeps its original normal. Sets @c has_normals.
 *
 * @param max_angle_degrees Crease angle in (0, 180]. Values outside that range leave the mesh unchanged.
 */
VNEIO_API void smoothNormals(Mesh& mesh, float max_angle_degrees);

/**
 * @brief Returns a mesh holding only the submeshes whose material satisfies @p keep.
 *
 * Vertices are compacted and indices remapped; submesh ranges and bounds are rebuilt. The material table is
 * copied unchanged, so @c Submesh::material_index still indexes it. Returns an empty mesh when nothing is kept.
 */
[[nodiscard]] VNEIO_API Mesh filterByMaterial(const Mesh& mesh, const std::function<bool(const Material&)>& keep);

/** @brief Submeshes that use a material named @p name (compared ignoring ASCII case). */
[[nodiscard]] VNEIO_API Mesh extractMaterial(const Mesh& mesh, const std::string& name);

/** @brief Everything except submeshes whose material name is in @p names (compared ignoring ASCII case). */
[[nodiscard]] VNEIO_API Mesh excludeMaterials(const Mesh& mesh, const std::vector<std::string>& names);

}  // namespace vne::io::mesh

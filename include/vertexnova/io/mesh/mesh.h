#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   October 2025
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

#include "vertexnova/io/export.h"

#include <string>
#include <vector>
#include <cstdint>

namespace vne::io::mesh {

/**
 * @file mesh.h
 * @brief Mesh data structures for 3D geometry (vertices, indices, materials, submeshes).
 */

/**
 * @struct VertexAttributes
 * @brief Vertex structure with position, normal, tangent, bitangent, UV and optional barycentric coordinates.
 */
struct VNEIO_API VertexAttributes {
    float position[3] = {0.0f, 0.0f, 0.0f};     //!< 3D position coordinates
    float normal[3] = {0.0f, 0.0f, 0.0f};       //!< Normal vector
    float tangent[3] = {0.0f, 0.0f, 0.0f};      //!< Tangent vector for normal mapping
    float bitangent[3] = {0.0f, 0.0f, 0.0f};    //!< Bitangent vector for normal mapping
    float texcoord0[2] = {0.0f, 0.0f};          //!< Primary UV coordinates
    float barycentric[3] = {0.0f, 0.0f, 0.0f};  //!< (Optional) barycentric coords for wireframe (default 0)
};

/**
 * @struct Material
 * @brief Material slot containing name, base color, and optional texture path.
 */
struct VNEIO_API Material {
    std::string name;                    //!< Material name
    std::string base_color_tex;          //!< Base color texture file path (optional)
    float base_color[4] = {1, 1, 1, 1};  //!< Base color RGBA values
};

/**
 * @struct Submesh
 * @brief Submesh defining a range of indices and material index.
 */
struct VNEIO_API Submesh {
    uint32_t first_index = 0;     //!< First index in the index buffer
    uint32_t index_count = 0;     //!< Number of indices for this submesh
    uint32_t material_index = 0;  //!< Index into the materials array
};

/**
 * @struct Mesh
 * @brief Mesh for loading and managing 3D meshes.
 *
 * Supports multi-material meshes with vertex attributes for modern rendering pipelines.
 */
struct VNEIO_API Mesh {
    std::string name;                        //!< Mesh name/path
    std::vector<VertexAttributes> vertices;  //!< Vertex data
    std::vector<uint32_t> indices;           //!< Index data (32-bit)
    std::vector<Submesh> parts;              //!< Submesh definitions
    std::vector<Material> materials;         //!< Material definitions

    bool has_normals = false;       //!< Whether mesh has normal vectors
    bool has_tangent = false;       //!< Whether mesh has tangent/bitangent vectors
    bool has_uv0 = false;           //!< Whether mesh has UV coordinates
    float aabb_min[3] = {0, 0, 0};  //!< Axis-aligned bounding box minimum
    float aabb_max[3] = {0, 0, 0};  //!< Axis-aligned bounding box maximum

    [[nodiscard]] bool hasTexcoords() const noexcept { return has_uv0; }
    [[nodiscard]] size_t getVertexCount() const noexcept { return vertices.size(); }
    [[nodiscard]] size_t getIndexCount() const noexcept { return indices.size(); }
    [[nodiscard]] size_t getSubmeshCount() const noexcept { return parts.size(); }
    [[nodiscard]] size_t getMaterialCount() const noexcept { return materials.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return vertices.empty() || indices.empty(); }
};

/** @brief Canonical CPU mesh type alias (for AssetIO / upload documentation). */
using MeshAsset = Mesh;

}  // namespace vne::io::mesh

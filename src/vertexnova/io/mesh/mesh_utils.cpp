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
 * @file mesh_utils.cpp
 * @brief Mesh bounds, crease-angle normal smoothing and material filtering.
 */

#include "vertexnova/io/mesh/mesh_utils.h"

#include "vertexnova/io/common/string_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace {

constexpr float kPi = 3.14159265358979323846F;
constexpr float kMaxCreaseAngleDegrees = 180.0F;
constexpr float kMinFaceNormalLength = 1e-20F;
constexpr double kMinSmoothedNormalLength = 1e-12;

struct PositionKey {
    float x, y, z;
    bool operator==(const PositionKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct PositionKeyHash {
    std::size_t operator()(const PositionKey& k) const noexcept {
        const std::hash<float> h;
        return h(k.x) ^ (h(k.y) << 1U) ^ (h(k.z) << 2U);
    }
};

}  // namespace

namespace vne::mesh {

void recomputeBounds(Mesh& mesh) noexcept {
    if (mesh.vertices.empty()) {
        for (int i = 0; i < 3; ++i) {
            mesh.aabb_min[i] = 0.0f;
            mesh.aabb_max[i] = 0.0f;
        }
        return;
    }
    for (int i = 0; i < 3; ++i) {
        mesh.aabb_min[i] = std::numeric_limits<float>::infinity();
        mesh.aabb_max[i] = -std::numeric_limits<float>::infinity();
    }
    for (const VertexAttributes& v : mesh.vertices) {
        for (int i = 0; i < 3; ++i) {
            mesh.aabb_min[i] = std::min(mesh.aabb_min[i], v.position[i]);
            mesh.aabb_max[i] = std::max(mesh.aabb_max[i], v.position[i]);
        }
    }
}

void smoothNormals(Mesh& mesh, const float max_angle_degrees) {
    if (!(max_angle_degrees > 0.0f && max_angle_degrees <= kMaxCreaseAngleDegrees) || mesh.vertices.empty()
        || mesh.indices.size() < 3U) {
        return;
    }

    // Group vertices by position.
    std::unordered_map<PositionKey, std::uint32_t, PositionKeyHash> slot_of;
    slot_of.reserve(mesh.vertices.size());
    std::vector<std::uint32_t> vertex_slot(mesh.vertices.size(), 0U);
    std::uint32_t slot_count = 0;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto& p = mesh.vertices[i].position;
        const auto [it, inserted] = slot_of.emplace(PositionKey{p[0], p[1], p[2]}, slot_count);
        if (inserted) {
            ++slot_count;
        }
        vertex_slot[i] = it->second;
    }

    // Faces meeting at each position. The cross product is not normalised, so its length is twice the triangle
    // area and larger faces weigh proportionally more.
    std::vector<std::vector<std::array<float, 3>>> faces_at(slot_count);
    for (std::size_t i = 0; i + 2U < mesh.indices.size(); i += 3U) {
        const std::uint32_t i0 = mesh.indices[i];
        const std::uint32_t i1 = mesh.indices[i + 1U];
        const std::uint32_t i2 = mesh.indices[i + 2U];
        if (i0 >= mesh.vertices.size() || i1 >= mesh.vertices.size() || i2 >= mesh.vertices.size()) {
            continue;
        }
        const auto& a = mesh.vertices[i0].position;
        const auto& b = mesh.vertices[i1].position;
        const auto& c = mesh.vertices[i2].position;
        const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const std::array<float, 3> n = {(e1[1] * e2[2]) - (e1[2] * e2[1]),
                                        (e1[2] * e2[0]) - (e1[0] * e2[2]),
                                        (e1[0] * e2[1]) - (e1[1] * e2[0])};
        for (const std::uint32_t idx : {i0, i1, i2}) {
            faces_at[vertex_slot[idx]].push_back(n);
        }
    }

    const float cos_limit = std::cos(max_angle_degrees * kPi / 180.0F);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        float* vn = mesh.vertices[i].normal;
        // Reference direction: the normal this vertex arrived with, i.e. its own face.
        float ref[3] = {vn[0], vn[1], vn[2]};
        const float ref_len = std::sqrt((ref[0] * ref[0]) + (ref[1] * ref[1]) + (ref[2] * ref[2]));
        const bool has_ref_normal = ref_len > 1e-12F;
        if (has_ref_normal) {
            for (float& r : ref) {
                r /= ref_len;
            }
        }

        double sum[3] = {0.0, 0.0, 0.0};
        for (const auto& fn : faces_at[vertex_slot[i]]) {
            const float len = std::sqrt((fn[0] * fn[0]) + (fn[1] * fn[1]) + (fn[2] * fn[2]));
            if (len <= kMinFaceNormalLength) {
                continue;  // degenerate triangle
            }
            if (has_ref_normal) {
                const float cosine = ((fn[0] * ref[0]) + (fn[1] * ref[1]) + (fn[2] * ref[2])) / len;
                if (cosine < cos_limit) {
                    continue;  // across a crease: not part of this vertex's smooth group
                }
            }
            sum[0] += static_cast<double>(fn[0]);
            sum[1] += static_cast<double>(fn[1]);
            sum[2] += static_cast<double>(fn[2]);
        }
        const double len = std::sqrt((sum[0] * sum[0]) + (sum[1] * sum[1]) + (sum[2] * sum[2]));
        if (len <= kMinSmoothedNormalLength) {
            continue;  // nothing within the crease angle: keep the original normal
        }
        vn[0] = static_cast<float>(sum[0] / len);
        vn[1] = static_cast<float>(sum[1] / len);
        vn[2] = static_cast<float>(sum[2] / len);
    }
    mesh.has_normals = true;
}

Mesh filterByMaterial(const Mesh& mesh, const std::function<bool(const Material&)>& keep) {
    Mesh out;
    if (!keep) {
        return out;
    }
    std::unordered_map<std::uint32_t, std::uint32_t> remap;
    remap.reserve(mesh.vertices.size());
    out.vertices.reserve(mesh.vertices.size());
    out.indices.reserve(mesh.indices.size());

    for (const Submesh& part : mesh.parts) {
        const bool is_known_material = part.material_index < mesh.materials.size();
        if (!is_known_material || !keep(mesh.materials[part.material_index])) {
            continue;
        }
        const std::uint64_t end = static_cast<std::uint64_t>(part.first_index) + part.index_count;
        if (end > mesh.indices.size()) {
            continue;
        }
        const auto first = static_cast<std::uint32_t>(out.indices.size());
        for (std::uint64_t i = part.first_index; i < end; ++i) {
            const std::uint32_t src = mesh.indices[static_cast<std::size_t>(i)];
            if (src >= mesh.vertices.size()) {
                continue;
            }
            const auto [it, inserted] = remap.emplace(src, static_cast<std::uint32_t>(out.vertices.size()));
            if (inserted) {
                out.vertices.push_back(mesh.vertices[src]);
            }
            out.indices.push_back(it->second);
        }
        const auto count = static_cast<std::uint32_t>(out.indices.size()) - first;
        if (count > 0U) {
            Submesh kept = part;
            kept.first_index = first;
            kept.index_count = count;
            out.parts.push_back(kept);
        }
    }
    if (out.indices.empty()) {
        return Mesh{};
    }
    out.name = mesh.name;
    out.materials = mesh.materials;
    out.has_normals = mesh.has_normals;
    out.has_tangent = mesh.has_tangent;
    out.has_uv0 = mesh.has_uv0;
    recomputeBounds(out);
    return out;
}

Mesh extractMaterial(const Mesh& mesh, const std::string& name) {
    const std::string wanted = io::detail::toLower(name);
    return filterByMaterial(mesh, [&](const Material& m) { return io::detail::toLower(m.name) == wanted; });
}

Mesh excludeMaterials(const Mesh& mesh, const std::vector<std::string>& names) {
    std::unordered_set<std::string> excluded;
    for (const std::string& n : names) {
        excluded.insert(io::detail::toLower(n));
    }
    return filterByMaterial(mesh, [&](const Material& m) { return excluded.count(io::detail::toLower(m.name)) == 0U; });
}

}  // namespace vne::mesh

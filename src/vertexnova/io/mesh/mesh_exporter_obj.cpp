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
 * @file mesh_exporter_obj.cpp
 * @brief OBJ exporter.
 */

#include "vertexnova/io/mesh/mesh_exporter.h"

#include <cstdint>

#include <fstream>
#include <locale>
#include <limits>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <system_error>
#include <utility>

namespace {

using vne::io::mesh::Mesh;
using vne::io::mesh::ObjExportOptions;

std::string dirname(const std::string& p) {
    std::filesystem::path pp(p);
    return pp.parent_path().string();
}

std::string stem(const std::string& p) {
    std::filesystem::path pp(p);
    return pp.stem().string();
}

constexpr const char* kSubsystem = "ObjExporter";

/** Input the caller got wrong: nothing is written. */
vne::io::Status invalidInput(const std::string& obj_path, const char* message) {
    return vne::io::Status::create(vne::io::ErrorCode::eInvalidArgument, message, obj_path, kSubsystem);
}

/** The mesh was fine but the file system refused it. */
vne::io::Status writeFailed(const std::string& obj_path, const char* message) {
    return vne::io::Status::create(vne::io::ErrorCode::eFileWriteFailed, message, obj_path, kSubsystem);
}

/**
 * A write failure after output files were created: removes @p created (export is all or nothing) and names any
 * file that could not be removed in the message, so a leftover partial file is never silent.
 */
vne::io::Status writeFailedAndRemove(const std::string& obj_path,
                                     std::string message,
                                     std::initializer_list<std::string> created) {
    for (const std::string& file : created) {
        std::error_code ec;
        std::filesystem::remove(file, ec);
        if (ec) {
            message += "; could not remove the partial file '" + file + "': " + ec.message();
        }
    }
    return vne::io::Status::create(vne::io::ErrorCode::eFileWriteFailed, std::move(message), obj_path, kSubsystem);
}

vne::io::Status exportObjImpl(const std::string& obj_path, const Mesh& mesh, const ObjExportOptions& opts) {
    if (mesh.vertices.empty() || mesh.indices.empty()) {
        return invalidInput(obj_path, "ExportObj: mesh is empty");
    }
    // Validate before opening the file, so a bad mesh never leaves a half-written OBJ behind.
    for (const auto& part : mesh.parts) {
        if (static_cast<std::uint64_t>(part.first_index) + part.index_count > mesh.indices.size()) {
            return invalidInput(obj_path, "ExportObj: submesh index range exceeds the index buffer");
        }
    }
    for (const uint32_t index : mesh.indices) {
        if (index >= mesh.vertices.size()) {
            return invalidInput(obj_path, "ExportObj: index refers past the vertex buffer");
        }
    }

    std::ofstream f(obj_path, std::ios::out | std::ios::trunc);
    if (!f) {
        return writeFailed(obj_path, "ExportObj: cannot open output file");
    }
    f.imbue(std::locale::classic());  // "." decimal point whatever the global locale
    f << std::setprecision(std::numeric_limits<float>::max_digits10);

    const std::string base = stem(obj_path);
    const std::string mtl_name = base + ".mtl";

    f << "# Exported by vneio\n";
    f << "o " << (mesh.name.empty() ? base : mesh.name) << "\n";
    if (opts.write_mtl) {
        f << "mtllib " << mtl_name << "\n";
    }

    // Write vertex attributes
    for (const auto& v : mesh.vertices) {
        f << "v " << v.position[0] << " " << v.position[1] << " " << v.position[2] << "\n";
    }

    const bool should_write_texcoords = opts.write_texcoords && mesh.has_uv0;
    if (should_write_texcoords) {
        for (const auto& v : mesh.vertices) {
            const float u = v.texcoord0[0];
            const float vv = opts.flip_v ? (1.0f - v.texcoord0[1]) : v.texcoord0[1];
            f << "vt " << u << " " << vv << "\n";
        }
    }

    const bool should_write_normals = opts.write_normals && mesh.has_normals;
    if (should_write_normals) {
        for (const auto& v : mesh.vertices) {
            f << "vn " << v.normal[0] << " " << v.normal[1] << " " << v.normal[2] << "\n";
        }
    }

    // Faces (OBJ is 1-based indexing)
    auto write_face = [&](uint32_t i0, uint32_t i1, uint32_t i2) {
        const uint32_t a = i0 + 1;
        const uint32_t b = i1 + 1;
        const uint32_t c = i2 + 1;

        if (should_write_texcoords && should_write_normals) {
            f << "f " << a << "/" << a << "/" << a << " " << b << "/" << b << "/" << b << " " << c << "/" << c << "/"
              << c << "\n";
        } else if (should_write_texcoords && !should_write_normals) {
            f << "f " << a << "/" << a << " " << b << "/" << b << " " << c << "/" << c << "\n";
        } else if (!should_write_texcoords && should_write_normals) {
            f << "f " << a << "//" << a << " " << b << "//" << b << " " << c << "//" << c << "\n";
        } else {
            f << "f " << a << " " << b << " " << c << "\n";
        }
    };

    auto material_name = [&](uint32_t idx) -> std::string {
        if (idx < mesh.materials.size() && !mesh.materials[idx].name.empty()) {
            return mesh.materials[idx].name;
        }
        std::ostringstream oss;
        oss << "mat_" << idx;
        return oss.str();
    };

    if (mesh.parts.empty()) {
        if (opts.write_mtl) {
            f << "usemtl " << material_name(0) << "\n";
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            write_face(mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]);
        }
    } else {
        for (const auto& part : mesh.parts) {
            if (opts.write_mtl) {
                f << "usemtl " << material_name(part.material_index) << "\n";
            }
            const uint32_t end = part.first_index + part.index_count;
            for (uint32_t i = part.first_index; i + 2 < end; i += 3) {
                write_face(mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]);
            }
        }
    }

    // Closing flushes; a full disk often only shows up here.
    f.close();
    if (f.fail()) {
        return writeFailedAndRemove(obj_path, "ExportObj: failed while writing", {obj_path});
    }

    // MTL file
    if (opts.write_mtl) {
        const std::string mtl_path = (dirname(obj_path).empty() ? mtl_name : (dirname(obj_path) + "/" + mtl_name));
        std::ofstream m(mtl_path, std::ios::out | std::ios::trunc);
        if (!m) {
            // The MTL was never created (something else may sit at that path), so only the OBJ is removed.
            return writeFailedAndRemove(obj_path, "ExportObj: cannot open MTL output file", {obj_path});
        }
        m << "# Exported by vneio\n";
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.materials.size()); ++i) {
            const auto& mat = mesh.materials[i];
            const std::string n = material_name(i);
            m << "newmtl " << n << "\n";
            m << "Ka 0 0 0\n";
            m << "Kd " << mat.base_color[0] << " " << mat.base_color[1] << " " << mat.base_color[2] << "\n";
            m << "d " << mat.base_color[3] << "\n";
            if (!mat.base_color_tex.empty()) {
                m << "map_Kd " << mat.base_color_tex << "\n";
            }
            m << "\n";
        }
        m.close();
        if (m.fail()) {
            return writeFailedAndRemove(obj_path, "ExportObj: failed while writing MTL", {obj_path, mtl_path});
        }
    }

    return vne::io::Status::okStatus();
}

}  // namespace

namespace vne::io::mesh {

vne::io::Status exportObj(const std::string& obj_path, const Mesh& mesh, const ObjExportOptions& opts) {
    return exportObjImpl(obj_path, mesh, opts);
}

}  // namespace vne::io::mesh

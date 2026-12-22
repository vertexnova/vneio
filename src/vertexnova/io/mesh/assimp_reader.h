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

/**
 * @file assimp_reader.h
 * @brief Private Assimp import class behind loadMesh() (not installed).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"

#include <string>

namespace vne::io::mesh {

/**
 * @brief Imports one file through Assimp. Keeps the error of its last call, so it is not thread-safe;
 *        loadMesh() creates one per call.
 */
class AssimpReader {
   public:
    [[nodiscard]] bool loadFile(const std::string& path, Mesh& out_mesh, const MeshLoadOptions& opts);
    [[nodiscard]] const std::string& getLastError() const noexcept { return last_error_; }
    [[nodiscard]] vne::io::ErrorCode getLastErrorCode() const noexcept { return last_error_code_; }

   private:
    [[nodiscard]] bool loadFileImpl(const std::string& path, Mesh& out_mesh, const MeshLoadOptions& opts);
    std::string last_error_;
    vne::io::ErrorCode last_error_code_ = vne::io::ErrorCode::eOk;
};

}  // namespace vne::io::mesh

#pragma once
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
 * @file example_utils.h
 * @brief Shared header-only helpers for the vneio examples.
 *
 * Every example follows the same shape: construct a @ref LoggingGuard, take an optional input path from the
 * command line (@ref inputPath, defaulting to a file under testdata/), print what it did, and return non-zero
 * on failure. Files the examples write go to @ref outputPath (the build tree's test_output directory).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/volume/volume.h"

#include <vertexnova/logging/logging.h>

#include <filesystem>
#include <string>

CREATE_VNE_LOGGER_CATEGORY("vne.io.examples")

namespace vne::io::examples {

/** @brief RAII console logging for one example run. */
class LoggingGuard {
   public:
    LoggingGuard() {
        vne::log::LoggerConfig config;
        config.name = vne::log::kDefaultLoggerName;
        config.sink = vne::log::LogSinkType::eConsole;
        config.console_pattern = "[%l] %v";
        config.log_level = vne::log::LogLevel::eInfo;
        config.async = false;
        vne::log::Logging::configureLogger(config);
    }
    ~LoggingGuard() { vne::log::Logging::shutdown(); }

    LoggingGuard(const LoggingGuard&) = delete;
    LoggingGuard& operator=(const LoggingGuard&) = delete;
};

/** @brief Absolute path of @p relative under the repository's testdata/ directory. */
[[nodiscard]] inline std::string testdataPath(const std::string& relative) {
    return (std::filesystem::path(VNEIO_TESTDATA_DIR) / relative).string();
}

/** @brief argv[1] when given, otherwise testdataPath(@p default_relative). */
[[nodiscard]] inline std::string inputPath(int argc, char** argv, const std::string& default_relative) {
    return argc > 1 ? std::string(argv[1]) : testdataPath(default_relative);
}

/** @brief Path for a file the example writes, under the build tree's test_output/ (created on demand). */
[[nodiscard]] inline std::string outputPath(const std::string& filename) {
    const std::filesystem::path base(VNEIO_TEST_OUTPUT_DIR);
    std::error_code ec;
    std::filesystem::create_directories(base, ec);
    return (base / filename).string();
}

inline void printSection(const std::string& title) {
    VNE_LOG_INFO << "=== " << title << " ===";
}

/**
 * @brief Logs the outcome of @p what and returns whether @p status is a success.
 *
 * Lets an example stop on the first failure in one line: `if (!succeeded(status, "export")) return 1;`
 */
inline bool succeeded(const Status& status, const std::string& what) {
    if (status.ok()) {
        VNE_LOG_INFO << what << ": ok";
        return true;
    }
    VNE_LOG_ERROR << what << " failed: " << status.toString();
    return false;
}

/** @brief Logs a failed expectation and returns @p condition. */
inline bool check(bool condition, const std::string& what) {
    if (!condition) {
        VNE_LOG_ERROR << "unexpected: " << what;
    }
    return condition;
}

[[nodiscard]] inline const char* pixelTypeName(vne::io::volume::VolumePixelType t) {
    using T = vne::io::volume::VolumePixelType;
    switch (t) {
        case T::eUint8:
            return "uint8";
        case T::eInt8:
            return "int8";
        case T::eUint16:
            return "uint16";
        case T::eInt16:
            return "int16";
        case T::eUint32:
            return "uint32";
        case T::eInt32:
            return "int32";
        case T::eFloat32:
            return "float32";
        case T::eFloat64:
            return "float64";
        case T::eUnknown:
            return "unknown";
    }
    return "?";
}

inline void printVolumeInfo(const vne::io::volume::Volume& v, const std::string& label) {
    VNE_LOG_INFO << label << ": " << v.dims[0] << " x " << v.dims[1] << " x " << v.dims[2] << " "
                 << pixelTypeName(v.pixel_type) << " x" << v.components << " (" << v.byteCount() << " bytes)";
    VNE_LOG_INFO << "  spacing " << v.spacing[0] << ", " << v.spacing[1] << ", " << v.spacing[2] << "  origin "
                 << v.origin[0] << ", " << v.origin[1] << ", " << v.origin[2]
                 << (v.hasIdentityDirection() ? "  (identity direction)" : "  (oblique direction)");
}

inline void printMeshInfo(const vne::io::mesh::Mesh& m, const std::string& label) {
    VNE_LOG_INFO << label << ": " << m.getVertexCount() << " vertices, " << m.getIndexCount() / 3 << " triangles, "
                 << m.getSubmeshCount() << " submeshes, " << m.getMaterialCount() << " materials";
    VNE_LOG_INFO << "  bounds (" << m.aabb_min[0] << ", " << m.aabb_min[1] << ", " << m.aabb_min[2] << ") - ("
                 << m.aabb_max[0] << ", " << m.aabb_max[1] << ", " << m.aabb_max[2] << ")  normals "
                 << (m.has_normals ? "yes" : "no") << ", uv0 " << (m.has_uv0 ? "yes" : "no") << ", tangents "
                 << (m.has_tangent ? "yes" : "no");
}

}  // namespace vne::io::examples

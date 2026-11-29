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

#include <string>
#include <utility>

namespace vne {
namespace io {

/**
 * @file status.h
 * @brief Error model for vneio: stable error codes, message, optional path/subsystem.
 */

/**
 * @enum ErrorCode
 * @brief Stable error codes for load and export operations.
 *
 * Explicit integer values are part of the public contract: do not renumber without a documented
 * migration. Integrators should compare using these enumerators (or @c static_cast<int> on them)
 * rather than assuming a dense sequence; @c -16 is intentionally unused (reserved).
 */
enum class ErrorCode : int {
    eOk = 0,                    //!< Success.
    eUnknown = -1,              //!< Unknown error.
    eInvalidArgument = -2,      //!< Invalid parameter.
    eNotImplemented = -3,       //!< Feature not implemented.
    eOutOfMemory = -4,          //!< Allocation failed.
    eFileNotFound = -5,         //!< File does not exist.
    eFileOpenFailed = -6,       //!< Failed to open file.
    eFileReadFailed = -7,       //!< Read error.
    eFileWriteFailed = -8,      //!< Write error.
    ePathInvalid = -9,          //!< Invalid path.
    eUnsupportedFormat = -10,   //!< Format not supported.
    eUnsupportedFeature = -11,  //!< Feature not supported.
    eParseError = -12,          //!< Parse failed.
    eDataCorrupt = -13,         //!< Corrupt data.
    eDataTruncated = -14,       //!< Truncated or incomplete data.
    eInvalidDimensions = -15,   //!< Invalid dimensions.
    eInvalidPixelType = -17,    //!< Unsupported pixel type (integer -16 is unused / reserved).
    eThirdPartyError = -18,     //!< Error from third-party library.
};

/**
 * @struct Status
 * @brief Result of an operation: error code plus optional message, path, subsystem.
 */
struct VNEIO_API Status {
    ErrorCode code = ErrorCode::eOk;  //!< Error code.
    std::string message;              //!< Human-readable message.
    std::string path;                 //!< Optional file or resource path.
    std::string subsystem;            //!< Optional subsystem name (e.g. "BinaryIO", "NrrdLoader").

    /** @brief Returns true if code is eOk. */
    [[nodiscard]] constexpr bool ok() const noexcept { return code == ErrorCode::eOk; }
    explicit constexpr operator bool() const noexcept { return ok(); }

    /** @brief Returns a success status. */
    [[nodiscard]] static Status okStatus() { return {}; }

    /**
     * @brief Build a status with the given code, message, and optional path/subsystem.
     * @param c Error code.
     * @param msg Message string.
     * @param p Optional path.
     * @param sub Optional subsystem name.
     * @return Constructed Status.
     */
    [[nodiscard]] static Status make(ErrorCode c, std::string msg, std::string p = {}, std::string sub = {}) {
        Status s;
        s.code = c;
        s.message = std::move(msg);
        s.path = std::move(p);
        s.subsystem = std::move(sub);
        return s;
    }
};

/**
 * @brief A failure code that can never mean success: @p code itself, or eUnknown when it is eOk.
 *
 * Loaders remember the code of their last failure. Building a failed Status from a code that was never set
 * would otherwise produce `Status{eOk, "message"}`, which callers read as success.
 */
[[nodiscard]] constexpr ErrorCode failureCode(ErrorCode code) noexcept {
    return code == ErrorCode::eOk ? ErrorCode::eUnknown : code;
}

/**
 * @struct Result
 * @brief Typed result: value plus status. Use ok() to check success; value is valid when ok().
 */
template<typename T>
struct Result {
    T value{};        //!< The loaded or computed value.
    Status status{};  //!< Status of the operation.
    /** @brief Returns true if the operation succeeded. */
    [[nodiscard]] constexpr bool ok() const noexcept { return status.ok(); }
    explicit constexpr operator bool() const noexcept { return ok(); }
};

}  // namespace io
}  // namespace vne

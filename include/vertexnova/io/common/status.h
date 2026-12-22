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

[[nodiscard]] inline const char* errorCodeName(ErrorCode code) noexcept;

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
     * @brief Creates a status with the given code, message, and optional path and subsystem.
     * @param error_code Error code.
     * @param error_message What went wrong.
     * @param file_path Path the error refers to, if any.
     * @param subsystem_name Component that reports the error, if any.
     */
    [[nodiscard]] static Status create(ErrorCode error_code,
                                       std::string error_message,
                                       std::string file_path = {},
                                       std::string subsystem_name = {}) {
        Status status;
        status.code = error_code;
        status.message = std::move(error_message);
        status.path = std::move(file_path);
        status.subsystem = std::move(subsystem_name);
        return status;
    }

    /**
     * @brief An eOutOfMemory status that never throws: for use inside a std::bad_alloc handler.
     *
     * The code is set first; the message, path and subsystem are added only if there is memory for them.
     */
    [[nodiscard]] static Status createOutOfMemory(const std::string& file_path,
                                                  const char* subsystem_name) noexcept {
        Status status;
        status.code = ErrorCode::eOutOfMemory;
        try {
            status.message = "out of memory";
            status.path = file_path;
            status.subsystem = subsystem_name;
        } catch (...) {  // NOLINT(bugprone-empty-catch): a code-only status is still a correct report
        }
        return status;
    }

    /**
     * @brief One-line description for logs: "[subsystem] message (path) [error name]", or "ok".
     */
    [[nodiscard]] std::string toString() const;  // defined below, after errorCodeName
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

    /**
     * @brief Successful result holding @p v.
     *
     * Builds the Result directly from the moved payload, so @p T may be move-only, const-qualified, or have no
     * default constructor.
     */
    [[nodiscard]] static Result success(T v) { return Result{std::move(v), Status{}}; }

    /**
     * @brief Failed result carrying @p s. A success status is turned into eUnknown so failure never reads as ok.
     * @note The value is default-constructed, so failure() needs a default-constructible @p T.
     */
    [[nodiscard]] static Result failure(Status s) {
        Result r;
        if (s.ok()) {
            s.code = ErrorCode::eUnknown;
        }
        r.status = std::move(s);
        return r;
    }

    /** @brief Returns true if the operation succeeded. */
    [[nodiscard]] constexpr bool ok() const noexcept { return status.ok(); }
    explicit constexpr operator bool() const noexcept { return ok(); }

    /** @brief Access the value; only meaningful when ok(). */
    [[nodiscard]] T& operator*() noexcept { return value; }
    [[nodiscard]] const T& operator*() const noexcept { return value; }
    [[nodiscard]] T* operator->() noexcept { return &value; }
    [[nodiscard]] const T* operator->() const noexcept { return &value; }
};

/** @brief Stable short name of an error code (e.g. "FileNotFound"); "Unknown" for values outside the enum. */
[[nodiscard]] inline const char* errorCodeName(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::eOk:
            return "Ok";
        case ErrorCode::eUnknown:
            return "Unknown";
        case ErrorCode::eInvalidArgument:
            return "InvalidArgument";
        case ErrorCode::eNotImplemented:
            return "NotImplemented";
        case ErrorCode::eOutOfMemory:
            return "OutOfMemory";
        case ErrorCode::eFileNotFound:
            return "FileNotFound";
        case ErrorCode::eFileOpenFailed:
            return "FileOpenFailed";
        case ErrorCode::eFileReadFailed:
            return "FileReadFailed";
        case ErrorCode::eFileWriteFailed:
            return "FileWriteFailed";
        case ErrorCode::ePathInvalid:
            return "PathInvalid";
        case ErrorCode::eUnsupportedFormat:
            return "UnsupportedFormat";
        case ErrorCode::eUnsupportedFeature:
            return "UnsupportedFeature";
        case ErrorCode::eParseError:
            return "ParseError";
        case ErrorCode::eDataCorrupt:
            return "DataCorrupt";
        case ErrorCode::eDataTruncated:
            return "DataTruncated";
        case ErrorCode::eInvalidDimensions:
            return "InvalidDimensions";
        case ErrorCode::eInvalidPixelType:
            return "InvalidPixelType";
        case ErrorCode::eThirdPartyError:
            return "ThirdPartyError";
    }
    return "Unknown";
}

inline std::string Status::toString() const {
    if (ok()) {
        return "ok";
    }
    std::string out;
    if (!subsystem.empty()) {
        out += "[" + subsystem + "] ";
    }
    out += message.empty() ? "failed" : message;
    if (!path.empty()) {
        out += " (" + path + ")";
    }
    out += " [";
    out += errorCodeName(code);
    out += "]";
    return out;
}

}  // namespace io
}  // namespace vne

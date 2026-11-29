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
 * @file stb_image_loader.cpp
 * @brief stb_image based IImageLoader implementation.
 */

#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/common/string_utils.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <new>
#include <string>
#include <system_error>
#include <utility>

namespace vne {
namespace image {

bool StbImageLoader::isExtensionSupported(const std::string& path) {
    std::string ext = vne::io::detail::lowerExtension(path);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".hdr";
}

bool StbImageLoader::canLoad(const vne::io::LoadRequest& request) const {
    if (request.asset_type != vne::io::AssetType::eImage) {
        return false;
    }
    return isExtensionSupported(request.uri);
}

vne::io::LoadResult<Image> StbImageLoader::loadImage(const vne::io::LoadRequest& request) {
    vne::io::LoadResult<Image> result;
    last_error_.clear();
    auto fail = [&](vne::io::ErrorCode code, std::string message) {
        last_error_ = std::move(message);
        result.value = Image{};
        result.status = vne::io::Status::make(code, last_error_, request.uri, "StbImageLoader");
        return result;
    };
    try {
        std::error_code ec;
        if (!std::filesystem::exists(request.uri, ec)) {
            return fail(vne::io::ErrorCode::eFileNotFound, "StbImageLoader: file not found: " + request.uri);
        }
        if (!result.value.loadFromFile(request.uri)) {
            return fail(vne::io::ErrorCode::eParseError, "StbImageLoader: failed to decode image: " + request.uri);
        }
    } catch (const std::bad_alloc&) {
        // Memory is short: report the code first, then try to describe it; a second failure must not escape.
        result.value = Image{};
        result.status = vne::io::Status{};
        result.status.code = vne::io::ErrorCode::eOutOfMemory;
        try {
            last_error_ = "StbImageLoader: out of memory: " + request.uri;
            result.status.message = last_error_;
        } catch (...) {
            last_error_.clear();
        }
        return result;
    }
    result.status = vne::io::Status::okStatus();
    return result;
}

}  // namespace image
}  // namespace vne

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
#include "vertexnova/io/common/paths.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <new>
#include <string>
#include <system_error>
#include <utility>

namespace vne::io::image {

bool StbImageLoader::canLoad(const vne::io::LoadRequest& request) const {
    return request.asset_type == vne::io::AssetType::eImage && isSupportedImagePath(request.uri);
}

vne::io::LoadResult<Image> StbImageLoader::loadImage(const vne::io::LoadRequest& request) {
    return vne::io::image::loadImage(request.uri);
}

}  // namespace vne::io::image

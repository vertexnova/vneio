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
 * @file 11_example.h
 * @brief Example 11: decode a clip and save the first frame as PNG (needs VNEIO_BUILD_VIDEO=ON).
 */

namespace vne::io::examples {

/** Runs the video frames example; returns 0 on success, non-zero on failure. */
[[nodiscard]] int runVideoFramesExample();

}  // namespace vne::io::examples

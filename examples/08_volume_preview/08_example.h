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
 * @file 08_example.h
 * @brief Example 08: load a volume, window it to 8 bits and write slice and projection previews as PNG.
 */

namespace vne::io::examples {

/** Runs the volume preview example; returns 0 on success, non-zero on failure. */
[[nodiscard]] int runVolumePreviewExample();

}  // namespace vne::io::examples

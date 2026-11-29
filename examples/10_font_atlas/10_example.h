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
 * @file 10_example.h
 * @brief Example 10: bake an SDF atlas from a TTF and load an msdf-atlas-gen atlas.
 */

namespace vne::io::examples {

/** Runs the font atlas example; returns 0 on success, non-zero on failure. */
[[nodiscard]] int runFontAtlasExample();

}  // namespace vne::io::examples

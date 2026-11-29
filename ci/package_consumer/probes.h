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
 * @file probes.h
 * @brief Per-component probes for the package consumer; CMake links the real or the "none" implementation.
 */

#include <string>

bool probeFont(const std::string& testdata, std::string& report);
bool probeVideo(const std::string& testdata, std::string& report);

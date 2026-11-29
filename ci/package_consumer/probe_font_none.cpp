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
 * @file probe_font_none.cpp
 * @brief Package consumer: vne::io::font is not part of this install.
 */

#include "probes.h"

bool probeFont(const std::string&, std::string& report) {
    report = "font: not installed";
    return true;
}

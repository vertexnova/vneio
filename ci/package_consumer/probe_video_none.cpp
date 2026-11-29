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
 * @file probe_video_none.cpp
 * @brief Package consumer: vne::io::video is not part of this install.
 */

#include "probes.h"

bool probeVideo(const std::string&, std::string& report) {
    report = "video: not installed";
    return true;
}

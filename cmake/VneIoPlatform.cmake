#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Target platform name, shared with the other VertexNova libraries. A parent project that already set
# VNE_TARGET_PLATFORM keeps its value.
#
# Sets:   VNE_TARGET_PLATFORM  Web, Windows, visionOS, iOS, macOS, Android, Linux or Unknown

if(NOT DEFINED VNE_TARGET_PLATFORM)
    if(EMSCRIPTEN)
        set(VNE_TARGET_PLATFORM "Web")
    elseif(WIN32)
        set(VNE_TARGET_PLATFORM "Windows")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "visionOS")
        set(VNE_TARGET_PLATFORM "visionOS")
    elseif(IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(VNE_TARGET_PLATFORM "iOS")
    elseif(APPLE)
        set(VNE_TARGET_PLATFORM "macOS")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
        set(VNE_TARGET_PLATFORM "Android")
    elseif(UNIX)
        set(VNE_TARGET_PLATFORM "Linux")
    else()
        set(VNE_TARGET_PLATFORM "Unknown")
    endif()
endif()
message(STATUS "VneIo: platform ${VNE_TARGET_PLATFORM}")

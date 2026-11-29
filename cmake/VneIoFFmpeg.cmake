#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   July 2026
#
# Autodoc:   yes
#==============================================================================

# Finds FFmpeg (libavformat, libavcodec, libavutil, libswscale; libavdevice optional, needed for cameras).
# Set FFMPEG_ROOT (CMake variable or environment) to use a specific install.
#
# Sets:
#   VNEIO_FFMPEG_FOUND          TRUE when the required libraries and headers were found
#   VNEIO_FFMPEG_HAS_AVDEVICE   TRUE when libavdevice was found too
#   VNEIO_FFMPEG_INCLUDE_DIR    include directory
#   VNEIO_FFMPEG_LIBRARIES      full paths of the libraries to link
#
# FFmpeg is licensed under the LGPL (or GPL, depending on how it was configured). VneIo only links it, and
# should be linked dynamically so applications can replace the library; see docs/vertexnova/io/vneio.md.

include_guard(GLOBAL)

set(_vneio_ffmpeg_roots "")
foreach(_vneio_ffmpeg_root IN ITEMS "${FFMPEG_ROOT}" "$ENV{FFMPEG_ROOT}")
    if(_vneio_ffmpeg_root AND EXISTS "${_vneio_ffmpeg_root}")
        list(APPEND _vneio_ffmpeg_roots "${_vneio_ffmpeg_root}")
    endif()
endforeach()
if(WIN32)
    foreach(_vneio_ffmpeg_win_root IN ITEMS "C:/ffmpeg" "C:/tools/ffmpeg" "$ENV{ProgramFiles}/ffmpeg")
        if(_vneio_ffmpeg_win_root AND EXISTS "${_vneio_ffmpeg_win_root}")
            list(APPEND _vneio_ffmpeg_roots "${_vneio_ffmpeg_win_root}")
        endif()
    endforeach()
    set(_vneio_ffmpeg_lib_suffixes lib lib/x64)
else()
    list(APPEND _vneio_ffmpeg_roots /opt/homebrew /usr/local /usr)
    set(_vneio_ffmpeg_lib_suffixes lib lib64)
endif()

find_path(VNEIO_FFMPEG_INCLUDE_DIR NAMES libavformat/avformat.h PATHS ${_vneio_ffmpeg_roots} PATH_SUFFIXES include)

set(VNEIO_FFMPEG_LIBRARIES "")
set(_vneio_ffmpeg_libs_ok TRUE)
set(VNEIO_FFMPEG_HAS_AVDEVICE FALSE)
foreach(_comp IN ITEMS avformat avcodec avutil swscale avdevice)
    string(TOUPPER "${_comp}" _comp_upper)
    find_library(VNEIO_FFMPEG_${_comp_upper}_LIBRARY NAMES ${_comp} lib${_comp} PATHS ${_vneio_ffmpeg_roots}
                 PATH_SUFFIXES ${_vneio_ffmpeg_lib_suffixes})
    if(VNEIO_FFMPEG_${_comp_upper}_LIBRARY)
        list(APPEND VNEIO_FFMPEG_LIBRARIES "${VNEIO_FFMPEG_${_comp_upper}_LIBRARY}")
        if(_comp STREQUAL "avdevice")
            set(VNEIO_FFMPEG_HAS_AVDEVICE TRUE)
        endif()
    elseif(NOT _comp STREQUAL "avdevice")
        set(_vneio_ffmpeg_libs_ok FALSE)
    endif()
endforeach()
# libavdevice needs its header as well.
if(VNEIO_FFMPEG_HAS_AVDEVICE AND NOT EXISTS "${VNEIO_FFMPEG_INCLUDE_DIR}/libavdevice/avdevice.h")
    set(VNEIO_FFMPEG_HAS_AVDEVICE FALSE)
endif()

if(VNEIO_FFMPEG_INCLUDE_DIR AND _vneio_ffmpeg_libs_ok)
    set(VNEIO_FFMPEG_FOUND TRUE)
    message(STATUS "VneIo FFmpeg: found (include=${VNEIO_FFMPEG_INCLUDE_DIR}, avdevice=${VNEIO_FFMPEG_HAS_AVDEVICE})")
else()
    set(VNEIO_FFMPEG_FOUND FALSE)
    message(STATUS "VneIo FFmpeg: not found (set FFMPEG_ROOT to an install with libavformat/avcodec/avutil/swscale)")
endif()

mark_as_advanced(VNEIO_FFMPEG_INCLUDE_DIR VNEIO_FFMPEG_AVFORMAT_LIBRARY VNEIO_FFMPEG_AVCODEC_LIBRARY
                 VNEIO_FFMPEG_AVUTIL_LIBRARY VNEIO_FFMPEG_SWSCALE_LIBRARY VNEIO_FFMPEG_AVDEVICE_LIBRARY)

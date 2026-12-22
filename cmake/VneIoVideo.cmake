#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Video backend selection (included only when VNEIO_BUILD_VIDEO is ON). Exactly one backend is compiled,
# chosen here, never by #if in sources:
#   avfoundation  Apple platforms (default there)       web  Emscripten (default there)
#   ffmpeg        everywhere else when FFmpeg is found   null  fails every open
#
# Reads:  VNEIO_VIDEO_BACKEND, VNE_TARGET_PLATFORM
# Sets:   VNEIO_VIDEO_BACKEND_SELECTED (cache), _vneio_video_backend, _vneio_apple,
#         _vneio_video_backend_file (the backend source under src/vertexnova/io/video/),
#         _vneio_camera_file (ffmpeg only: the camera source), plus the VNEIO_FFMPEG_* results of VneIoFFmpeg

set(_vneio_apple FALSE)
if(VNE_TARGET_PLATFORM STREQUAL "macOS" OR VNE_TARGET_PLATFORM STREQUAL "iOS" OR VNE_TARGET_PLATFORM STREQUAL "visionOS")
    set(_vneio_apple TRUE)
endif()
set(_vneio_video_backend "${VNEIO_VIDEO_BACKEND}")
if(_vneio_video_backend STREQUAL "ffmpeg" OR _vneio_video_backend STREQUAL "auto")
    # FFmpeg is only searched when it can be used.
    if(NOT EMSCRIPTEN AND NOT (_vneio_apple AND _vneio_video_backend STREQUAL "auto"))
        include(VneIoFFmpeg)
    endif()
endif()
if(_vneio_video_backend STREQUAL "auto")
    if(EMSCRIPTEN)
        set(_vneio_video_backend web)
    elseif(_vneio_apple)
        set(_vneio_video_backend avfoundation)
    elseif(VNEIO_FFMPEG_FOUND)
        set(_vneio_video_backend ffmpeg)
    else()
        set(_vneio_video_backend null)
        message(STATUS "VneIo video: FFmpeg not found; the video component will use the null backend")
    endif()
endif()
if(_vneio_video_backend STREQUAL "ffmpeg" AND NOT VNEIO_FFMPEG_FOUND)
    message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=ffmpeg but FFmpeg was not found (set FFMPEG_ROOT).")
endif()
if(_vneio_video_backend STREQUAL "avfoundation" AND NOT _vneio_apple)
    message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=avfoundation needs an Apple platform.")
endif()
if(_vneio_video_backend STREQUAL "web" AND NOT EMSCRIPTEN)
    message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=web needs Emscripten.")
endif()
if(NOT _vneio_video_backend MATCHES "^(ffmpeg|avfoundation|web|null)$")
    message(FATAL_ERROR "VNEIO_VIDEO_BACKEND must be auto, ffmpeg, avfoundation, web or null. Got: ${VNEIO_VIDEO_BACKEND}")
endif()
message(STATUS "VneIo video: backend ${_vneio_video_backend}")
set(VNEIO_VIDEO_BACKEND_SELECTED "${_vneio_video_backend}" CACHE INTERNAL "Video backend compiled into vneio_video")

# null_video_source.cpp is always built; exactly one backend file defines createVideoSource().
set(_vneio_video_backend_file_ffmpeg ffmpeg_video_source.cpp)
set(_vneio_video_backend_file_avfoundation avfoundation_video_source.mm)
set(_vneio_video_backend_file_web web_video_source.cpp)
set(_vneio_video_backend_file_null null_video_backend.cpp)
set(_vneio_video_backend_file "${_vneio_video_backend_file_${_vneio_video_backend}}")
if(_vneio_video_backend STREQUAL "avfoundation")
    # Enabled here, in the top directory, so the language exists before src/ adds the .mm source.
    enable_language(OBJCXX)
endif()
if(_vneio_video_backend STREQUAL "ffmpeg")
    # Cameras go through a libavdevice input, one file per platform; without libavdevice there are none.
    set(_vneio_camera_file ffmpeg_camera_null.cpp)
    if(VNEIO_FFMPEG_HAS_AVDEVICE)
        if(WIN32)
            set(_vneio_camera_file ffmpeg_camera_dshow.cpp)
        elseif(_vneio_apple)
            set(_vneio_camera_file ffmpeg_camera_avfoundation.cpp)
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(_vneio_camera_file ffmpeg_camera_v4l2.cpp)
        endif()
    endif()
    message(STATUS "VneIo video: FFmpeg cameras via ${_vneio_camera_file}")
endif()

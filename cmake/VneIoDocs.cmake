#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# API documentation target vneio_doc_doxygen (top-level builds with VNEIO_BUILD_DOCS=ON only).
# scripts/tools/generate-docs.sh configures with -DVNEIO_BUILD_DOCS=ON and builds this target.
#
# vneio has its own option and target name: the vnecmake Doxygen module keys on ENABLE_DOXYGEN, which the
# embedded vnelogging reads too, so both would define doc_doxygen.

if(VNEIO_BUILD_DOCS AND _VNEIO_IS_TOP_LEVEL)
    find_package(Doxygen REQUIRED)
    if(DOXYGEN_DOT_FOUND)
        set(DOXYGEN_HAVE_DOT YES)
    else()
        set(DOXYGEN_HAVE_DOT NO)
    endif()
    configure_file("${VNEIO_ROOT}/docs/doxyfile.in" "${CMAKE_CURRENT_BINARY_DIR}/vneio_doxyfile" @ONLY)
    add_custom_target(vneio_doc_doxygen
        COMMAND ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/vneio_doxyfile"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating VneIo API documentation with Doxygen"
        VERBATIM)
endif()

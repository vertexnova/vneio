#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   April 2026
 *
 * Autodoc:   yes
 * ----------------------------------------------------------------------
 */

/**
 * @file export.h
 * @brief `VNEIO_API` — symbol export/import for shared-library builds.
 *
 * CMake defines @c VNEIO_BUILDING_DLL while compiling a shared VneIo component and @c VNEIO_DLL for code that
 * links one. Static builds define neither, so the macro is empty. On Unix, shared VneIo builds use hidden
 * visibility, and @c VNEIO_API marks what is exported. This is the only VneIo header with preprocessor
 * conditionals: everything else is chosen by CMake compiling different files.
 */

#if defined(_WIN32)
#if defined(VNEIO_BUILDING_DLL)
#define VNEIO_API __declspec(dllexport)
#elif defined(VNEIO_DLL)
#define VNEIO_API __declspec(dllimport)
#else
#define VNEIO_API
#endif
#elif defined(VNEIO_BUILDING_DLL)
#define VNEIO_API __attribute__((visibility("default")))
#else
#define VNEIO_API
#endif

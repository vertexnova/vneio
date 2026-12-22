# vneio CMake modules

These are the project-specific CMake helpers for [vneio](../README.md). The shared VertexNova modules (`ProjectWarnings`, `FindCoverage`, ...) live in the [vnecmake](vnecmake/README.md) submodule under `cmake/vnecmake/modules/`.

## Include order

The root `CMakeLists.txt` sets up the project and paths, then loads the modules in this order. Each module uses only what the modules before it set.

```text
project(vneio), paths, GitSubmodule (VNEIO_UPDATE_SUBMODULES only)
  -> VneIoOptions          library type, options, presets, coverage and sanitizers
  -> VneIoPlatform         VNE_TARGET_PLATFORM
  -> VneIoDocs             vneio_doc_doxygen (VNEIO_BUILD_DOCS only)
  -> VneIoTargetHelpers    VneIoWarnings, vneio_configure_component()
  -> GNUInstallDirs, version.h
  -> VneIoDeps             vnecommon, vnelogging, Threads, Assimp, zlib, stb_image, NrrdIO
  -> VneIoVideo            video backend selection (VNEIO_BUILD_VIDEO only)
       -> VneIoFFmpeg      FFmpeg lookup (ffmpeg or auto backend)
  -> src/                  component libraries
  -> tests/, examples/
  -> VneIoInstall          install rules and find_package(VneIo) config
```

## Modules

| Module | Role |
|--------|------|
| `VneIoOptions.cmake` | `VNEIO_LIB_TYPE` (sets `_VNEIO_LIB_KIND`), every `VNEIO_*` option, the `VNEIO_DEV` / `VNEIO_CI` presets, iOS signing under CI, and coverage and sanitizer flags (top-level builds only). |
| `VneIoPlatform.cmake` | Sets `VNE_TARGET_PLATFORM` (`Web`, `Windows`, `visionOS`, `iOS`, `macOS`, `Android`, `Linux`) unless a parent project already set it. |
| `VneIoDocs.cmake` | The `vneio_doc_doxygen` target, built from `docs/doxyfile.in`. |
| `VneIoTargetHelpers.cmake` | The `VneIoWarnings` interface (`vne::io::Warnings`), `vneio_configure_component(<target> <export-name>)`, `vneio_target_suppress_external_warnings(<target>)` and `_vneio_link_or_merge(<target> <dep>)`. |
| `VneIoDeps.cmake` | Adds each dependency from the parent project if it already defines the target, otherwise from `deps/`, otherwise from `find_package`. Sets `VNEIO_ASSIMP_TARGET`, `VNEIO_STB_TARGET`, `VNEIO_NRRDIO_TARGET` and the zlib choice. |
| `VneIoVideo.cmake` | Resolves `VNEIO_VIDEO_BACKEND` to one backend, sets `VNEIO_VIDEO_BACKEND_SELECTED`, and picks the backend and FFmpeg camera source files. |
| `VneIoFFmpeg.cmake` | Finds FFmpeg (`FFMPEG_ROOT`), sets `VNEIO_FFMPEG_*`, and defines `vneio_stage_ffmpeg_runtime(<target>)`, which copies the DLLs on Windows. |
| `VneIoInstall.cmake` | Installs the libraries, headers, `version.h`, `VneIoTargets.cmake`, `VneIoConfig.cmake` and its version file, the FFmpeg DLLs on Windows, and LICENSE / CHANGELOG.md. |
| `VneIoConfig.cmake.in` | Template for the installed package config. It finds zlib and Assimp first when a static build needs them. |
| `GitSubmodule.cmake` | Optional `git submodule update` at configure time. |
| `version.h.in` | Template for the public `vertexnova/io/version.h`. |

[src/CMakeLists.txt](../src/CMakeLists.txt) defines the targets:

| Target | Alias | Built when |
|--------|-------|------------|
| `vneio_mesh` | `vne::io::mesh` | `VNEIO_BUILD_MESH` is ON and Assimp was found |
| `vneio_image` | `vne::io::image` | `VNEIO_BUILD_IMAGE` is ON. One library for image and volume; it has separate source lists for image, volume and common. |
| `vneio_font` | `vne::io::font` | `VNEIO_BUILD_FONT` is ON and `vneio_image` exists |
| `vneio_video` | `vne::io::video` | `VNEIO_BUILD_VIDEO` is ON |
| `vneio_asset_io` | `vne::io::AssetIO` | both `vneio_mesh` and `vneio_image` exist |
| `vneio` | `vne::io` | always; an INTERFACE target that links every component that was built |

Each target lists its headers next to its sources, so IDEs such as Qt Creator show them. To add a file, add its `.cpp` and `.h` to the list of the target it belongs to.

## Cache options

| Option | Default | Description |
|--------|---------|-------------|
| `VNEIO_LIB_TYPE` | `static` | `static` or `shared`, for every component library. |
| `VNEIO_BUILD_MESH` | ON | Mesh component (Assimp: OBJ, STL, PLY, glTF). |
| `VNEIO_BUILD_USD` | ON in dev builds, else OFF | USD import via Assimp + tinyusdz. Network access is needed at first configure. |
| `VNEIO_BUILD_IMAGE` | ON | Image and volume component. |
| `VNEIO_BUILD_FONT` | ON | Font component. Needs the image component. |
| `VNEIO_BUILD_VIDEO` | ON in dev builds, else OFF | Video component. |
| `VNEIO_VIDEO_BACKEND` | `auto` | `auto`, `ffmpeg`, `avfoundation`, `web` or `null`. |
| `VNEIO_BUILD_TESTS` | OFF | GoogleTest suite. Needs mesh and image. |
| `VNEIO_BUILD_EXAMPLES` | OFF | Headless example programs. |
| `VNEIO_DEV` | ON when top-level | Forces tests and examples ON. |
| `VNEIO_CI` | OFF | Forces `VNEIO_DEV` and examples OFF. |
| `VNEIO_SKIP_INSTALL` | OFF | No install rules, also for the internal deps vneio adds. |
| `VNEIO_BUILD_DOCS` | OFF | Adds `vneio_doc_doxygen`. Top-level only. |
| `VNEIO_UPDATE_SUBMODULES` | OFF | Runs `git submodule update` at configure time. Top-level only. |
| `ENABLE_COVERAGE` | OFF | gcov/lcov instrumentation of vneio's own components; examples OFF. Top-level only. |
| `ENABLE_ASAN` | OFF | AddressSanitizer + UBSan (GCC/Clang, not Windows). Top-level only. |
| `ENABLE_TSAN` | OFF | ThreadSanitizer (GCC/Clang, not Windows; not with ASan or coverage). Top-level only. |

Other inputs: `FFMPEG_ROOT` (an FFmpeg install), `VNEIO_DEPS_INTERNAL_DIR` (where vnecommon and vnelogging live; default `deps/internal`) and `VNE_TARGET_PLATFORM`.

## Platform notes

| Platform | `auto` video backend | zlib |
|----------|----------------------|------|
| Linux | FFmpeg when found (V4L2 cameras with libavdevice), else null | system ZLIB or Assimp's `zlibstatic` |
| Windows | FFmpeg when found (DirectShow cameras), else null; DLLs are staged and installed | system ZLIB or Assimp's `zlibstatic` |
| macOS, iOS, visionOS | AVFoundation | system ZLIB or Assimp's `zlibstatic` |
| Web (Emscripten) | web (HTML video element) | Emscripten port (`-sUSE_ZLIB=1`) |

Without zlib, `src/vertexnova/io/archive/gzip_null.cpp` is compiled and gzip volumes are reported as unsupported. Sources never use `#if` for these choices: CMake compiles a different file.

## Stable names

vnerhi (`cmake/VneRhiDeps.cmake`) and vnegfx (`cmake/VneGfxDeps.cmake`) add vneio as a subproject. They set the `VNEIO_*` options and use the `vne::io*` aliases and the target names `vneio_mesh`, `vneio_image`, `stb_image`, `NrrdIO`, `assimp` and `zlibstatic`. Keep these names unchanged. A second `add_subdirectory` of vneio in the same build reuses the first one.

<p align="center">
  <img src="icons/vertexnova_logo_medallion_with_text.svg" alt="VertexNova I/O" width="320"/>
</p>

<p align="center">
  <strong>Mesh, image, volume, font and video I/O library for the VertexNova samples, tools and tests</strong>
</p>

<p align="center">
  <a href="https://github.com/vertexnova/vneio/actions/workflows/ci.yml">
    <img src="https://github.com/vertexnova/vneio/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"/>
  </a>
  <a href="https://codecov.io/gh/vertexnova/vneio">
    <img src="https://codecov.io/gh/vertexnova/vneio/branch/main/graph/badge.svg" alt="Coverage"/>
  </a>
  <img src="https://img.shields.io/badge/C%2B%2B-20-blue.svg" alt="C++ Standard"/>
  <img src="https://img.shields.io/badge/license-Apache%202.0-green.svg" alt="License"/>
</p>

---

## About

**vneio** is a C++20 library for CPU-side asset I/O. It decodes meshes, images, 3D volumes, font atlases and video frames into plain C++ types (`Mesh`, `Image`, `Volume`, `FontAtlas`, `VideoFrame`) whose buffers can be uploaded to a GPU or processed directly. Each component builds and links separately, and every operation reports errors through a typed `Status`.

vneio depends only on **vnelogging** and **vnecommon**, which use the same `deps/internal` layout as other VertexNova repositories.

## Features

- **Mesh** - `loadMesh()` imports OBJ, STL, PLY and glTF / GLB (and USD with `VNEIO_BUILD_USD`) through [Assimp](https://github.com/assimp/assimp) into an indexed `Mesh` with submeshes, materials and bounds. `MeshLoadOptions` controls triangulation, normal and tangent generation, UV flip, winding, barycentrics and unit-sphere normalization. `exportObj()` writes OBJ + MTL. These importers are those of the vendored Assimp build; when a parent project provides its own `assimp` target, that target's configuration determines the available formats, including glTF/GLB and USD.
- **Image** - `loadImage()` and `loadImageRgba8()` read PNG, JPG, BMP, TGA and HDR through [stb_image](https://github.com/nothings/stb); `saveImage()` writes PNG, JPG, BMP and TGA. `Image` provides resize, vertical flip, channel conversion and direct pixel access.
- **Volume** - `loadVolume()` reads NRRD (through [Teem NrrdIO](https://teem.sourceforge.net/nrrd/lib.html)), MetaImage, `.tar`/`.tar.gz` slice stacks and `.bin-gz` dense grids, selecting the reader from the path. The result carries full spatial metadata: dims, spacing, origin, direction matrix, anatomical space and pixel type. `loadNrrd()`, `loadMhd()`, `loadTarSliceVolume()` and `loadGzipFlatVolume()` read a single format each, and `exportNrrd()` / `exportMhd()` write attached, detached or inline data.
- **Font** - `loadMsdfAtlas()` loads [msdf-atlas-gen](https://github.com/Chlumsky/msdf-atlas-gen) JSON + PNG output with glyph metrics and kerning. `generateSdfAtlas()` bakes a TTF/OTF into a signed-distance-field atlas at run time with stb_truetype; use it with trusted fonts.
- **Video** - `IVideoSource` decodes files and captures cameras into RGBA8 frames through a non-blocking `pollFrame()`, with camera enumeration (`listCameras()`, `openCameraDevice(id)`). CMake selects one backend per platform: FFmpeg on Linux (V4L2) and Windows (DirectShow), AVFoundation on Apple platforms, the HTML video element on Emscripten. Enabled with `VNEIO_BUILD_VIDEO` (default ON in dev builds); FFmpeg is linked dynamically (LGPL).
- **Processing helpers** - `Image::convertChannels`; `volume_utils.h` for value ranges, 8-bit windowing and archive lookup (layouts of sample datasets such as Stanford CThead are in the examples); `mesh_utils.h` for crease-angle normal smoothing, per-material extraction and bounds.
- **Validated input** - Volume headers and archives are validated before allocation: overflow-safe size arithmetic, a 4 GiB cap, same-folder sidecar files and bounded decompression.
- **Optional registry** - `AssetIO` routes a `LoadRequest` to registered `StbImageLoader`, `AssimpLoader` and `VolumeFileLoader` adapters by asset type and extension.
- **Error model** - Loaders return `Result<T>` (value plus `Status`: stable `ErrorCode`, message, path, subsystem); writers return `Status`. Loaders are stateless and thread-safe; decode and allocation failures are reported in the `Result` (exceptions: `loadVolume()` can propagate `std::bad_alloc` while classifying the path, and `AssetIO` can propagate it while building the error message for a request that no loader accepts).
- **Platforms** - Linux, macOS, Windows, iOS / visionOS, Android and WebAssembly.

System, class, component, and runtime pipeline diagrams live in [Architecture & usage](docs/vertexnova/io/vneio.md) (sources under [`docs/vertexnova/io/diagrams/`](docs/vertexnova/io/diagrams/)).

## Installation

### Option 1: Git Submodule (Recommended)

```bash
git submodule add https://github.com/vertexnova/vneio.git deps/vneio
git submodule update --init --recursive deps/vneio
```

In your `CMakeLists.txt`:

```cmake
add_subdirectory(deps/vneio)
target_link_libraries(your_target PRIVATE vne::io)
# Or selectively: vne::io::mesh, vne::io::image, vne::io::font, vne::io::video, vne::io::AssetIO
```

Multiple `add_subdirectory` calls for vneio in one build (for example through two dependent libraries) resolve to a
single instance. An existing `vne::logging` target in the parent project is reused.

### Option 2: FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(
    vneio
    GIT_REPOSITORY https://github.com/vertexnova/vneio.git
    GIT_TAG main
)
set(VNEIO_BUILD_EXAMPLES OFF)
FetchContent_MakeAvailable(vneio)
target_link_libraries(your_target PRIVATE vne::io)
```

### Option 3: System Install

```bash
git clone --recursive https://github.com/vertexnova/vneio.git
cd vneio
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
cmake --install build
```

Then, from another project:

```cmake
find_package(VneIo 1.8 REQUIRED)
target_link_libraries(your_target PRIVATE vne::io)   # or vne::io::mesh, vne::io::image, ...
```

The installed package also provides VneLogging (vneio's logging dependency). Static installs additionally install
Assimp and look for ZLIB; a static install built with FFmpeg video support records the FFmpeg libraries it was built
with, so it is not relocatable to a machine with FFmpeg elsewhere. `-DVNEIO_SKIP_INSTALL=ON` omits all install rules
(for use as a subproject). `ci/package_consumer` is a minimal consumer that CI builds against an installed prefix.

## Building

```bash
git clone --recursive https://github.com/vertexnova/vneio.git
cd vneio
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

For local development (examples + tests enabled):

```bash
cmake -B build -DVNEIO_DEV=ON
cmake --build build
```

### Build scripts

`scripts/` has one script per platform, all with the same options (`-t` build type, `-a` action, `-l` library type,
`--dev`, `--with-tests`, `--no-mesh`, `--with-video`, `-D<var>=<val>`, `-clean`, `-h`):

| Script | Platform |
|--------|----------|
| `build_linux.sh`, `build_macos.sh` | Linux (GCC or Clang), macOS (optional Xcode project) |
| `build_windows.sh`, `build_windows.py` | Windows with whichever Visual Studio CMake finds |
| `build_ios.sh`, `build_visionos.sh`, `build_android.sh` | Apple mobile / headset, Android NDK |
| `build_wasm.sh` | WebAssembly (Emscripten) |

```bash
./scripts/build_macos.sh -t Debug -a test --dev          # configure, build, run the tests
./scripts/build_linux.sh -t Release -l shared --with-video
./scripts/format.sh --check                              # the CI format gate (needs clang-format 17)
./scripts/ci/check_sources.sh                            # no #if in sources, banners, ASCII text
./scripts/tools/generate-docs.sh --api-only              # Doxygen API docs
```

Details, the CI helpers and the tools are in [scripts/README.md](scripts/README.md).

### CMake Options

| Option | Default | Description |
|--------|---------|-------------|
| `VNEIO_BUILD_MESH` | `ON` | Build mesh component (requires Assimp) |
| `VNEIO_BUILD_IMAGE` | `ON` | Build image + volume component (stb_image + NrrdIO) |
| `VNEIO_BUILD_FONT` | `ON` | Build the font component (needs the image component) |
| `VNEIO_BUILD_VIDEO` | `ON` in dev builds, else `OFF` | Build the video component (needs a platform backend, see below; falls back to the null backend) |
| `VNEIO_VIDEO_BACKEND` | `auto` | `auto`, `ffmpeg`, `avfoundation`, `web` or `null`. `auto` = AVFoundation on Apple, web on Emscripten, FFmpeg if found elsewhere, else null. `FFMPEG_ROOT` selects an FFmpeg install |
| `VNEIO_BUILD_USD` | `ON` in dev builds, else `OFF` | USD import (`.usd/.usda/.usdc/.usdz`) via Assimp + tinyusdz; needs network at first configure |
| `VNEIO_SKIP_INSTALL` | `OFF` | Generate no install rules (also for the internal deps vneio adds) |
| `VNEIO_BUILD_TESTS` | `OFF` | Build unit tests (GoogleTest) |
| `VNEIO_BUILD_EXAMPLES` | `OFF` | Build headless example programs |
| `VNEIO_DEV` | `ON` (top-level) | Dev preset: tests and examples ON; with `VNEIO_CI=OFF` it also makes video and USD default to ON (defaults only: an existing cache value or `-D` wins, so either can be switched off) |
| `VNEIO_CI` | `OFF` | CI preset: tests ON, examples OFF |
| `VNEIO_LIB_TYPE` | `static` | Library type: `static` or `shared` |
| `VNEIO_BUILD_DOCS` | `OFF` | Add the `vneio_doc_doxygen` target (API docs; top-level only). `scripts/tools/generate-docs.sh` uses it |
| `ENABLE_COVERAGE` | `OFF` | Enable code coverage reporting |
| `ENABLE_ASAN` | `OFF` | AddressSanitizer + UBSan (GCC/Clang, Linux/macOS; top-level only) |
| `ENABLE_TSAN` | `OFF` | ThreadSanitizer (GCC/Clang, Linux/macOS; top-level only; not with ASan) |

`Image::resize` always uses stb_image_resize2 (the old `VNEIO_USE_STB_IMAGE_RESIZE` option is gone).

## Library type

Default is **`static`** (`VNEIO_LIB_TYPE=static`). Use **`shared`** for separate dylibs/DLLs. vneio links `vne::logging` like any other dependency, and its library type follows `VNEIO_LIB_TYPE`, so a shared build has a single logger that the application configures. In-tree Assimp is always built static; a shared vneio embeds it.

## Using vneio from vnerhi, vnegfx and other VertexNova libraries

vneio keeps what those projects set and reference: the `VNEIO_*` cache options (`VNEIO_CI`, `VNEIO_DEV`, `VNEIO_LIB_TYPE`, `VNEIO_BUILD_TESTS`, `VNEIO_BUILD_EXAMPLES`, `VNEIO_BUILD_MESH`, `VNEIO_BUILD_IMAGE`, `VNEIO_BUILD_USD`, `VNEIO_DEPS_INTERNAL_DIR`), the aliases `vne::io`, `vne::io::mesh`, `vne::io::image`, and the targets `vneio_mesh`, `vneio_image`, `stb_image`, `NrrdIO`, `assimp`, `zlibstatic`. Moving from 1.8 to 1.9 needs source changes, though: `vne::image` and `vne::mesh` became `vne::io::image`, `vne::io::volume` and `vne::io::mesh`, the volume headers moved from `image/` to `volume/`, the per-format loader classes (`NrrdLoader`, `MhdLoader`, ...) became free functions (`loadNrrd`, `loadMhd`, `loadVolume`, ...), and the DICOM interfaces were removed. A library then switches to the new vneio by moving its `deps/internal/vneio` submodule pointer. To try a local checkout first, replace that submodule directory with a symlink to your vneio clone and undo it with `git submodule update --force`.

## Quick Start

Loaders are free functions that return `vne::io::Result<T>` (the value plus a `Status`); writers return a `Status`.
They hold no state, so they are safe to call from several threads.

### Mesh

```cpp
#include <vertexnova/io/mesh/assimp_loader.h>

vne::io::mesh::MeshLoadOptions options;
options.generate_barycentrics = true;
auto mesh = vne::io::mesh::loadMesh("model.obj", options);
if (!mesh.ok()) {
    std::cerr << mesh.status.toString() << "\n";   // "[AssimpLoader] ... (model.obj) [eFileNotFound]"
}
// mesh->vertices, mesh->indices, mesh->parts, mesh->materials
```

### Image

```cpp
#include <vertexnova/io/image/image.h>

auto img = vne::io::image::loadImageRgba8("texture.png");   // 4 channels, top row first: ready for upload
if (img.ok()) {
    const std::uint8_t* pixels = img->getData();
}
vne::io::Status saved = vne::io::image::saveImage("copy.jpg", *img, vne::io::image::ImageFormat::eJpg);
```

### Volume

```cpp
#include <vertexnova/io/volume/volume_file_loader.h>
#include <vertexnova/io/volume/volume_exporter.h>

// NRRD, MetaImage, .tar/.tar.gz slice stacks and .bin-gz dense grids, picked by the path.
auto vol = vne::io::volume::loadVolume("scan.nrrd");
if (vol.ok()) {
    vne::io::Status st = vne::io::volume::exportMhd("scan.mha", *vol, {.inline_data = true});
}
```

### Helpers

```cpp
#include <vertexnova/io/volume/volume_utils.h>
#include <vertexnova/io/mesh/mesh_utils.h>

// Volume: value range, window to 8 bits for a preview, find a .tar or .tar.gz sibling.
auto range  = vne::io::volume::computeValueRange(*vol);               // std::optional<ValueRange>
auto bytes  = vne::io::volume::autoWindowToUint8(*vol);               // one byte per voxel
auto path   = vne::io::volume::resolveVolumeArchiveVariant("head.tar.gz");

// Mesh: smooth normals below a crease angle, split by material.
vne::io::mesh::smoothNormals(*mesh, 60.0F);
vne::io::mesh::Mesh glass = vne::io::mesh::extractMaterial(*mesh, "glass");
```

### Font

```cpp
#include <vertexnova/io/font/msdf_atlas_loader.h>
#include <vertexnova/io/font/sdf_atlas_generator.h>

// A pre-generated msdf-atlas-gen atlas (JSON + PNG) ...
auto atlas = vne::io::font::loadMsdfAtlas("roboto.json", "roboto.png");
// ... or generate an SDF atlas from a trusted TTF at run time.
auto sdf = vne::io::font::generateSdfAtlasFromFile("karla.ttf");
if (sdf.ok()) {
    const auto* glyph = sdf->findGlyph('A');   // advance, plane and atlas bounds
    // sdf->pixels: top row first, ready for upload; sdf->toImage() for a PNG
}
```

### Video (`VNEIO_BUILD_VIDEO=ON`)

```cpp
#include <vertexnova/io/video/video_source.h>

auto video = vne::io::video::createVideoSource();   // backend: vne::io::video::videoBackendName()
video->openFile("clip.mp4");

// Call this once per frame from your update/render callback. pollFrame() never blocks,
// so do not spin on it in a tight loop.
void update() {
    if (auto frame = video->pollFrame()) {          // RGBA8, top row first
        // frame->width, frame->height, frame->rgba, frame->timestamp_s
    }
}

// Cameras: list them for a picker, then open one (or openCamera() for the first that works).
for (const auto& camera : video->listCameras()) { /* camera.name, camera.id */ }
video->openCameraDevice(chosen_id);
```

### Unified registry

```cpp
#include <vertexnova/io/vneio.h>

vne::io::AssetIO io;   // register during setup; loads may then run from several threads
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());
io.registerImageLoader(std::make_unique<vne::io::image::StbImageLoader>());
io.registerVolumeLoader(std::make_unique<vne::io::volume::VolumeFileLoader>());

auto mesh  = io.loadMesh(vne::io::LoadRequest{vne::io::AssetType::eMesh,  "robot.glb"});
auto image = io.loadImage(vne::io::LoadRequest{vne::io::AssetType::eImage, "albedo.png"});
```

See [examples/README.md](examples/README.md) for the numbered examples.

## Examples (headless)

All examples are **headless** (no window or GPU required). Each takes an optional input path and defaults to a file under `testdata/`.

| Example | Description |
|---------|-------------|
| [01_library_info](examples/01_library_info.cpp) | Library version, which module accepts which path, error codes |
| [02_load_image](examples/02_load_image.cpp) | Load as RGBA8, resize, convert channels, save in every format |
| [03_load_volume](examples/03_load_volume.cpp) | `loadVolume` for NRRD, MetaImage, tar slice stacks and gzip grids |
| [04_export_volume](examples/04_export_volume.cpp) | Export NRRD and MetaImage in every layout and reload each file |
| [05_load_mesh](examples/05_load_mesh.cpp) | `loadMesh` with default and tuned options |
| [06_asset_io](examples/06_asset_io.cpp) | One `AssetIO` registry for images, meshes and volumes |
| [07_volume_windowing](examples/07_volume_windowing.cpp) | Window to 8 bits; mid-slices and a maximum-intensity projection as PNG |
| [08_mesh_processing](examples/08_mesh_processing.cpp) | Smooth normals, split by material, export OBJ |
| [09_font_atlas](examples/09_font_atlas.cpp) | Generate an SDF atlas from a TTF; load an msdf-atlas-gen atlas |
| [10_video_frames](examples/10_video_frames.cpp) | Poll frames from a clip and save one as PNG (`VNEIO_BUILD_VIDEO=ON`) |

Examples write their output (PNG previews, OBJ) under `VNEIO_TEST_OUTPUT_DIR` (`<build>/test_output`). Build them with:

```bash
cmake -B build -DVNEIO_BUILD_EXAMPLES=ON
cmake --build build
```

## Testing

```bash
cmake -B build -DVNEIO_DEV=ON
cmake --build build
ctest --test-dir build --output-on-failure      # or ./scripts/build_macos.sh -a test --dev
```

The GoogleTest suite (about 250 tests, 300 with the FFmpeg video backend) covers every loader, the registry and the helpers. Besides
example-based tests it has seeded property tests (round trips for every pixel type and export mode, differential tests
against independently built archives), a mutation fuzzer for volume headers, and hostile-input cases: overflowing
dimensions, path traversal, decompression bombs, truncated archives and fonts. Missing fixtures are failures, not
skips (they are committed under [`testdata/`](testdata/README.md)). Tests for optional features (USD, video) are added
by CMake only when the feature is built. CI also runs the suite under ASan/UBSan and TSan, checks coverage, builds
with clang-tidy, and installs the package and builds `ci/package_consumer` against it.

## Documentation

- [Architecture & usage](docs/vertexnova/io/vneio.md) - Module design, diagrams, integration, and build configuration.
- [API documentation](docs/README.md) - Doxygen: `./scripts/tools/generate-docs.sh --api-only` (CMake target `vneio_doc_doxygen`, option `VNEIO_BUILD_DOCS`).
- [Scripts](scripts/README.md) - Build, format, CI and docs scripts.
- [CONTRIBUTING.md](CONTRIBUTING.md) - Contribution guidelines.
- [CODING_GUIDELINES.md](CODING_GUIDELINES.md) - Project conventions (aligned with other VertexNova libraries).

## Prebuilt binaries (GitHub Releases)

Each tagged release publishes install trees as `vneio-v{VERSION}-{platform}.tar.gz`.

| `platform` | Contents |
|------------|----------|
| `linux-gcc` | Shared library, headers, LICENSE, CHANGELOG |
| `macos` | Shared library, headers, LICENSE, CHANGELOG |
| `windows` | Shared library / DLL, headers, LICENSE, CHANGELOG |
| `web-emscripten` | Static Emscripten build (mesh disabled), headers, LICENSE, CHANGELOG |
| `android` | Shared library (arm64-v8a), headers, LICENSE, CHANGELOG |

## Platform Support

| Platform | Status | Notes |
|----------|--------|-------|
| Linux | Supported | GCC 10+, Clang 10+; video through FFmpeg |
| macOS | Supported | Xcode 12+, Apple Clang; video through AVFoundation |
| Windows | Supported | MSVC 2019+ (any installed Visual Studio); video through FFmpeg |
| iOS / visionOS | Built in CI | `build_ios.sh`, `build_visionos.sh`; no prebuilt release |
| Web (Emscripten) | Supported | Static build, mesh off; video through the HTML video element |
| Android | Experimental | `build_android.sh`; prebuilt arm64-v8a release |

## Requirements

- **C++20**
- **CMake** 3.16+
- **Compiler**: GCC 10+, Clang 10+, MSVC 2019+
- **[Assimp](https://github.com/assimp/assimp)** (mesh component; submodule or system install)
- **[NrrdIO](https://teem.sourceforge.net/nrrd/lib.html)** (image/volume component; submodule or system install)
- **[stb_image](https://github.com/nothings/stb)**, **stb_truetype** and **[RapidJSON](https://rapidjson.org/)** (image and font components; vendored under `deps/external`)
- **[FFmpeg](https://ffmpeg.org/)** (optional, video component on Linux/Windows; LGPL, link dynamically)
- **clang-format 17** (formatting only; `brew install llvm@17` on macOS)
- **Google Test** (tests; vendored via `deps/external/googletest`)
- **[vnecommon](https://github.com/vertexnova/vnecommon)** (common utilities and shared infrastructure)
- **[vnelogging](https://github.com/vertexnova/vnelogging)** (logging utilities)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), and [CODING_GUIDELINES.md](CODING_GUIDELINES.md). PRs use [.github/PULL_REQUEST_TEMPLATE.md](.github/PULL_REQUEST_TEMPLATE.md); releases and changelog are driven by [release-please](https://github.com/googleapis/release-please) (Conventional Commits).

## License

Apache License 2.0 - see [LICENSE](LICENSE) for details.

---

<p align="center">
  Part of the <a href="https://github.com/vertexnova">VertexNova</a> project
</p>

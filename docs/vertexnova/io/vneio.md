# VertexNova I/O

## Overview

The **VertexNova I/O** library (`vneio`) provides modular, production-ready asset loading and exporting for 3D meshes, 2D images, 3D medical volumes, font atlases and video frames, plus the `IDicomLoader` interface for DICOM series. It is structured like other VertexNova libraries (**vneevents**, **vnelogging**, **vnemath**) and makes no assumptions about windowing, rendering, or GPU state - all operations are CPU-side and headless.

**Characteristics:**

- **Component-modular** - Mesh, Image/Volume, Font, Video and DICOM subsystems are independently buildable (`VNEIO_BUILD_MESH`, `VNEIO_BUILD_IMAGE`, `VNEIO_BUILD_FONT`, `VNEIO_BUILD_VIDEO`). Link only what you need via `vne::io::mesh`, `vne::io::image`, `vne::io::font`, `vne::io::video`, or the aggregate `vne::io`.
- **Stable error model** - Every load returns a `LoadResult<T>` carrying a `Status` with a stable `ErrorCode` enum, message, file path, and subsystem string. No exceptions required.
- **Single entry point** - `AssetIO` is the canonical API. Register loaders once, then call `loadMesh` / `loadImage` / `loadVolume` / `loadDicomSeries`. The registry routes each `LoadRequest` to the first registered loader that claims support for the extension.
- **Options at construction** - Loader-specific options (e.g. `MeshLoadOptions`) are baked into the loader at construction, keeping `LoadRequest` format-agnostic.
- **Pluggable backends** - DICOM decoding is not built in-tree; only `IDicomLoader` / `DicomSeries` headers ship. Register your own loader with `AssetIO::registerDicomLoader()`.

![System context](diagrams/context.png)

**Figure 1 - System context**

| Element | Description |
|---------|-------------|
| C++ Application | Your renderer, viewer, tool, or pipeline: calls `loadMesh` / `loadImage` / `loadVolume` / `loadDicomSeries` via direct loaders or the `AssetIO` registry. |
| vneio | This library: loader interfaces, concrete loaders, registries, data structs, exporters, font atlas loading and baking, and video frame sources. |
| Assimp | Third-party 3D model import library; consumed by `AssimpLoader`. The vendored build enables OBJ, STL and PLY (USD optional); other importers need different Assimp flags. |
| stb_image, stb_truetype | Vendored single-header libraries: image decode/encode for `StbImageLoader` and `Image` (PNG, JPG, BMP, TGA, HDR), and TTF rasterising for `generateSdfAtlas`. |
| RapidJSON | Vendored; parses the msdf-atlas-gen JSON in `loadMsdfAtlas`. |
| FFmpeg / AVFoundation | Video backends for `IVideoSource` (one per build, chosen by CMake). FFmpeg is optional. |
| NrrdIO | Teem's NRRD I/O library; consumed by `NrrdLoader` and `MhdLoader` for 3D volume data with optional gzip compression. |
| GDCM / DCMTK | Not bundled with vneio; supply your own `IDicomLoader` if you need DICOM decode. |
| vne::logging | Diagnostic logging (a required dependency, installed alongside vneio); the library uses categorized `vne.io.*` log macros. |
| vne::common | Shared VertexNova utilities. |

**Diagram colors** - Draw.io sources in `diagrams/` use the [VertexNova visual style](https://learnvertexnova.com/docs/docs/misc/visual-style/) **primary palette** (canvas `#1C1C1E`, panels `#2C2C2E` / `#3A3A3C`, borders `#48484A`, accent orange `#E8622A` on tint `#2E1A07`, secondary stroke `#F28C5E`, text `#EBEBF0` / muted `#AEAEB2`).

If a PNG does not load, export the matching `.drawio` from [diagrams.net](https://app.diagrams.net).

![UML class relationships](diagrams/class.png)

**Figure 2 - Class diagram (major types and relationships)**

The diagram shows the original core. The tar-slice and gzip-flat volume loaders implement `IVolumeLoader` as well, and the font and video types are described under Key components.

| Group | Types |
|-------|-------|
| Interfaces | `IAssetLoader` (base), `IMeshLoader`, `IImageLoader`, `IVolumeLoader`, `IDicomLoader`. |
| Concrete loaders | `AssimpLoader`, `StbImageLoader`, `NrrdLoader`, `MhdLoader`, `TarSliceVolumeLoader`, `GzipFlatVolumeLoader` (and `VolumeLoader`, which dispatches among the volume loaders by path). |
| Registry | `AssetIO` - registers and dispatches all loader types. |
| Data structures | `Mesh`, `Image`, `Volume`, `DicomSeries`, plus `FontAtlas` and `VideoFrame` outside the registry. |
| Error types | `Status`, `LoadResult<T>`, `ErrorCode`. |

Export `diagrams/class.drawio` -> `diagrams/class.png`.

![Runtime pipeline](diagrams/runtime.png)

**Figure 3 - Runtime pipeline (single asset load call)**

| Stage | Role |
|-------|------|
| LoadRequest | Caller constructs a request: `asset_type`, `uri`, optional `hint_format`. |
| AssetIO | Looks up the registered loader(s) matching the extension or hint; dispatches to the first match. |
| Concrete Loader | Opens the file via the appropriate external library; validates the header and sizes before allocating. |
| External Library | Decodes raw bytes (Assimp, stb_image, NrrdIO, zlib, or a DICOM backend). |
| Data Struct | Loader fills a typed struct (`Mesh`, `Image`, `Volume`, or `DicomSeries`). |
| LoadResult\<T\> | Struct is returned wrapped in `LoadResult<T>` with `Status`. Caller checks `.ok()`. |

The first page of `diagrams/runtime.drawio` (**1. Asset load pipeline**) is the source for this figure; export it to `diagrams/runtime-pipeline.png`. The same file's other tabs (**2. Mesh load**, **3. Volume load**) show component-specific sequences.

## Architecture

The design is **layered**: the application constructs a `LoadRequest` and calls either a direct loader or `AssetIO`; loaders delegate to external libraries and fill typed data structures; the result is returned as `LoadResult<T>`.

| Layer | Responsibility |
|-------|----------------|
| **Application** | Asset pipeline, renderer, or tool; constructs `LoadRequest`, inspects `LoadResult<T>`. |
| **AssetIO (registry)** | Routes requests to the registered loader by `AssetType` and file extension. Optional - direct loader use is equally valid. |
| **Loader interface** | `IMeshLoader`, `IImageLoader`, `IVolumeLoader`, `IDicomLoader` - stable contracts for loader registration and dispatch. |
| **Concrete loader** | `AssimpLoader`, `StbImageLoader`, `NrrdLoader`, `MhdLoader`, `TarSliceVolumeLoader`, `GzipFlatVolumeLoader` - each wraps an external library or a bounded parser and translates its data model into a VertexNova struct. |
| **External library** | Assimp, stb_image, NrrdIO, zlib, or a DICOM backend you supply - the actual file-format decoders. |
| **Data struct** | `Mesh`, `Image`, `Volume`, `DicomSeries` - plain C++ structs; no virtual methods, safe to copy or move. |

![Component diagram](diagrams/component.png)

**Figure 4 - Public API vs implementation (layer view)**

| Swimlane | Contents |
|----------|----------|
| Public API | `vneio.h` (umbrella), `common/` (status, binary_io, safe_size, referenced_path, compression), `mesh/`, `image/`, `font/`, `video/` and `dicom/` headers, `asset_io.h`, `export.h`. |
| Implementation | Per-component `.cpp` files: `assimp_loader.cpp`, `stb_image_loader.cpp`, `nrrd_loader.cpp`, `mhd_loader.cpp`, exporters, `tar_slice_volume_loader.cpp`, `gzip_flat_volume_loader.cpp`, `font_atlas.cpp`, `msdf_atlas_loader.cpp`, `sdf_atlas_generator.cpp`, one video backend file (`ffmpeg_video_source.cpp`, `avfoundation_video_source.mm`, `web_video_source.cpp` or `null_video_backend.cpp`), `asset_io.cpp`. CMake picks optional files (for example `compression_zlib.cpp` or `compression_none.cpp`). |
| External | Assimp, stb_image, stb_truetype, RapidJSON, NrrdIO, zlib, FFmpeg or AVFoundation (DICOM decode is external to this repo). |

Export `diagrams/component.drawio` -> `diagrams/component.png`.

## Error model

- **`ErrorCode`** - Stable enum values such as `eOk`, `eFileNotFound`, `eUnsupportedFormat`, `eParseError`, `eInvalidDimensions`, `eDataTruncated`, `eDataCorrupt` and `eOutOfMemory` (see `common/status.h` for the full list). Use codes in switch statements; do not match on message strings. Allocation failures and exceptions inside a loader come back as `eOutOfMemory` or a specific code; none leaves the loader.
- **`Status`** - Bundles `code`, `message`, `path`, `subsystem`. Returned from every loader call via `LoadResult<T>`.
- **`LoadResult<T>`** - Template wrapper: holds a `T value` and a `Status`. Call `.ok()` to check success; access `.value` and `.status` directly.

```cpp
auto result = assetIO.loadMesh(LoadRequest{AssetType::eMesh, "model.glb"});
if (!result.ok()) {
    // result.status.code, result.status.message
}
const vne::io::mesh::Mesh& mesh = result.value;
```

## Key components

### Mesh component (`vne::mesh` / `vne::Mesh`)

#### `AssimpLoader`

Wraps the Assimp 3D import library. Register with `AssetIO` using `loadMesh(LoadRequest)` -> `LoadResult<Mesh>`. Pass loader options at construction so `AssetIO` callers stay format-agnostic:

```cpp
MeshLoadOptions opts;
opts.generate_barycentrics = true;
io.registerMeshLoader(std::make_unique<AssimpLoader>(opts));
```

For direct use without `AssetIO`, call the free function `loadMesh(path, options)` from `assimp_loader.h`. It returns `Result<Mesh>`: check `ok()`, then use `value` (or `*result`); on failure `status` carries the code, message and path.

**`MeshLoadOptions`** controls post-processing:

| Option | Default | Description |
|--------|---------|-------------|
| `flip_uvs` | true | Flip V texture coordinate. |
| `gen_tangents` | true | Generate tangent and bitangent vectors. |
| `triangulate` | true | Triangulate polygonal faces. |
| `calc_normals_if_missing` | false | Compute per-vertex normals when absent. |
| `pre_transform_vertices` | true | Flatten node hierarchy into a single mesh. |
| `ensure_ccw_winding` | true | Ensure counter-clockwise triangle winding. |
| `normalize_to_unit_sphere` | false | Rescale and center geometry. |
| `generate_barycentrics` | false | Compute barycentric coordinates per vertex (see `VertexAttributes::barycentric`). |

**Supported formats** - The **default vendored Assimp** build in vneio sets `ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=OFF` and enables **OBJ, STL, and PLY** only. FBX, glTF 2.0, Collada, and other Assimp importers are available from upstream but require changing Assimp CMake flags or using a different Assimp build; see `AssimpLoader` / `MeshLoadOptions` in `assimp_loader.h`.

#### `MeshExporter`

OBJ export is included. Call `exportObj(path, mesh, options)` -> `Status` (`mesh_exporter.h`; `ObjExportOptions` controls normals, texture coordinates, V flip and the `.mtl` file).

### Image component (`vne::image` / `vne::Image`)

#### `Image`

A 2D 8-bit image: `getData()`, `getWidth()`, `getHeight()`, `getChannels()`, `isEmpty()`, and in-place `resize(w, h)`, `flipVertically()` and `convertChannels(n)` (gray / gray+alpha / RGB / RGBA). Files are read and written by free functions in `image/image.h`:

- `loadImage(path, ImageLoadOptions)` -> `Result<Image>`. `ImageLoadOptions{flip_vertically = false, desired_channels = 0}` (0 keeps the file's channel count). Failures come back in `status`: `eFileNotFound`, `eParseError`, `eInvalidArgument`, `eOutOfMemory`.
- `loadImageRgba8(path, flip_vertically = false)` -> `Result<Image>`: four 8-bit channels, top row first, ready for a GPU upload.
- `saveImage(path, image, ImageFormat)` -> `Status` (`ePng`, `eJpg`, `eBmp`, `eTga`; `imageFormatFromName("png")` maps a name). An empty image or a value outside the enum is `eInvalidArgument`; a write error is `eFileWriteFailed`.

Loading into separate images from several threads is safe; one `Image` must not be changed from two threads at once.

#### `StbImageLoader`

Implements `IImageLoader` using stb_image. Returns `LoadResult<Image>`. Supported formats: PNG, JPG, BMP, TGA, HDR. `Image::resize` uses stb_image_resize2 (alpha-aware for 2 and 4 channels).

#### `Volume`

3D voxel struct targeting medical imaging data:

| Field | Description |
|-------|-------------|
| `dims[3]` | Voxel dimensions (x, y, z). |
| `spacing[3]` | Physical size per voxel (e.g. mm). |
| `origin[3]` | World-space origin. |
| `direction[9]` | Row-major 3x3 direction cosines matrix. |
| `pixel_type` | `VolumePixelType` enum (uint8, int16, float32, ...). |
| `components` | Channels per voxel (1 = scalar, 3 = RGB). |
| `data` | Raw byte buffer. |

`readVoxelAt<T>(x, y, z)` provides type-safe voxel access via `memcpy`. `byteSpan()` returns a `std::span<const uint8_t>` over the data.

#### `NrrdLoader` and `MhdLoader`

Both implement `IVolumeLoader`. `NrrdLoader` uses the Teem NrrdIO library and supports compressed (gzip/bzip2) NRRD files. `MhdLoader` reads MetaImage `.mhd` text headers plus their paired `.raw` binary data files.

#### `VolumeExporter`

NRRD and MetaImage exporters are included (`volume_exporter.h`). Call `exportNrrd(path, volume, options)` or `exportMhd(path, volume, options)` -> `Status`; `NrrdExportOptions` / `MhdExportOptions` choose detached or inline data.

### DICOM component (`vne::dicom`)

#### `DicomSeries`

Contains a reconstructed `Volume` plus DICOM metadata: `series_uid`, `study_uid`, `patient_id`, `modality`, and a `meta` string map for additional tags.

#### Volume loaders and helpers

Besides `NrrdLoader` and `MhdLoader`, `VolumeFileLoader` (in `volume_file_loader.h`) picks the right loader from the path: NRRD, MetaImage, `.tar` / `.tar.gz` slice stacks (`TarSliceVolumeLoader`) and gzip-compressed flat binaries (`GzipFlatVolumeLoader`). Every volume loader checks the header before it allocates: overflow-safe size products with a 4 GiB cap, sidecar files must stay beside the header, and decompression is bounded. `volume_utils.h` adds `computeValueRange`, `windowToUint8` / `autoWindowToUint8`, `resolveVolumeArchiveVariant` and the `volume_presets` layouts (Stanford CThead and MRbrain, BrainWeb T1).

#### Mesh helpers

`mesh_utils.h` provides `smoothNormals` (crease angle), `filterByMaterial` / `extractMaterial` / `excludeMaterials` (index remap, bounds recomputed) and `recomputeBounds`.

### Font component (`vne::io::font`, `VNEIO_BUILD_FONT`)

`FontAtlas` holds a glyph atlas (type, distance range, pixels with the top row first, `FontMetrics`, glyphs sorted by codepoint, kerning). Two ways to get one:

- `loadMsdfAtlas(json, png)` reads the JSON and PNG written by msdf-atlas-gen. The JSON is parsed with RapidJSON under size and depth limits; the PNG size must match the JSON, bounds must lie inside the atlas, numbers must be finite, and `yOrigin: bottom` atlases are normalised to a top-left origin. `findMsdfAtlas(dir, basename)` locates the pair.
- `generateSdfAtlas(ttf, options)` / `generateSdfAtlasFromFile(path, options)` rasterise a TrueType font into a single-channel SDF atlas with stb_truetype (shelf packing, printable ASCII at 44 px per em by default; `SdfAtlasOptions` changes the ranges, size and padding). **Trusted fonts only**: stb_truetype does not range-check a font's internal offsets, so the wrapper validates the table directory but cannot make a hostile font safe.

Offline MSDF generation and text layout are not part of vneio.

### Video component (`vne::io::video`, `VNEIO_BUILD_VIDEO`)

`IVideoSource` opens a file or a camera and delivers RGBA8 `VideoFrame`s (top row first, with `timestamp_s`) through a non-blocking `pollFrame()`. `createVideoSource()` returns this build's backend, named by `videoBackendName()`. Frames are capped at 16384 per side, the decode thread is joined by `close()` and the destructor, and no exception leaves the API.

CMake compiles exactly one backend:

| Platform | Backend | Files | Cameras |
|----------|---------|-------|---------|
| Linux | FFmpeg | `ffmpeg_video_source.cpp` + `ffmpeg_camera_v4l2.cpp` | V4L2: every `/dev/videoN` that captures video (metadata and IR nodes are skipped) |
| Windows | FFmpeg | `ffmpeg_video_source.cpp` + `ffmpeg_camera_dshow.cpp` | DirectShow video inputs |
| macOS, iOS | AVFoundation | `avfoundation_video_source.mm` | Built-in cameras; USB and Continuity cameras from macOS 14 / iOS 17 |
| Web (Emscripten) | HTML video element | `web_video_source.cpp` | The browser's default camera (`getUserMedia`); no listing |
| Anything else, or FFmpeg not found | null | `null_video_backend.cpp` | None |

Without libavdevice the FFmpeg backend still plays files and uses `ffmpeg_camera_none.cpp`.

**Cameras.** `listCameras()` returns `CameraInfo{id, name}` for a picker, and `openCameraDevice(id)` opens one; `openCamera()` opens the first that works, in list order. The one exception is the FFmpeg backend on Apple platforms, whose avfoundation input cannot enumerate devices: `listCameras()` is empty there, yet `openCamera()` still tries device index `0`, so an empty list does not mean opening a camera is impossible. The id is backend-specific: a device node (`/dev/video0`) on Linux; on Windows the DirectShow device's moniker name with each `:` replaced by `_` (stable when an identical camera is plugged in), or, when a device has no usable moniker, its friendly name (identical cameras without a moniker then share one list entry); the `AVCaptureDevice` unique ID on Apple platforms. Show `name` to users, not the id. The FFmpeg backend asks for 640x480 at 30 fps (on Windows MJPEG first, which is light on USB bandwidth) and falls back to the device's own mode, so a camera without that mode still opens. Camera opens skip FFmpeg's long stream analysis to start capturing sooner; no first-frame latency is guaranteed.

```cpp
auto video = vne::io::video::createVideoSource();
for (const auto& camera : video->listCameras()) {
    std::cout << camera.name << " (" << camera.id << ")\n";
}
if (!video->openCameraDevice(chosen_id)) { /* fall back to video->openCamera() or a file */ }
```

**Shutdown.** `close()` returns promptly even when the input has stalled (an unplugged camera, a network stream that stopped sending): the FFmpeg backend's I/O is interruptible, and `close()` raises the interrupt before it joins the decode thread.

**FFmpeg on Windows.** Point CMake at an FFmpeg shared build with `FFMPEG_ROOT` (or `scripts/build_windows.py --ffmpeg-root DIR`), for example FFmpeg's `win64-lgpl-shared` zip, which CI uses. The import libraries in `lib/` are linked, and the DLLs in `bin/` are copied next to `TestVneIo.exe` and the examples after every build (`vneio_stage_ffmpeg_runtime(<target>)`, from `cmake/VneIoFFmpeg.cmake`) and installed with vneio, so nothing needs FFmpeg on `PATH`.

**Logging.** The FFmpeg backend sends FFmpeg's own messages to vnelogging (category `vne.io.video.ffmpeg`, prefixed `FFmpeg:`) instead of stderr: FFmpeg errors are logged as errors, warnings as warnings, and its information as debug; verbose output is dropped. While the camera code tries capture modes, the errors for a mode the device rejects are logged as debug, and the source reports the outcome itself. FFmpeg has a single, process-wide log callback, which the first video source installs.

**Licence.** FFmpeg is LGPL (or GPL, depending on how it was configured). vneio links it dynamically, so an application can replace the FFmpeg DLLs or shared libraries; keep it that way, and ship the FFmpeg licence with your binaries.

### Unified registry (`AssetIO`)

`AssetIO` is the top-level facade:

```cpp
vne::io::AssetIO io;
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());
io.registerImageLoader(std::make_unique<vne::io::image::StbImageLoader>());
io.registerVolumeLoader(std::make_unique<vne::io::volume::NrrdLoader>());

auto mesh   = io.loadMesh(LoadRequest{AssetType::eMesh,   "robot.glb"});
auto image  = io.loadImage(LoadRequest{AssetType::eImage,  "albedo.png"});
auto volume = io.loadVolume(LoadRequest{AssetType::eVolume, "ct.nrrd"});
```

### Shared headers and types

| Header | Role |
|--------|------|
| `vneio.h` | Umbrella include for full API surface. |
| `common/status.h` | `ErrorCode`, `Status`, `LoadResult<T>`. |
| `common/load_request.h` | `AssetType`, `LoadRequest` struct. |
| `common/binary_io.h` | Binary read/write helpers. |
| `mesh/mesh.h` | `Mesh`, `VertexAttributes`, `Submesh`, `Material`. |
| `image/image.h` | `Image` class. |
| `image/volume.h` | `Volume`, `VolumePixelType` enum. |
| `dicom/dicom_series.h` | `DicomSeries` struct. |
| `image/volume_utils.h` | `computeValueRange`, `windowToUint8`, `resolveVolumeArchiveVariant`, `volume_presets` (Stanford CThead / MRbrain, BrainWeb). |
| `mesh/mesh_utils.h` | `smoothNormals`, `filterByMaterial` / `extractMaterial` / `excludeMaterials`, `recomputeBounds`. |
| `font/font_atlas.h` | Font atlas data model (`FontAtlas`, `FontGlyph`, `FontMetrics`, `KerningPair`). |
| `font/msdf_atlas_loader.h` | msdf-atlas-gen JSON + PNG loader (`loadMsdfAtlas`, `parseMsdfAtlasJson`, `findMsdfAtlas`). |
| `font/sdf_atlas_generator.h` | TTF SDF atlas generator (`generateSdfAtlas`, `generateSdfAtlasFromFile`, `SdfAtlasOptions`). |
| `video/video_source.h` | Video file and camera source producing RGBA frames; camera listing and selection (`CameraInfo`). |
| `version.h` | Generated: `VNEIO_VERSION_STRING`, `kVersionMajor/Minor/Patch`. |

## Quick start

### Mesh

```cpp
#include <vertexnova/io/vneio.h>

vne::io::AssetIO io;
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());

auto result = io.loadMesh(vne::io::LoadRequest{vne::io::AssetType::eMesh, "model.glb"});
if (!result.ok()) {
    fprintf(stderr, "Load failed: %s\n", result.status.message.c_str());
    return;
}
// result.value: mesh.vertices, mesh.indices, mesh.parts, mesh.materials
```

With custom options:

```cpp
vne::io::mesh::MeshLoadOptions opts;
opts.generate_barycentrics = true;
opts.normalize_to_unit_sphere = true;
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>(opts));
```

### Image

```cpp
#include <vertexnova/io/image/image.h>

const auto loaded = vne::io::image::loadImageRgba8("texture.png");
if (!loaded.ok()) {
    fprintf(stderr, "%s\n", loaded.status.toString().c_str());
    return;
}
const vne::io::image::Image& img = loaded.value;
const uint8_t* data = img.getData();  // width * height * 4 bytes, top row first

const vne::io::Status saved = vne::io::image::saveImage("copy.png", img, vne::io::image::ImageFormat::ePng);
```

### Volume

```cpp
#include <vertexnova/io/volume/nrrd_loader.h>

vne::io::volume::NrrdLoader loader;
auto result = loader.loadVolume(vne::io::LoadRequest{vne::io::AssetType::eVolume, "scan.nrrd"});
if (result.ok()) {
    const auto& vol = result.value;
    // vol.dims, vol.spacing, vol.origin, vol.pixel_type, vol.data
    float voxel = vol.readVoxelAt<float>(x, y, z);
}
```

## Integration with other VertexNova modules

| Module | How vneio uses it |
|--------|-------------------|
| **vne::common** | Shared utilities and base types (via `deps/internal/vnecommon`). |
| **vne::logging** | Internal diagnostics via `VNE_LOG_*` macros; configure logging in the host app for sink output (mirrors [vnelogging](https://github.com/vertexnova/vnelogging)). |

vneio is intentionally **independent of vnescene, vnemath, and vneevents** - it has no camera, math, or input dependencies. Loaded data (e.g. `Mesh`, `Volume`) is consumed directly by the application or a scene layer above.

## Build configuration (CMake)

| Option | Default | Description |
|--------|---------|-------------|
| `VNEIO_BUILD_MESH` | ON | Build mesh component (requires Assimp). |
| `VNEIO_BUILD_IMAGE` | ON | Build image + volume component (stb_image and NrrdIO are vendored under `deps/external`; zlib is used when found). |
| `VNEIO_BUILD_FONT` | ON | Build the font component (msdf-atlas-gen loader, TTF SDF atlas generator); needs the image component. |
| `VNEIO_BUILD_VIDEO` | ON in dev builds (top-level, `VNEIO_DEV=ON`, `VNEIO_CI=OFF`), else OFF | Build the video component. |
| `VNEIO_VIDEO_BACKEND` | `auto` | `auto`, `ffmpeg`, `avfoundation`, `web`, `null`. CMake compiles exactly one backend; set `FFMPEG_ROOT` to pick an FFmpeg install. |
| `VNEIO_BUILD_USD` | ON in dev builds, else OFF | USD import via Assimp + tinyusdz (network needed at first configure). |
| `VNEIO_SKIP_INSTALL` | OFF | Emit no install rules, also for the internal deps vneio adds. |
| `VNEIO_BUILD_TESTS` | OFF | Build GoogleTest unit tests. |
| `VNEIO_BUILD_EXAMPLES` | OFF | Build headless example programs. |
| `VNEIO_DEV` | ON (top-level) | Dev preset: tests and examples enabled. |
| `VNEIO_CI` | OFF | CI preset: tests ON, examples OFF. |
| `VNEIO_LIB_TYPE` | `static` | Library type: `static` or `shared`. |
| `VNEIO_BUILD_DOCS` | OFF | Add the `vneio_doc_doxygen` target (Doxygen HTML API docs; top-level only). |
| `ENABLE_COVERAGE` | OFF | Enable code coverage reporting. |
| `ENABLE_ASAN` | OFF | AddressSanitizer + UBSan (GCC/Clang, Linux/macOS; top-level only). |
| `ENABLE_TSAN` | OFF | ThreadSanitizer (GCC/Clang, Linux/macOS; top-level only; not with ASan). |
| `VNEIO_UPDATE_SUBMODULES` | OFF | **Top-level VneIo only** (`PROJECT_IS_TOP_LEVEL` / CMake >= 3.21, else source-dir heuristic): if ON, configure runs `git submodule update` and submodule path checks via `cmake/GitSubmodule.cmake`. Leave OFF when vneio is used via `add_subdirectory` / FetchContent, or use `git clone --recursive` / CI checkout instead. |
| `VNEIO_GIT_SUBMODULE` | ON | Only when `GitSubmodule.cmake` is included: perform update and marker verification (set OFF to skip while keeping `VNEIO_UPDATE_SUBMODULES=ON`). |

### Static vs shared

- **`static`** (default) - Component archives; consumers also link `vne::logging`, Assimp (installed with a static vneio) and, for video, the platform backend (AVFoundation frameworks or FFmpeg).
- **`shared`** - Suitable for plugins or multiple executables; on Windows uses `VNEIO_API` for correct export/import decoration (one `VNEIO_BUILDING_DLL` per component, so a class is exported only by the DLL that defines it). `VNE_LOGGING_LIB_TYPE` follows `VNEIO_LIB_TYPE`, so there is one shared logger. Assimp, NrrdIO, stb and FFmpeg stay private to their component.

### CMake targets

| Target | Purpose |
|--------|---------|
| `vne::io` | Aggregate interface: links all enabled components. |
| `vne::io::mesh` | Mesh component only. |
| `vne::io::image` | Image + Volume component only. |
| `vne::io::font` | Font atlas loading and baking (needs `vne::io::image`). |
| `vne::io::video` | Video source (only when `VNEIO_BUILD_VIDEO=ON`). |
| `vne::io::AssetIO` | The `AssetIO` registry (needs mesh and image). |
| `vne::io::dicom` | DICOM headers only (`IDicomLoader`, `DicomSeries`); no in-tree backend. |

### Dependency layout

Third-party code and where it comes from:

| Library | Source |
|---|---|
| Assimp | A parent's `assimp` target if present; else `deps/external/assimp` (submodule); else a system install via `find_package(assimp)`. |
| stb_image, stb_image_write, stb_image_resize2 | `deps/external/stb_image` (committed). |
| stb_truetype 1.26 | `deps/external/stb_truetype` (committed; compiled with `STBTT_STATIC`, so its symbols cannot clash with another copy). Font baking is for trusted fonts only. |
| RapidJSON 1.1.0 | `deps/external/rapidjson` (committed copy of the version Assimp pins). Used by the font atlas loader. |
| NrrdIO | A parent's `NrrdIO` target; else `deps/external/nrrdio`; else `find_package(nrrdio)`. |
| zlib | System ZLIB, else Assimp's `zlibstatic`, else the Emscripten port. If none exists, `compression_none.cpp` is compiled and `gzipSupported()` is false. |
| FFmpeg (video, optional) | System install or `FFMPEG_ROOT`. LGPL (or GPL, depending on how it was built): link it dynamically. |
| vnelogging, vnecommon | A parent's targets if present; else `deps/internal`. |

**Backends are chosen by CMake, not by `#if`.** Optional behaviour is a different `.cpp` file, for example `compression_zlib.cpp` / `compression_none.cpp`, one video backend file (`ffmpeg_video_source.cpp`, `avfoundation_video_source.mm`, `web_video_source.cpp` or `null_video_backend.cpp`), and one `ffmpeg_camera_<platform>.cpp`. The only header with preprocessor conditionals is `export.h`; `scripts/ci/check_sources.sh` enforces this (plus file banners and plain-ASCII text) in CI.

## API documentation (Doxygen)

Template: `docs/doxyfile.in`. Run `./scripts/tools/generate-docs.sh --api-only`: it configures `build/docs` with `-DVNEIO_BUILD_DOCS=ON` and builds the `vneio_doc_doxygen` target. See [**docs/README.md**](../../README.md) for the index of this folder.

HTML output lands under `${CMAKE_BINARY_DIR}/docs/html/` (`build/docs/docs/html/index.html` with the script).

## Testing

GoogleTest-based tests cover mesh, image, volume, font and video loading, registry dispatch, hostile inputs (overflowing headers, path traversal, bombs, truncated archives and fonts), concurrency, and the helper utilities. Test files for optional features are added by CMake only when the feature is built. Missing fixtures fail the test (they are committed to the repository). After configuring with `-DVNEIO_BUILD_TESTS=ON`, build and run:

```bash
cmake --build build
ctest --output-on-failure
```

Test assets live in `testdata/` (small meshes, textures, volumes, a font and an MSDF atlas, a tiny MP4; no LFS required). `./scripts/build_macos.sh -a test --dev` (or the Linux/Windows equivalent) configures, builds and runs everything in one go; the other platform scripts are listed in [scripts/README.md](../../../scripts/README.md).

## Requirements

- **C++20** or higher.
- **CMake** 3.16+.
- **Compiler**: GCC 10+, Clang 10+, MSVC 2019+.
- **Assimp** (mesh component; submodule or system install).
- **NrrdIO** (image/volume component; submodule or system install).
- **stb_image**, **stb_truetype**, **RapidJSON** (vendored under `deps/external`).
- **FFmpeg** (optional; video component on Linux and Windows).
- **GoogleTest** (tests; submodule under `deps/external/googletest`).
- **vnecommon**, **vnelogging** (optional; under `deps/internal/`).

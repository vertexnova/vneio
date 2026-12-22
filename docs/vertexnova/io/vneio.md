# VertexNova I/O

## Overview

The **VertexNova I/O** library (`vneio`) provides modular asset loading and export for 3D meshes, 2D images, 3D volumes, font atlases and video frames. All operations run on the CPU and produce plain C++ types that the application uploads or processes; the library follows the same structure as the other VertexNova libraries (**vneevents**, **vnelogging**, **vnemath**).

**Characteristics:**

- **Component-modular** - Mesh, Image (with Volume), Font and Video are independently buildable (`VNEIO_BUILD_MESH`, `VNEIO_BUILD_IMAGE`, `VNEIO_BUILD_FONT`, `VNEIO_BUILD_VIDEO`). Link only what you need via `vne::io::mesh`, `vne::io::image`, `vne::io::font`, `vne::io::video`, or the aggregate `vne::io`. The volume code is part of the image library.
- **Free functions first** - Loading is a plain function call that returns a value: `loadImage`, `loadMesh`, `loadVolume`, `loadMsdfAtlas`, `generateSdfAtlas`. Nothing needs to be constructed or registered, and the functions keep no state, so they are safe to call from several threads.
- **Stable error model** - Every load returns a `Result<T>` (`LoadResult<T>` through `AssetIO`) carrying a `Status` with a stable `ErrorCode` enum, message, file path, and subsystem string. Decode failures, including allocation failures inside the format readers, are reported through the `Result<T>`; two exceptions: `loadVolume()` can propagate `std::bad_alloc` raised while classifying the path, before a reader runs, and `AssetIO` can propagate it while building the error message for a request that no loader accepts.
- **Optional registry** - `AssetIO` is a thin registry for applications that route requests by asset type and extension. Register `StbImageLoader`, `AssimpLoader` and `VolumeFileLoader` once, then call `loadImage` / `loadMesh` / `loadVolume` with a `LoadRequest`. The registry tries the registered loaders whose `canLoad` accepts the request, in registration order, and returns the first success. Font and video are outside the registry.
- **Options at construction** - Loader-specific options (e.g. `MeshLoadOptions`) are given to the adapter when it is built, which keeps `LoadRequest` format-agnostic.

![System context](diagrams/context.png)

**Figure 1 - System context**

| Element | Description |
|---------|-------------|
| C++ Application | Your renderer, viewer, tool, or pipeline: calls the free functions (`loadMesh`, `loadImage`, `loadVolume`, ...) or the `AssetIO` registry. |
| vneio | This library: free-function loaders, `AssetIO` adapters, data structs, exporters, font atlas loading and baking, and video frame sources. |
| Assimp | Third-party 3D model import library; consumed by `AssimpLoader`. The vendored build enables OBJ, STL, PLY and glTF / GLB (USD optional); other importers need different Assimp flags. |
| stb_image, stb_truetype | Vendored single-header libraries: image decode/encode for `StbImageLoader` and `Image` (PNG, JPG, BMP, TGA, HDR), and TTF rasterising for `generateSdfAtlas`. |
| RapidJSON | Vendored; parses the msdf-atlas-gen JSON in `loadMsdfAtlas`. |
| FFmpeg / AVFoundation | Video backends for `IVideoSource` (one per build, chosen by CMake). FFmpeg is optional. |
| NrrdIO | Teem's NRRD I/O library; consumed by `loadNrrd` and `loadMhd` for 3D volume data with optional gzip compression. |
| zlib | Gzip decoding for `.tar.gz` slice stacks, `.bin-gz` dense grids and MetaImage compressed data. Optional: without it `gzipSupported()` is false. |
| vne::logging | Diagnostic logging (a required dependency, installed alongside vneio); the library uses categorized `vne.io.*` log macros. |
| vne::common | Shared VertexNova utilities. |

**Diagram colors** - Draw.io sources in `diagrams/` use the [VertexNova visual style](https://learnvertexnova.com/docs/docs/misc/visual-style/) **primary palette** (canvas `#1C1C1E`, panels `#2C2C2E` / `#3A3A3C`, borders `#48484A`, accent orange `#E8622A` on tint `#2E1A07`, secondary stroke `#F28C5E`, text `#EBEBF0` / muted `#AEAEB2`).

PNGs are exported from the matching `.drawio` source in [diagrams.net](https://app.diagrams.net).

![UML class relationships](diagrams/class.png)

**Figure 2 - Class diagram (major types and relationships)**

| Group | Types |
|-------|-------|
| Interfaces | `IAssetLoader` (base), `IImageLoader`, `IMeshLoader`, `IVolumeLoader`; `IVideoSource` (independent of the registry). |
| Adapters | `StbImageLoader`, `AssimpLoader`, `VolumeFileLoader`: each wraps the matching free function (`loadImage`, `loadMesh`, `loadVolume`) for `AssetIO`. |
| Registry | `AssetIO` - registers and dispatches the three adapter kinds. |
| Data structures | `Image`, `Mesh`, `Volume`, `FontAtlas` (with `FontGlyph`, `FontMetrics`, `KerningPair`), `VideoFrame`, `CameraInfo`. |
| Error types | `Status`, `Result<T>` (alias `LoadResult<T>`), `ErrorCode`. |

Export `diagrams/class.drawio` -> `diagrams/class.png`.

![Runtime pipeline](diagrams/runtime.png)

**Figure 3 - Runtime pipeline (single asset load call)**

| Stage | Role |
|-------|------|
| LoadRequest | Caller constructs a request: `asset_type`, `uri`, optional `hint_format`. |
| AssetIO | Tries the registered loaders whose `canLoad` accepts the request (asset type and extension), in registration order; returns the first success. Skipped when a free function is called directly. |
| Adapter | `StbImageLoader`, `AssimpLoader` or `VolumeFileLoader`: forwards to the free function. |
| Free function | `loadImage`, `loadMesh` or `loadVolume`: opens the file, validates the header and sizes before allocating. |
| External Library | Decodes raw bytes (Assimp, stb_image, NrrdIO, zlib). |
| Data Struct | The loader fills a typed struct (`Mesh`, `Image` or `Volume`). |
| LoadResult\<T\> | The struct is returned wrapped in `Result<T>` with a `Status`. Caller checks `.ok()`. |

The first page of `diagrams/runtime.drawio` (**1. Asset load pipeline**) is the source for this figure; export it to `diagrams/runtime.png`. The other tabs show component-specific sequences: **2. Mesh load**, **3. Volume load**, **4. Video frames** and **5. Font atlas**.

## Architecture

The design is **layered**: the application calls a free function directly, or builds a `LoadRequest` and calls `AssetIO`; the adapter forwards to the free function, which delegates to an external library and fills a typed data structure; the result is returned as `Result<T>`.

| Layer | Responsibility |
|-------|----------------|
| **Application** | Asset pipeline, renderer, or tool; calls the free functions or builds a `LoadRequest`, and inspects the `Result<T>`. |
| **AssetIO (registry)** | Routes requests to the registered adapter by `AssetType` and file extension. Optional - calling the free functions directly is equally valid. |
| **Loader interface** | `IImageLoader`, `IMeshLoader`, `IVolumeLoader` (all derive from `IAssetLoader`) - stable contracts for registration and dispatch. |
| **Adapter** | `StbImageLoader`, `AssimpLoader`, `VolumeFileLoader` - thin classes that implement `canLoad` and forward to a free function. |
| **Free function** | `loadImage`, `loadMesh`, `loadVolume` (which picks `loadNrrd`, `loadMhd`, `loadTarSliceVolume` or `loadGzipFlatVolume` from the path) - each wraps an external library or a bounded parser and translates its data model into a VertexNova struct. |
| **External library** | Assimp, stb_image, NrrdIO, zlib - the actual file-format decoders. |
| **Data struct** | `Mesh`, `Image`, `Volume` - plain data; safe to copy or move. (`Image` is a small class with no virtual methods.) |

![Component diagram](diagrams/component.png)

**Figure 4 - Public API vs implementation (layer view)**

| Swimlane | Contents |
|----------|----------|
| Public API | `vneio.h` (umbrella), `asset_io.h`, `asset_loader.h`, `load_request.h`, `export.h`, and the `common/`, `image/`, `volume/`, `mesh/`, `font/` and `video/` headers. |
| Implementation | Per-component `.cpp` files. Image: `image.cpp`, `stb_image_loader.cpp`. Volume: one `*_reader.cpp` and `*_loader.cpp` per format (NRRD, MHD, tar slices, gzip flat), `volume_dispatcher.cpp`, `volume_file_loader.cpp`, `volume_format.cpp`, `volume_exporter_{nrrd,mhd}.cpp`, `volume_utils.cpp`. Mesh: `assimp_loader.cpp`, `assimp_reader.cpp`, `mesh_exporter_obj.cpp`, `mesh_utils.cpp`. Font: `font_atlas.cpp`, `msdf_atlas_loader.cpp`, `sdf_atlas_generator.cpp`. Video: one backend (`ffmpeg_video_source.cpp` + `ffmpeg_camera_*.cpp`, `avfoundation_video_source.mm`, `web_video_source.cpp` or `null_video_backend.cpp`). Archive (internal, used by the volume readers today): `archive/gzip.cpp`, `archive/tar_reader.cpp` and one gzip backend. Plus `asset_io.cpp`. CMake picks optional files (for example `gzip_zlib.cpp` or `gzip_null.cpp`). |
| External | Assimp, stb_image, stb_truetype, RapidJSON, NrrdIO, zlib, FFmpeg or AVFoundation. |

Export `diagrams/component.drawio` -> `diagrams/component.png`.

## Error model

- **`ErrorCode`** - Stable enum values such as `eOk`, `eFileNotFound`, `eUnsupportedFormat`, `eParseError`, `eInvalidDimensions`, `eDataTruncated`, `eDataCorrupt` and `eOutOfMemory` (see `common/status.h` for the full list). Use codes in switch statements; do not match on message strings. Allocation failures and exceptions inside a loader come back as `eOutOfMemory` or a specific code; none leaves the loader.
- **`Status`** - Bundles `code`, `message`, `path`, `subsystem`. `ok()` tests it, `toString()` formats it for a log line. Writers and exporters return a bare `Status`.
- **`Result<T>`** - Template wrapper that holds a `T value` and a `Status`. `ok()` (or `explicit operator bool`) checks success; use `.value`, `*result` or `result->`. `LoadResult<T>` is an alias, used by the `AssetIO` interfaces.

```cpp
auto result = vne::io::mesh::loadMesh("model.obj");
if (!result.ok()) {
    // result.status.code, result.status.message, result.status.toString()
    return;
}
const vne::io::mesh::Mesh& mesh = result.value;
```

## Key components

Every component lives in its own namespace under `vne::io`. Loaders are free functions that return `Result<T>`; writers return `Status`.

### Common (`vne::io`, `common/`)

| Header | Contents |
|--------|----------|
| `common/status.h` | `ErrorCode`, `Status`, `Result<T>`. |
| `load_request.h` | `AssetType` (`eImage`, `eMesh`, `eVolume`), `LoadRequest{asset_type, uri, hint_format}`, `LoadResult<T>`. `hint_format` is read by `VolumeFileLoader` only (see below). |
| `common/binary_io.h` | `binaryio::readFile` and bounded header-read helpers. |
| `common/safe_size.h` | `volumeByteCount` (overflow-safe size products, 4 GiB cap) and `toSizeT`. |
| `common/referenced_path.h` | `resolveReferencedPath`: a file named by a header must sit in the same folder (no absolute path, no `..`). |
| `common/paths.h` | `extensionLower`, `endsWithIgnoreCase`, `joinPath`. |

### Image component (`vne::io::image`)

#### `Image`

A 2D 8-bit image: `getData()`, `getWidth()`, `getHeight()`, `getChannels()`, `isEmpty()`, and in-place `resize(w, h)`, `flipVertically()` and `convertChannels(n)` (gray / gray+alpha / RGB / RGBA). Files are read and written by free functions in `image/image.h`:

- `loadImage(path, ImageLoadOptions)` -> `Result<Image>`. `ImageLoadOptions{flip_vertically = false, desired_channels = 0}` (0 keeps the file's channel count). Failures come back in `status`: `eFileNotFound`, `eParseError`, `eInvalidArgument`, `eOutOfMemory`.
- `loadImageRgba8(path, flip_vertically = false)` -> `Result<Image>`: four 8-bit channels, top row first, ready for a GPU upload.
- `saveImage(path, image, ImageFormat)` -> `Status` (`ePng`, `eJpg`, `eBmp`, `eTga`; `imageFormatFromName("png")` maps a name). An empty image or a value outside the enum is `eInvalidArgument`; a write error is `eFileWriteFailed`.
- `isSupportedImagePath(path)` tests the extension (PNG, JPG/JPEG, BMP, TGA, HDR).

Loading into separate images from several threads is safe; one `Image` must not be changed from two threads at once. `Image::resize` uses stb_image_resize2 (alpha-aware for 2 and 4 channels).

#### `StbImageLoader`

The `IImageLoader` adapter for `AssetIO`: `canLoad` accepts `AssetType::eImage` requests with a supported extension, and `loadImage(request)` calls the free `loadImage`.

### Volume component (`vne::io::volume`)

The volume code is built into the image library (`VNEIO_BUILD_IMAGE`) but has its own namespace and headers under `volume/`.

#### `Volume`

3D voxel struct (medical imaging and other scalar grids):

| Field | Description |
|-------|-------------|
| `dims[3]` | Voxel dimensions (x, y, z). |
| `spacing[3]` | Physical size per voxel (e.g. mm). |
| `origin[3]` | World-space origin. |
| `direction[9]` | Row-major 3x3 direction cosines matrix (`volumeDirectionIndex(row, col)`). |
| `space` | `AnatomicalSpace` of origin and direction (`eRAS`, `eLAS`, `eLPS`, `eScannerXYZ`, or `eUnknown`). |
| `anatomical_orientation` | MetaImage `AnatomicalOrientation` code (e.g. "RAI"), as written in the file. |
| `pixel_type` | `VolumePixelType` enum (`eUint8` ... `eFloat64`). |
| `components` | Components per voxel (1 = scalar). |
| `data` | Contiguous raw byte buffer. |

Helpers: `readVoxelAt<T>(linear_index)` (bounds-checked `memcpy`; returns a zero value past the end), `byteSpan()` / `rawByteSpan()`, `voxelCount()`, `byteCount()`, `isEmpty()`, `hasExactBufferSize()`, `hasScalarVoxels()`, `hasIdentityDirection()` and `isMetadataValid(&reason)` (spacing, origin, direction rows and determinant).

#### Loading

- **`loadVolume(path, VolumeLoadHints)`** in `volume_file_loader.h` picks the format from the path and returns `Result<Volume>`: NRRD (`.nrrd`, `.nhdr`), MetaImage (`.mhd`, `.mha`), `.tar` / `.tar.gz` / `.tgz` slice stacks and `.bin-gz` dense grids. `VolumeLoadHints` supplies the layout that tar and flat files cannot describe themselves (`TarSliceVolumeLayout`, `FlatVolumeLayout`). A forced route (`VolumeLoadHints::format`) must match the route classified from the path; a mismatch, such as a slice-stack hint on a `.bin-gz` path, returns `eInvalidArgument`.
- **One function per format**, for callers that already know the format: `loadNrrd(path)` / `isNrrdPath` (Teem NrrdIO, including gzip-encoded data), `loadMhd(path)` / `isMhdPath` (MetaImage header plus its paired raw file, or a `.mha`), `loadTarSliceVolume(path[, layout])` with `detectTarSliceLayout`, and `loadGzipFlatVolume(path[, layout])` with `detectFlatLayout` and `parseFlatLayoutHint`.
- **`volume_format.h`** classifies a path without opening it: `parseVolumePath` -> `VolumePathDescriptor` (compression, archive, layout, semantic format), `volumeLoadRouteFromPath` -> `VolumeLoadRoute`, `describeVolumePath`, `volumeLoadRouteName`.
- **`VolumeFileLoader`** is the `IVolumeLoader` adapter. `canLoad` accepts `AssetType::eVolume` requests whose path maps to a known route; `LoadRequest::hint_format` can be `tar`, `tar.gz`, `tgz`, `tar-slice`, `bin-gz`, `gzip-flat` or a flat-layout string understood by `parseFlatLayoutHint`.

Every volume loader checks the header before it allocates: overflow-safe size products with a 4 GiB cap, sidecar files must stay beside the header, and decompression is bounded.

#### Export and helpers

- `volume_exporter.h`: `exportNrrd(path, volume, NrrdExportOptions)` and `exportMhd(path, volume, MhdExportOptions)` -> `Status`; the options choose attached, detached or inline data.
- `volume_utils.h`: `computeValueRange`, `windowToUint8` / `autoWindowToUint8` (preview slices), `resolveVolumeArchiveVariant` (find a `.tar` or `.tar.gz` sibling). Layouts of public sample datasets (Stanford CThead and MRbrain, BrainWeb T1) are not part of the library: `examples/common/sample_volume_datasets.h` shows how an application keeps them with its data.

### Mesh component (`vne::io::mesh`)

#### `loadMesh` and `AssimpLoader`

`loadMesh(path, MeshLoadOptions)` in `mesh/assimp_loader.h` wraps the Assimp 3D import library and returns `Result<Mesh>`; `isSupportedMeshPath(path)` tests the extension. `AssimpLoader` is the `IMeshLoader` adapter for `AssetIO`. Options are passed at construction so `AssetIO` callers stay format-agnostic:

```cpp
vne::io::mesh::MeshLoadOptions opts;
opts.generate_barycentrics = true;
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>(opts));
```

**`MeshLoadOptions`** controls post-processing:

| Option | Default | Description |
|--------|---------|-------------|
| `flip_uvs` | true | Flip V texture coordinate. |
| `gen_tangents` | true | Generate tangent and bitangent vectors. |
| `triangulate` | true | Triangulate polygonal faces. |
| `calc_normals_if_missing` | false | Compute per-vertex normals when absent. |
| `pre_transform_vertices` | true | Apply node transforms and flatten the hierarchy into one mesh. |
| `ensure_ccw_winding` | true | Ensure counter-clockwise triangle winding. |
| `normalize_to_unit_sphere` | false | Rescale and center geometry (`normalize_target_radius`, `normalize_fill` tune the fit). |
| `generate_barycentrics` | false | Compute barycentric coordinates per vertex (see `VertexAttributes::barycentric`). |
| `smooth_normals_max_angle_deg` | 0 | Crease angle for smoothing on load (0 = off). |

**Supported formats** - The **default vendored Assimp** build in vneio sets `ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=OFF` and enables **OBJ, STL, PLY and glTF 2.0 (`.gltf`, `.glb`)**, plus USD (`.usd`, `.usda`, `.usdc`, `.usdz`) when `VNEIO_BUILD_USD` is ON. FBX, Collada, and other Assimp importers are available from upstream but require changing Assimp CMake flags or using a different Assimp build; `isSupportedMeshPath` reports what the linked Assimp accepts.

#### Export and helpers

- `exportObj(path, mesh, ObjExportOptions)` -> `Status` (`mesh_exporter.h`; the options control normals, texture coordinates, V flip and the `.mtl` file).
- `mesh_utils.h`: `smoothNormals` (crease angle), `filterByMaterial` / `extractMaterial` / `excludeMaterials` (index remap, bounds recomputed) and `recomputeBounds`.

### Font component (`vne::io::font`, `VNEIO_BUILD_FONT`)

`FontAtlas` holds a glyph atlas (type, distance range, pixels with the top row first, `FontMetrics`, glyphs sorted by codepoint, kerning). `findGlyph`, `kerningBetween`, `isValid` and `toImage` (for a PNG) are its helpers. Two ways to get one:

- `loadMsdfAtlas(json, png)` reads the JSON and PNG written by msdf-atlas-gen. The JSON is parsed with RapidJSON under size and depth limits; the PNG size must match the JSON, bounds must lie inside the atlas, numbers must be finite, and `yOrigin: bottom` atlases are normalised to a top-left origin. `findMsdfAtlas(dir, basename)` locates the pair and `parseMsdfAtlasJson(text)` parses JSON you already hold.
- `generateSdfAtlas(ttf, options)` / `generateSdfAtlasFromFile(path, options)` rasterise a TrueType font into a single-channel SDF atlas with stb_truetype (shelf packing, printable ASCII at 44 px per em by default; `SdfAtlasOptions` changes the ranges, size and padding). **Trusted fonts only**: stb_truetype does not range-check a font's internal offsets, so the wrapper validates the table directory but cannot make a hostile font safe.

MSDF atlases are produced offline with msdf-atlas-gen; text shaping and layout belong to the consuming renderer.

### Video component (`vne::io::video`, `VNEIO_BUILD_VIDEO`)

`IVideoSource` opens a file or a camera and delivers RGBA8 `VideoFrame`s (top row first, with `timestamp_s`) through a non-blocking `pollFrame()`. `createVideoSource()` returns this build's backend, named by `videoBackendName()`. Frames are capped at 16384 per side, the decode thread is joined by `close()` and the destructor, and no exception leaves the API.

CMake compiles exactly one backend (`VNEIO_VIDEO_BACKEND`, default `auto`):

| Platform | Backend | Files | Cameras |
|----------|---------|-------|---------|
| Linux | FFmpeg | `ffmpeg_video_source.cpp` + `ffmpeg_camera_v4l2.cpp` | V4L2: every `/dev/videoN` that captures video (metadata and IR nodes are skipped) |
| Windows | FFmpeg | `ffmpeg_video_source.cpp` + `ffmpeg_camera_dshow.cpp` | DirectShow video inputs |
| macOS, iOS | AVFoundation | `avfoundation_video_source.mm` | Built-in cameras; USB and Continuity cameras from macOS 14 / iOS 17 |
| Web (Emscripten) | HTML video element | `web_video_source.cpp` | The browser's default camera (`getUserMedia`); no listing |
| Anything else, or FFmpeg not found | null | `null_video_backend.cpp` | None |

Without libavdevice the FFmpeg backend still plays files and uses `ffmpeg_camera_null.cpp`. `createNullVideoSource()` always returns the null source, for use in tests.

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

`AssetIO` is an optional facade over the three adapters. Registration is not thread-safe: register every loader during setup. After that, load calls only read the registry and the bundled loaders are stateless, so several threads may load through one `AssetIO`.

```cpp
vne::io::AssetIO io;
io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());
io.registerImageLoader(std::make_unique<vne::io::image::StbImageLoader>());
io.registerVolumeLoader(std::make_unique<vne::io::volume::VolumeFileLoader>());

auto mesh   = io.loadMesh(vne::io::LoadRequest{vne::io::AssetType::eMesh, "robot.obj"});
auto image  = io.loadImage(vne::io::LoadRequest{vne::io::AssetType::eImage, "albedo.png"});
auto volume = io.loadVolume(vne::io::LoadRequest{vne::io::AssetType::eVolume, "ct.nrrd"});
```

If every accepting loader fails, the last failure is returned; if none accepts the request, the result is `eUnsupportedFormat` (building that message allocates, so `std::bad_alloc` can propagate from this path). `AssetIO` is built only when both the mesh and image components are (`vne::io::AssetIO`).

### Shared headers and types

All paths are relative to `include/vertexnova/io/`.

| Header | Role |
|--------|------|
| `vneio.h` | Umbrella include for the full API surface (`#include <vertexnova/io/vneio.h>`). |
| `asset_io.h`, `asset_loader.h`, `load_request.h` | `AssetIO`, `IAssetLoader`, `AssetType` / `LoadRequest` / `LoadResult<T>`. |
| `export.h` | `VNEIO_API` symbol export macro (the one header with preprocessor branches). |
| `common/status.h` | `ErrorCode`, `Status`, `Result<T>`. |
| `common/binary_io.h`, `common/safe_size.h`, `common/referenced_path.h`, `common/paths.h` | Binary reads, overflow-safe sizes, same-folder path rule, path string helpers. |
| `image/image.h` | `Image`, `ImageFormat`, `ImageLoadOptions`, `loadImage`, `loadImageRgba8`, `saveImage`. |
| `image/image_loader.h`, `image/stb_image_loader.h` | `IImageLoader`, `StbImageLoader`. |
| `volume/volume.h` | `Volume`, `VolumePixelType`, `AnatomicalSpace`. |
| `volume/volume_loader.h`, `volume/volume_file_loader.h` | `IVolumeLoader`, `loadVolume`, `VolumeLoadHints`, `VolumeFileLoader`. |
| `volume/volume_format.h` | `parseVolumePath`, `VolumePathDescriptor`, `VolumeLoadRoute`. |
| `volume/nrrd_loader.h`, `volume/mhd_loader.h`, `volume/tar_slice_volume_loader.h`, `volume/gzip_flat_volume_loader.h` | `loadNrrd`, `loadMhd`, `loadTarSliceVolume`, `loadGzipFlatVolume` and their layout types. |
| `volume/volume_exporter.h` | `exportNrrd`, `exportMhd`. |
| `volume/volume_utils.h` | `computeValueRange`, `windowToUint8`, `autoWindowToUint8`, `resolveVolumeArchiveVariant`. |
| `mesh/mesh.h` | `Mesh`, `VertexAttributes`, `Submesh`, `Material`. |
| `mesh/mesh_loader.h`, `mesh/assimp_loader.h` | `IMeshLoader`, `loadMesh`, `MeshLoadOptions`, `AssimpLoader`. |
| `mesh/mesh_exporter.h`, `mesh/mesh_utils.h` | `exportObj`; `smoothNormals`, `filterByMaterial` / `extractMaterial` / `excludeMaterials`, `recomputeBounds`. |
| `font/font_atlas.h` | Font atlas data model (`FontAtlas`, `FontGlyph`, `FontMetrics`, `KerningPair`). |
| `font/msdf_atlas_loader.h` | msdf-atlas-gen JSON + PNG loader (`loadMsdfAtlas`, `parseMsdfAtlasJson`, `findMsdfAtlas`). |
| `font/sdf_atlas_generator.h` | TTF SDF atlas generator (`generateSdfAtlas`, `generateSdfAtlasFromFile`, `SdfAtlasOptions`). |
| `video/video_source.h` | `IVideoSource`, `VideoFrame`, `CameraInfo`, `createVideoSource`, `createNullVideoSource`, `videoBackendName`. |
| `version.h` | Generated at configure time: `VNEIO_VERSION_STRING`, `kVersionMajor/Minor/Patch`. |

## Quick start

### Mesh

```cpp
#include <vertexnova/io/mesh/assimp_loader.h>

vne::io::mesh::MeshLoadOptions opts;
opts.generate_barycentrics = true;
opts.normalize_to_unit_sphere = true;

auto result = vne::io::mesh::loadMesh("model.obj", opts);
if (!result.ok()) {
    fprintf(stderr, "Load failed: %s\n", result.status.toString().c_str());
    return;
}
// result->vertices, result->indices, result->parts, result->materials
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
#include <vertexnova/io/volume/volume_file_loader.h>

// NRRD, MetaImage, .tar/.tar.gz slice stacks and .bin-gz dense grids, picked by the path.
auto result = vne::io::volume::loadVolume("scan.nrrd");
if (result.ok()) {
    const vne::io::volume::Volume& vol = result.value;
    // vol.dims, vol.spacing, vol.origin, vol.pixel_type, vol.data
    const float voxel = vol.readVoxelAt<float>(linear_index);
}
```

### Font and video

```cpp
#include <vertexnova/io/font/sdf_atlas_generator.h>
#include <vertexnova/io/video/video_source.h>

auto atlas = vne::io::font::generateSdfAtlasFromFile("karla.ttf");   // trusted fonts only
if (atlas.ok()) {
    const auto* glyph = atlas->findGlyph('A');
}

// Owned by the application and kept alive across frame callbacks.
std::unique_ptr<vne::io::video::IVideoSource> video = vne::io::video::createVideoSource();
const bool is_open = video->openFile("clip.mp4");

// One iteration per frame, called from the application's frame loop. On Emscripten, register it with
// emscripten_set_main_loop() instead of looping, so the browser can process media events between polls.
void onFrame() {
    if (!app_is_running || !is_open || !video->isOpen()) {
        return;
    }
    if (auto frame = video->pollFrame()) {   // never blocks; empty until a frame is due
        // frame->width, frame->height, frame->rgba, frame->timestamp_s
    }
    renderFrame();
}
```

## Integration with other VertexNova modules

| Module | How vneio uses it |
|--------|-------------------|
| **vne::common** | Shared utilities and base types (via `deps/internal/vnecommon`). |
| **vne::logging** | Internal diagnostics via `VNE_LOG_*` macros; configure logging in the host app for sink output (mirrors [vnelogging](https://github.com/vertexnova/vnelogging)). |

vneio depends only on vnecommon and vnelogging. Loaded data (`Mesh`, `Image`, `Volume`, `FontAtlas`, `VideoFrame`) is consumed directly by the application or by a scene or rendering layer such as vnescene.

## Build configuration (CMake)

The root `CMakeLists.txt` includes one module per topic from `cmake/` and adds the libraries from `src/CMakeLists.txt`. [cmake/README.md](../../../cmake/README.md) describes the include order, each module, the targets and the platform defaults.

| Option | Default | Description |
|--------|---------|-------------|
| `VNEIO_BUILD_MESH` | ON | Build mesh component (requires Assimp). |
| `VNEIO_BUILD_IMAGE` | ON | Build the image and volume components (stb_image and NrrdIO are vendored under `deps/external`; zlib is used when found). |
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
| `vne::io::image` | Image + Volume components (`vneio_image`). |
| `vne::io::font` | Font atlas loading and baking (needs `vne::io::image`). |
| `vne::io::video` | Video source (only when `VNEIO_BUILD_VIDEO=ON`). |
| `vne::io::AssetIO` | The `AssetIO` registry; exists only when both mesh and image are built. |

### Dependency layout

Third-party code and where it comes from:

| Library | Source |
|---|---|
| Assimp | A parent's `assimp` target if present; else `deps/external/assimp` (submodule); else a system install via `find_package(assimp)`. |
| stb_image, stb_image_write, stb_image_resize2 | `deps/external/stb_image` (committed). |
| stb_truetype 1.26 | `deps/external/stb_truetype` (committed; compiled with `STBTT_STATIC`, so its symbols cannot clash with another copy). Font baking is for trusted fonts only. |
| RapidJSON 1.1.0 | `deps/external/rapidjson` (committed copy of the version Assimp pins). Used by the font atlas loader. |
| NrrdIO | A parent's `NrrdIO` target; else `deps/external/nrrdio`; else `find_package(nrrdio)`. |
| zlib | System ZLIB, else Assimp's `zlibstatic`, else the Emscripten port. If none exists, `gzip_null.cpp` is compiled and `gzipSupported()` is false. |
| FFmpeg (video, optional) | System install or `FFMPEG_ROOT`. LGPL (or GPL, depending on how it was built): link it dynamically. |
| vnelogging, vnecommon | A parent's targets if present; else `deps/internal`. |

**Backends are chosen by CMake, not by `#if`.** Optional behaviour is a different `.cpp` file, for example `gzip_zlib.cpp` / `gzip_null.cpp`, one video backend file (`ffmpeg_video_source.cpp`, `avfoundation_video_source.mm`, `web_video_source.cpp` or `null_video_backend.cpp`), and one `ffmpeg_camera_<platform>.cpp`. The only header with preprocessor conditionals is `export.h`; `scripts/ci/check_sources.sh` enforces this (plus file banners and plain-ASCII text) in CI.

## API documentation (Doxygen)

Template: `docs/doxyfile.in`. Run `./scripts/tools/generate-docs.sh --api-only`: it configures `build/docs` with `-DVNEIO_BUILD_DOCS=ON` and builds the `vneio_doc_doxygen` target. See [**docs/README.md**](../../README.md) for the index of this folder.

HTML output lands under `${CMAKE_BINARY_DIR}/docs/html/` (`build/docs/docs/html/index.html` with the script).

## Testing

GoogleTest-based tests cover mesh, image, volume, font and video loading, registry dispatch, hostile inputs (overflowing headers, path traversal, bombs, truncated archives and fonts), concurrency, and the helper utilities. Test files for optional features are added by CMake only when the feature is built. Missing fixtures fail the test (they are committed to the repository). After configuring with `-DVNEIO_BUILD_TESTS=ON`, build and run:

```bash
cmake --build build
ctest --output-on-failure
```

Test assets live in `testdata/` (small meshes, textures, volumes and tar / gzip archives including a decompression bomb, a font and an MSDF atlas, a tiny MP4; no LFS required; see [testdata/README.md](../../../testdata/README.md)). `./scripts/build_macos.sh -a test --dev` (or the Linux/Windows equivalent) configures, builds and runs everything in one go; the other platform scripts are listed in [scripts/README.md](../../../scripts/README.md).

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

# VneIo - Examples

Headless (no window, no GPU) programs that use **VertexNova I/O** through its public API. Each example is one `NN_name.cpp` file with its own `main()` and does one job in about 100 lines. Shared helpers live in [`common/example_utils.h`](common/example_utils.h).

Every example follows the same shape:

- an optional input path as the first argument, defaulting to a file under [`testdata/`](../testdata/) (see [`testdata/README.md`](../testdata/README.md));
- it logs what it did, and any failure as a one-line `Status`;
- it exits with a non-zero code when something fails. One exception: `10_VideoFrames` built with the null video backend cannot open the clip and decodes and saves no frames, yet exits with zero, because failing to open is the null backend's correct behaviour. A zero exit there does not mean video decoding worked;
- files it writes go to `VNEIO_TEST_OUTPUT_DIR` (`<build>/test_output`).

## Building

```bash
# Dev preset (typical local workflow: tests + examples)
cmake -B build -DVNEIO_DEV=ON
cmake --build build

# Or with a platform script (configures, builds, then runs the tests)
./scripts/build_macos.sh -t Debug -a test --dev

# Examples only (when not using VNEIO_DEV)
cmake -B build -DVNEIO_BUILD_EXAMPLES=ON
cmake --build build
```

Examples are **disabled** for `VNEIO_CI=ON`, `ENABLE_COVERAGE=ON`, and for iOS/Web targets (see [cmake/VneIoOptions.cmake](../cmake/VneIoOptions.cmake) and `examples/CMakeLists.txt`). 09 needs `VNEIO_BUILD_FONT` (on by default) and 10 needs `VNEIO_BUILD_VIDEO=ON` (add `--with-video` to a build script).

Executables are written to **`build/bin/examples/`** (the exact path depends on your build directory).

## Running

```bash
./build/bin/examples/02_LoadImage                       # uses testdata/textures/sample.png
./build/bin/examples/02_LoadImage ~/Pictures/photo.jpg  # or any file you pass
```

## Examples

| # | Source | Executable | What it shows |
|---|--------|------------|---------------|
| 01 | [`01_library_info.cpp`](01_library_info.cpp) | `01_LibraryInfo` | Library version, which module accepts which path, the error codes. Touches no files |
| 02 | [`02_load_image.cpp`](02_load_image.cpp) | `02_LoadImage` | `loadImageRgba8`, `loadImage` with options, resize and channel conversion, `saveImage` in every format |
| 03 | [`03_load_volume.cpp`](03_load_volume.cpp) | `03_LoadVolume` | `loadVolume` for NRRD, MetaImage, tar slice stacks and gzip dense grids; layout hints (also for the sample datasets); value range |
| 04 | [`04_export_volume.cpp`](04_export_volume.cpp) | `04_ExportVolume` | `exportNrrd` / `exportMhd` (attached, detached, inline) and a reload check of every file |
| 05 | [`05_load_mesh.cpp`](05_load_mesh.cpp) | `05_LoadMesh` | `loadMesh` with default and tuned `MeshLoadOptions`; submeshes and materials |
| 06 | [`06_asset_io.cpp`](06_asset_io.cpp) | `06_AssetIO` | One `AssetIO` registry for images, meshes and volumes, driven by `LoadRequest` |
| 07 | [`07_volume_windowing.cpp`](07_volume_windowing.cpp) | `07_VolumeWindowing` | `computeValueRange`, `autoWindowToUint8`; mid-slices and a maximum-intensity projection as PNG |
| 08 | [`08_mesh_processing.cpp`](08_mesh_processing.cpp) | `08_MeshProcessing` | Crease-angle `smoothNormals`, `extractMaterial` / `excludeMaterials`, `exportObj`, smoothing on load |
| 09 | [`09_font_atlas.cpp`](09_font_atlas.cpp) | `09_FontAtlas` | `generateSdfAtlasFromFile` (trusted fonts only) and `loadMsdfAtlas`; glyph and kerning lookup |
| 10 | [`10_video_frames.cpp`](10_video_frames.cpp) | `10_VideoFrames` | `createVideoSource`, polling frames, saving the first one as PNG; `--list-cameras` prints the cameras, `--camera [id]` saves a camera frame |

## Common helpers (`common/`)

| File | Purpose |
|------|---------|
| [`example_utils.h`](common/example_utils.h) | `LoggingGuard` (RAII logging setup), `inputPath` / `testdataPath` / `outputPath`, `succeeded` (log a `Status`), `check`, printers for `Volume` and `Mesh` |
| [`sample_volume_datasets.h`](common/sample_volume_datasets.h) | Layouts of the Stanford CThead and MRbrain slice stacks and the BrainWeb T1 grid, and `sampleDatasetHints` (used by `03_LoadVolume <volume> <dataset>`) |

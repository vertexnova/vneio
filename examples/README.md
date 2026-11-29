# VneIo - Examples

Headless (no window, no GPU) programs that exercise **VertexNova I/O** through the public API: images, volumes, meshes, and the unified `AssetIO` registry. Each example is a single `NN_name.cpp` file with its own `main()` (logic in `namespace vne::io::examples`) and builds as a **standalone executable**; shared helpers live in [`common/example_utils.h`](common/example_utils.h).

Small fixtures live under [`testdata/`](../testdata/); see [`testdata/README.md`](../testdata/README.md) for layout and path rules. Example **07** uses only synthetic files under **`VNEIO_TEST_OUTPUT_DIR`** (typically `CMAKE_BINARY_DIR/test_output`), via `tmpPath()` in [`common/example_utils.h`](common/example_utils.h), and does not need `testdata/`.

## Building

```bash
# Dev preset (typical local workflow: tests + examples)
cmake -B build -DVNEIO_DEV=ON
cmake --build build

# Or with a platform script (builds, then runs the tests)
./scripts/build_macos.sh -t Debug -a configure_and_build --dev

# Examples only (when not using VNEIO_DEV)
cmake -B build -DVNEIO_BUILD_EXAMPLES=ON
cmake --build build
```

Examples are **disabled** for `VNEIO_CI=ON`, `ENABLE_COVERAGE=ON`, and for iOS/Web targets (see root `CMakeLists.txt` and `examples/CMakeLists.txt`).

Examples link `vne::logging` and configure it with `LoggingGuard`, so the library's own log lines (at DEBUG and above) go to the same console as the example output.

Examples 08-11 write PNG and OBJ output under `VNEIO_TEST_OUTPUT_DIR`; 10 needs `VNEIO_BUILD_FONT` (on by default) and 11 needs `VNEIO_BUILD_VIDEO=ON` (add `--with-video` to a build script).

Executables are written to **`build/bin/examples/`** (exact path depends on your build directory name).

## Running

Run from the repository root (or ensure `VNEIO_TESTDATA_DIR` points at `testdata/` - CMake sets this to an absolute path for configured builds):

```bash
./build/bin/examples/01_LibraryInfo
./build/bin/examples/02_ImageLoading
./build/bin/examples/03_VolumeLoading
# ... etc.
```

If `testdata/` is missing or paths are wrong, several examples **soft-skip** file-based sections and still exit 0; check the console output.

---

## Examples

| # | Source | Executable | What it covers |
|---|--------|------------|----------------|
| 01 | [`01_library_info.cpp`](01_library_info.cpp) | `01_LibraryInfo` | Supported formats, pixel types, loader registries, `Status`; linkage smoke test, **no file I/O** |
| 02 | [`02_image_loading.cpp`](02_image_loading.cpp) | `02_ImageLoading` | `Image` load / inspect / resize / save; `testdata/textures/sample.png` |
| 03 | [`03_volume_loading.cpp`](03_volume_loading.cpp) | `03_VolumeLoading` | `NrrdLoader` on `testdata` NRRDs; synthetic MHD write/load; `MhdLoader` + `LoadRequest` |
| 04 | [`04_volume_export.cpp`](04_volume_export.cpp) | `04_VolumeExport` | `VolumeExporter` round-trip: attached NRRD, detached NRRD (`.nhdr` + `.raw`), MHD + RAW, inline MHA |
| 05 | [`05_mesh_loading.cpp`](05_mesh_loading.cpp) | `05_MeshLoading` | `AssimpLoader`, `Mesh` inspection, AABB, OBJ export + reload; `testdata/meshes/minimal.stl` |
| 06 | [`06_asset_registry.cpp`](06_asset_registry.cpp) | `06_AssetRegistry` | `AssetIO` registry, `LoadRequest`, `LoadResult<T>` for image / volume / mesh |
| 07 | [`07_performance.cpp`](07_performance.cpp) | `07_Performance` | Load-time benchmarks with **synthetic** assets under `VNEIO_TEST_OUTPUT_DIR`; **no `testdata` required** |
| 08 | [`08_volume_preview.cpp`](08_volume_preview.cpp) | `08_VolumePreview` | Loads the checkerboard from both NRRD and MetaImage and checks the voxels match; value range, auto-window, mid-slices and a maximum-intensity projection as PNG; dataset presets; `.tar`/`.tar.gz` lookup |
| 09 | [`09_mesh_processing.cpp`](09_mesh_processing.cpp) | `09_MeshProcessing` | Crease-angle normal smoothing, split by material, OBJ export, smoothing while loading |
| 10 | [`10_font_atlas.cpp`](10_font_atlas.cpp) | `10_FontAtlas` | Bake an SDF atlas from a TTF (trusted fonts only); load an msdf-atlas-gen atlas. Needs `VNEIO_BUILD_FONT` |
| 11 | [`11_video_frames.cpp`](11_video_frames.cpp) | `11_VideoFrames` | Poll frames from the test clip and save one as PNG. Needs `VNEIO_BUILD_VIDEO=ON` |

---

## Common helpers (`common/`)

| File | Purpose |
|------|---------|
| [`example_utils.h`](common/example_utils.h) | `LoggingGuard` (RAII logging setup), `printSection`, `check`, timing helpers, printers for `Volume` / `Mesh` / `Status` |

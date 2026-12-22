# Test data

Small, committed fixtures for **VneIo** unit tests (`TestVneIo`) and **examples** under `examples/`. Nothing here uses Git LFS or extra submodules.

## Layout

| Directory | Role |
|-----------|------|
| `textures/` | Raster images (several formats) for `loadImage` / `StbImageLoader` and image pipeline demos. |
| `volumes/` | NRRD and MetaImage (MHD + RAW, MHA) volumes for `loadNrrd` / `loadMhd` / `loadVolume` and the volume tests. |
| `meshes/` | Tiny meshes (STL, PLY, USD) for `loadMesh` / `AssimpLoader` and mesh examples. |
| `fonts/` | A TrueType font for the SDF baker and a real msdf-atlas-gen atlas (JSON + PNG). See [`fonts/README.md`](fonts/README.md). |
| `videos/` | A one-second MP4 and its reference first frame for the video tests. See [`videos/README.md`](videos/README.md). |

## Files

### `textures/`

Same test pattern exported to multiple formats so loaders can be exercised without large assets:

- `sample.png`, `sample.jpg`, `sample.jpeg`, `sample.bmp`, `sample.gif`, `sample.tga`

Examples and `tests/image/image_test.cpp` typically use `textures/sample.png`.

### `volumes/`

- **`small3d.nrrd`** - Attached NRRD, 4x4x4 `uint8`, voxel values 0...63 (ramp). Used by volume tests and examples.
- **`small3d.mhd`** + **`small3d.raw`** - Detached MetaImage with the **same** 4x4x4 uchar volume as `small3d.nrrd`.
- **`small3d.mha`** - Single-file MetaImage variant of the same volume.
- **`an-hist.nrrd`** - 1D NRRD (256-bin histogram, ASCII encoding); used for loader smoke tests.
- **`fool.nrrd`** - 2D NRRD; tests expect depth padded to 1 when loaded as a volume.
- **`checkerboard/`** - `checkerboard.nrrd` and `checkerboard.mhd` + `checkerboard.zraw` (zlib-compressed raw data), the same volume in both formats.
- **`archives/`** - 4x4x4 fixtures for the archive loaders: `slices_4x4x4_u16be.tar` and `.tar.gz` (numbered 16-bit big-endian slices), `slices_from3_4x4x4_u16be.tar` (slice numbering that starts at 3), `flat_4x4x4_uint8.bin-gz` (gzip dense grid) and `bomb_4x4x4_uint8.bin-gz` (1 MiB of zeros, far more than the 64 bytes a 4x4x4 `uint8` layout declares, used to test the decompression bound). `scripts/tools/make_volume_archive_fixtures.py` regenerates them.

### `meshes/`

- **`minimal.stl`**, **`minimal.ply`** - Minimal triangle geometry for mesh load / round-trip examples.
- **`minimal.usd`** - Tiny USDA scene (single triangle) for USD coverage via Assimp.

## How paths are resolved

- **CMake builds** set `VNEIO_TESTDATA_DIR` to an **absolute** path: `<source-root>/testdata` (see root `CMakeLists.txt` and `tests/CMakeLists.txt`, `examples/CMakeLists.txt`).
- **Tests** use `vne::io::test::getTestdataPath("relative/path")` (from `tests/test_support.h`) so paths work regardless of the test binary location.
- **Examples** concatenate `VNEIO_TESTDATA_DIR` with paths such as `textures/sample.png` or `meshes/minimal.stl`.

If you run a binary by hand without those definitions, run it from the **repository root** with a relative `testdata/` tree, or define `VNEIO_TESTDATA_DIR` yourself to point at this directory.

## Adding data

Prefer **tiny** files (low resolution, few vertices) so the repo stays fast to clone and CI stays quick. Keep names stable if tests reference them by path.

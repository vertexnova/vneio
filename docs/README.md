# VneIo documentation

This directory holds **design notes**, **diagram sources**, and the **Doxygen** template for API HTML. The public C++ API lives under `include/vertexnova/io/`; narrative architecture and CMake integration are described in the guides below.

## Architecture and usage

| Resource | Description |
|----------|-------------|
| [**vertexnova/io/vneio.md**](vertexnova/io/vneio.md) | End-to-end module design: layers, loaders, `AssetIO`, build options, integration patterns, and links to diagrams. Start here for "how vneio fits together." |

## Diagrams (Draw.io)

Sources are **`.drawio`** files under [`vertexnova/io/diagrams/`](vertexnova/io/diagrams/). Export to PNG when you need checked-in previews referenced from Markdown (e.g. in `vneio.md`): open the file in [diagrams.net](https://app.diagrams.net) and use File > Export as > PNG. `context`, `component` and `class` are single pages; export the first page of `runtime.drawio` as `runtime.png`, and the other tabs only if you want to show them.

| File | Typical use |
|------|-------------|
| `context.drawio` | System / context view: vneio, its applications and the third-party libraries it uses |
| `component.drawio` | Public headers vs `src/` layout, per component (common, image, volume, mesh, font, video) |
| `class.drawio` | Loader interfaces and adapters, `AssetIO`, the data structs, font atlas and video source types |
| `runtime.drawio` | Five tabs: asset load pipeline, mesh load, volume load, video frames, font atlas |

## API reference (Doxygen)

| File | Role |
|------|------|
| [**doxyfile.in**](doxyfile.in) | Doxygen configuration template (`@CMAKE_PROJECT_NAME@`, `@PROJECT_SOURCE_DIR@`, `@CMAKE_BINARY_DIR@`, version, and `INPUT` paths are filled by CMake `configure_file`). |

HTML output directory is set to **`${CMAKE_BINARY_DIR}/docs`** in the template (Doxygen's usual `html/` subfolder holds the site).

**Generating docs**

1. Install [Doxygen](https://www.doxygen.nl/) (and [Graphviz](https://graphviz.org/) `dot` for call graphs; the template reads `@DOXYGEN_HAVE_DOT@`).
2. Run `./scripts/tools/generate-docs.sh --api-only`. It configures `build/docs` with **`-DVNEIO_BUILD_DOCS=ON`** and builds the **`vneio_doc_doxygen`** target; the site is `build/docs/docs/html/index.html`.

[cmake/VneIoDocs.cmake](../cmake/VneIoDocs.cmake) creates that target itself rather than using `enable_doxygen()` from vnecmake: that module keys on `ENABLE_DOXYGEN`, which the embedded vnelogging reads too, and both would define `doc_doxygen`. `./scripts/tools/generate-docs.sh` without options also checks Markdown links (when `markdown-link-check` is installed) and prints a Doxygen-tag coverage heuristic.

## See also

- Repository [README.md](../README.md) - overview, features, quick start, and links back to these docs.
- [CONTRIBUTING.md](../CONTRIBUTING.md) and [CODING_GUIDELINES.md](../CODING_GUIDELINES.md) - contribution and style expectations.

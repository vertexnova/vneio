# Example 09 — mesh processing

Builds a small folded two-material mesh and shows `mesh_utils`:

- `smoothNormals` averages normals across a fold within a crease angle and keeps sharper edges hard (60 degrees
  smooths the 40 degree fold; 20 degrees leaves it).
- `extractMaterial` / `excludeMaterials` split by material name (case-insensitive) with compacted vertices.
- `exportObj` writes the result under `VNEIO_TEST_OUTPUT_DIR`.
- `AssimpLoaderOptions::smooth_normals_max_angle_deg` smooths while loading.

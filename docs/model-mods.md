# Character model authoring

Build a self-contained `.bmodel` from a rigged mesh and PNG textures you have permission to use. The packer runs offline with Python 3.11+ and Pillow. It needs no disc, game executable or original character model.

Format v1 supports one target, `bianca-adult-normal` (target ID 1). This replaces adult Bianca in her regular field outfit. The game supplies the animation. Childhood, other outfits and other characters are outside this target. Use a build that implements model loading and a GPU renderer. The v0.0.2-preview downloads predate this interface.

## Try the sample

From the checkout root, choose a new directory for the example. These commands generate an original eight-face diamond, two color schemes and a small rig. The final command runs the disc-free tests.

```sh
python3 -B tools/test_model_pack.py --sample out/example
python3 -B tools/model_pack.py out/example/model.json red out/red.bmodel
python3 -B tools/model_pack.py out/example/model.json blue out/blue.bmodel
python3 -B tools/test_model_pack.py
```

On Windows, use `py -3` in place of `python3`. The output directory is created as needed. To intentionally replace an existing file, add `--replace`. A failed conversion leaves the previous file in place.

## Try it in the game

1. Quit the game. Copy the packages into `mods/models/` inside the player's data directory. In RecompLauncher, use **Open Mods Folder** and create a `models` directory inside it. Source builds use `.local/run/mods/models/` under the checkout.
2. Launch with `--model red` or `--model blue`. Use only the filename stem. For the default slot, copy one package as `active.bmodel` and launch with `--models` or enable **Character model** in RecompLauncher.
3. Check the same field scene with the regular adult outfit. Look for `[model]` in the log. Turn the character around and walk a few steps to check shoulder, knee and hand motion. Try each color in a separate launch.
4. Launch again with the option off and no model flags to restore the original. A missing or invalid package falls back to the original model. If a model appears only in some scenes, check the target, outfit and renderer first.

Selection is opt-in. A filename stem accepts 1 to 32 lowercase ASCII letters, digits or hyphens. Pick portable names such as `red-coat`. A package works across the supported languages. This feature does not edit the disc or create a separate memory card. Use a backup for experiments. The `--mods` option is for disc resource replacements and is independent of this switch.

## Prepare the mesh

Set the rest pose before export. Stand upright with arms relaxed at the sides, feet centered around the origin, soles at Y = 0 and the top at Y = 1. Positive Y points up, positive Z points forward and positive X points to the character's left. Bake transforms into model space. Transform normals with the inverse transpose and normalize them. Apply the same translation and uniform scale to the joint centers as to the mesh.

The runtime binds this pose to game motion. Supply joint centers as **absolute model-space pivots**, with identity rest axes. A T-pose will keep the arms out. An unweighted OBJ alone cannot recover a rig. For accessories, weight rigid parts to a single bone or blend between nearby joints. Inspect the silhouette at normal gameplay distance before refining the face.

### Skeleton

Use these exact case-sensitive names for both pivot keys and influences. The slot order and parents are fixed. Every pivot is required, including unused slots. An unused leaf can share its parent's pivot. The sample puts all pivots at the diamond's center for demonstration. Set your own joint locations for a character.

| Slot | Name | Parent |
| ---: | --- | --- |
| 0 | root | none |
| 1 | hips | root |
| 2 | spine | hips |
| 3 | chest | spine |
| 4 | neck | chest |
| 5 | head | neck |
| 6 | upperarm_L | chest |
| 7 | forearm_L | upperarm_L |
| 8 | hand_L | forearm_L |
| 9 | upperarm_R | chest |
| 10 | forearm_R | upperarm_R |
| 11 | hand_R | forearm_R |
| 12 | thigh_L | hips |
| 13 | shin_L | thigh_L |
| 14 | foot_L | shin_L |
| 15 | thigh_R | hips |
| 16 | shin_R | thigh_R |
| 17 | foot_R | shin_R |
| 18 | braid | chest |
| 19 | braidTip | braid |
| 20 | skirt | hips |

## Write the recipe

Use UTF-8 JSON with unique keys. Start from the complete generated `out/example/model.json`. All input files must be inside the recipe directory or one of its subdirectories. Use relative paths. The packer never writes input paths, filenames, source text or PNG metadata into a model.

| Field | Value |
| --- | --- |
| `version` | Integer `1` |
| `target` | `"bianca-adult-normal"` |
| `pivots` | Object mapping each bone name to `[x, y, z]` |
| `variants` | Object mapping each variant name to its complete set of material names and PNG paths |
| Mesh source | Use either `obj` and `weights`, or `vertices` and `triangles` |

Each variant names exactly the same materials. Build one package per variant. Shared textures may use the same input file. For example, this value for `variants` changes the cloth while preserving the trim.

```json
{
  "red":  {"cloth": "red.png",  "trim": "trim.png"},
  "blue": {"cloth": "blue.png", "trim": "trim.png"}
}
```

Use 1 to 4 diffuse PNG textures with straight alpha. Supply opaque pixels for solid fabric and transparent pixels for cutouts. Faces are two-sided. Each width and height must be a power of two from 1 through 2048. The combined limit per package is 8,388,608 texels. Bake other material effects into the colors. Materials are numbered from zero in sorted name order.

### OBJ with separate weights

Set `obj` to a relative OBJ path. Set `weights` to an array with one object for each `v` in file order, including unused positions. For example, `{"chest": 0.75, "upperarm_L": 0.25}` blends the left shoulder. Keep one to four named influences per vertex, each in [0, 1] and totaling one. Remove weaker influences and renormalize before export.

Export a triangular mesh with `v x y z`, `vt u v`, `vn x y z` and exactly three positive, one-based `v/vt/vn` references per face. Define each referenced record before use. Set `usemtl` before the first face and use names that match the variant keys. The packer ignores `mtllib`, object, group and smoothing declarations. It flips OBJ V once from bottom to top origin. UV seams and split normals create separate packed vertices that share the same position weights. Count vertices after this split.

### Indexed input for exporters

To write a recipe directly from a mesh tool, omit `obj` and `weights`. Walk the triangulated face corners, copy each position's influences to each split corner and emit these two arrays.

- `vertices` uses `[x, y, z, nx, ny, nz, u, v, weights]`. UV origin is already top left. Split a vertex whenever UVs or normals differ.
- `triangles` uses `[i, j, k, materialName]` with three distinct zero-based indices into `vertices`.

For example, replace the mesh fields in the generated diamond recipe with the following fragment to make a single weighted triangle. Keep its pivots and variants.

```json
{
  "vertices": [
    [-0.25, 0, 0, 0, 0, 1, 0, 1, {"hips": 1}],
    [ 0.25, 0, 0, 0, 0, 1, 1, 1, {"hips": 1}],
    [ 0,    1, 0, 0, 0, 1, 0.5, 0, {"chest": 0.5, "head": 0.5}]
  ],
  "triangles": [[0, 1, 2, "top"]]
}
```

## Binary reference for other exporters

All fields are little-endian and tightly packed, with no padding or trailing data. All floats must be finite. Counts and indices are unsigned 32-bit integers unless specified below.

| Order | Bytes | Contents |
| --- | ---: | --- |
| Header | 28 | Eight ASCII bytes `BIAMOD01`, then target ID, material count, vertex count, triangle count and bone count |
| Pivots | 252 | 21 XYZ triples of float32 in skeleton slot order |
| Vertices | 64 each | 16 float32 values per vertex in the order below |
| Triangles | 16 each | Three vertex indices, then material index |
| Materials | 8 + 4 × width × height each | Width and height immediately followed by row-major RGBA8 bytes, top row first |

A vertex contains XYZ position, XYZ normal, UV, four bone slot IDs and four matching weights. **Bone IDs are exact integer values encoded as float32**, including unused slots. Pad unused influences with slot 0 and weight 0. Use 3 to 65,535 vertices, 1 to 65,535 triangles and exactly 21 bones. Every position and pivot component must be in [-2, 2], normal length in [0.9, 1.1], UV components in [-16, 16] with repeat addressing and slots in [0, 20]. Aim for an exact weight sum of one. The loader allows 0.001 for rounding.

Distribute only packages you are entitled to share. Keep discs, extracted assets, save data and third-party models out of source control.

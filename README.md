# Family Faces

Find every face in your family photos, put names to them, and link the people to a family tree.
Everything runs natively on your own computer in **Blood** — zero Python runtime, zero local web
server, and your photos and names never leave your machine.

- **Native desktop GUI.** Built directly on Blood's `pkg/ui` following the "Light table" system in
  [`DESIGN.md`](DESIGN.md) with Light and Dark modes, command palette (`⌘K`), keyboard shortcuts,
  Photo Viewer, UMAP face map, interactive family tree, and one-click undo/redo.
- **Finds and groups faces.** Runs SCRFD, ArcFace, AdaFace, GenderAge, 2D106 landmarks, and MiVOLO
  ONNX models through Blood C FFI (`libonnxruntime`, dynamically loaded with CoreML EP + CPU
  fallback), then clusters faces with exact UPGMA cosine linkage.
- **Suggests names, never applies them.** Likely matches come with a score, and nothing is named
  until you click. Every change is logged to `history.jsonl` and can be undone from **History**.
- **Builds a family tree.** Add parents, partners, and children, expand hidden generations in place,
  filter people by relationship distance, and export GEDCOM 5.5.1 for Ancestry, FamilySearch, or any
  genealogy app.
- **Dates undated photos.** Estimates when a photo was taken from captions, estimated ages against
  family birth years, and print colourfulness.
- **Shows people across their lives.** Age-band portraits, generational resemblance levels, CIELAB
  composites, and Delaunay face morphs.
- **Full data compatibility.** Reads and writes the exact `<library>/.family-faces/` JSON and NumPy
  `.npy` files, so existing libraries open without migration.

## Requirements

- [Blood](https://github.com/anomalyco/blood) `0.0.27` and Clang 16+
- Optional for live face ML inference: ONNX Runtime shared library (`brew install onnxruntime`, or
  point `$ONNXRUNTIME_LIB` at `libonnxruntime.dylib` / `.so`) and ONNX models in
  `~/.insightface/models/` (or `$FAMILY_FACES_MODELS_DIR`):
  - `det_10g.onnx`, `w600k_r50.onnx`, `genderage.onnx`, `2d106det.onnx` (`buffalo_l`)
  - Optional: `adaface_ir101_webface12m.onnx`, `mivolo_v2.onnx`
- Optional system CLI tools for extra formats/exports: `jpegtran` & `exiftool` (lossless rotation),
  `sips` / `djxl` (HEIC/JXL conversion), `ffmpeg` (morph MP4 video encoding).

## Build & Start

```bash
blood build ff.app.main -o family-faces
./family-faces --library ~/Pictures/Family
```

On first launch, if `clusters.json` is missing and ONNX Runtime is available, Family Faces scans
your album, groups the faces, builds the 2D face map, and opens the native desktop window. The
library folder is saved in `~/.config/family-faces/config.json`, so subsequent runs only need:

```bash
./family-faces
```

Pass `--no-scan` to open the GUI immediately without scanning, or `--data /some/other/folder` to
store `.family-faces` data elsewhere.

## CLI Commands

| Command | What it does |
| --- | --- |
| `./family-faces [--library DIR] [--no-scan]` | Launch the native desktop GUI. |
| `./family-faces scan` | Detect & embed new photos, cluster faces, and build the 2D UMAP map. |
| `./family-faces embed` | Detect faces and compute 512-d ArcFace embeddings via ONNX Runtime. |
| `./family-faces cluster [threshold] [--only-unnamed]` | Regroup faces (default `0.55`; names are kept). |
| `./family-faces map` | Project face embeddings to 2D with native UMAP and generate `atlas.jpg`. |
| `./family-faces attrs` / `age` | Compute portrait quality metrics and estimate ages (`genderage` / `mivolo_v2`). |
| `./family-faces orient [--apply]` / `rotate [--apply]` | Detect sideways photos and optionally rotate losslessly on disk. |
| `./family-faces reembed` | Re-embed aligned faces with AdaFace and build 1024-d 50/50 embeddings. |
| `./family-faces bakeoff` | Run 5-fold album-block cross-validation accuracy evaluation. |
| `./family-faces import-inbox` | Convert and import photos waiting in `<library>/Inbox`. |
| `./family-faces export` | Create `<library>/_by_person/<Name>/` hard links and `people_in_photos.csv`. |
| `./family-faces gedcom [OUT.ged]` | Export `tree.json` to GEDCOM 5.5.1 (stdout or file path). |
| `./family-faces status` | Show library counts and ONNX Runtime availability. |

## Adding photos later

1. Drop photos (JPG, PNG, TIFF, HEIC, JXL, WebP) into `<library>/Inbox`. Subfolders are fine.
2. Click **Process new photos** in the app, or run `./family-faces import-inbox`.
3. Review them under **Imports**.

Sidecar `<photo>.json` metadata files and XMP/MWG region tags saved by Apple Photos, Lightroom, or
Picasa are read automatically during import.

## Workspace Layout

- [`workspace.blood`](workspace.blood) — 6-package Blood workspace:
  - [`pkg/ff.core`](pkg/ff.core) — Config, library I/O, pure-Blood `.npy` v1/v2 reader/writer,
    EXIF/XMP parsing, people/tree/GEDCOM 5.5.1, gallery queries, `_by_person/` export, structural
    diff/undo/redo history, and photo remove/restore.
  - [`pkg/ff.fs`](pkg/ff.fs) — FamilySearch hints, maternal/paternal matching scope, region-to-face
    tag mapping, unlinked-person cleanup, and upload/memory-tag helpers.
  - [`pkg/ff.ml`](pkg/ff.ml) — Linear algebra, Umeyama/LMedS alignment, exact $O(N^2)$ NN-chain
    UPGMA clustering, face similarity across age windows, suggestions, anomaly checks, duplicate
    detection, Bayesian photo dating, search, UMAP 2D projection, Delaunay morphing, and CIELAB
    composites.
  - [`pkg/ff.ort`](pkg/ff.ort) — Dynamic `libonnxruntime` C FFI shim (`csrc/ort_shim.c`), SCRFD /
    ArcFace / AdaFace / GenderAge / 2d106det / MiVOLO pipelines, orientation detection, bakeoff, and
    Inbox import orchestration.
  - [`pkg/ff.ui`](pkg/ff.ui) — Native desktop GUI on `pkg/ui` + `ui.app.Runner` implementing all 5
    sections, 19 routes/sub-views, Photo Viewer, Command Palette, lazy GPU texture upload, and
    Light/Dark palettes.
  - [`app`](app) — Unified CLI and desktop app entry point (`ff.app.main`).

## Settings & Optional FamilySearch Integration

Settings live in `~/.config/family-faces/config.json` (override with `FAMILY_FACES_CONFIG`,
`FAMILY_FACES_LIBRARY`, `FAMILY_FACES_DATA`):

```json
{
  "library": "/Users/you/Pictures/Family",
  "data": "/Users/you/Pictures/Family/.family-faces",
  "album_name": "Family albums",
  "home_person": "Ann Ward"
}
```

Optional FamilySearch tag import and upload stay disabled unless you provide external Node scripts
under `"familysearch": {"connection_script": "...", "upload_script": "..."}`.

## Development & Verification

```bash
blood check
blood test
blood lint
blood build ff.app.main -o family-faces
```

## Licenses

The code is MIT licensed (see [`LICENSE`](LICENSE)). ONNX Runtime C API header
(`pkg/ff.ort/csrc/onnxruntime_c_api.h`) is MIT licensed (Microsoft Corporation). Pretrained face
models are not bundled in this repository and retain their respective upstream licenses.

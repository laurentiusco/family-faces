<div align="center">

<img src="Support/icon.png" width="128" height="128" alt="Family Faces app icon" />

# Family Faces

**A 3.1 MB native family photo organizer, face matcher, and genealogy workbench written in [Blood](https://github.com/anomalyco/blood).**

Point it at a folder of family photos to group faces, name everyone with full undo history, build a family tree, and date unlabeled prints.<br />
Everything runs locally on your machine. No cloud upload, no Python runtime, no local web server.

[Download v0.1.0 (macOS 15+, Apple silicon)](https://github.com/laurentiusco/family-faces/releases/latest) · [Why Family Faces](#why-family-faces) · [What it does](#what-it-does) · [Built with Blood](#built-with-blood) · [System requirements](#system-requirements) · [Install](#install) · [CLI](#cli)

</div>

---

Boxes of scanned family photos break regular photo apps. Consumer libraries want your family's faces on a cloud server, re-organize your folders into opaque databases, and still cannot tell you who a 1954 print might be based on your family tree. Genealogy sites hold the tree and birth years, yet make tagging hundreds of shoebox scans painful.

Family Faces works directly against a plain folder of photos on disk. Your originals stay untouched, and everything the app learns (detected faces, names, clusters, tree links, thumbnails, and edit history) lives inside `<library>/.family-faces` as plain JSON and NumPy `.npy` files. The entire signed `Family Faces.app` bundle, icon included, is 3.1 MB (2.8 MB arm64 binary).

## Why Family Faces

| | Family Faces | Apple Photos | Google Photos | Genealogy sites |
| --- | --- | --- | --- | --- |
| Works on a plain folder without moving originals | Yes | No | No | No |
| Runs 100% locally with no cloud account | Yes | Partial (iCloud default) | No | No |
| Suggests face matches without auto-applying them | Yes | Auto-merges | Auto-merges | Manual |
| Full edit history with one-click undo and redo | Yes | Limited | No | No |
| Built-in family tree with GEDCOM 5.5.1 export | Yes | No | No | Yes |
| Dates undated scans from ages, captions, and print color | Yes | No | No | No |
| Age-window face similarity and generational portraits | Yes | No | No | No |
| Native app bundle size | **3.1 MB** (2.8 MB binary) | System app | Web / cloud | Web / cloud |

## What it does

- **Groups look-alike faces so you name a whole cluster at once.** Detects faces with SCRFD, computes 512-d ArcFace (and optional AdaFace) embeddings, and groups them with exact average-linkage cosine clustering. Review groups one at a time or in a list, split mixed clusters, or bulk-select faces.
- **Suggests names and never applies them silently.** Likely matches appear with similarity scores and supporting evidence from captions, XMP tags, and known prototypes. Nothing is written until you click, and every edit lands in `history.jsonl` with per-change undo, redo, and rolling snapshots.
- **Connects faces to a family tree.** Add parents, partners, and children, expand hidden generations in place, filter your people directory by relationship distance, and export standard GEDCOM 5.5.1 for Ancestry, FamilySearch, or any genealogy tool.
- **Dates undated photos.** Combines dates mentioned in captions, Bayesian estimates from each named person's estimated age against their birth year, and print colourfulness curves to place unlabeled scans on a decade timeline.
- **Compares people across their lives.** Compare facial similarity across custom age windows (for example, "who looked most like my grandmother between ages 20 and 29?"), inspect clear portraits by age band, build CIELAB generational composites, and export Delaunay face morph videos.
- **Syncs optionally with FamilySearch Memories.** When configured with external Node scripts, reads face tags relatives added on FamilySearch to help identify strangers in your albums, and uploads chosen album photos with face rectangles back to FamilySearch. Without those scripts, all FamilySearch features stay off.

## Built with Blood

Family Faces is written in [Blood](https://github.com/anomalyco/blood) (`0.0.27`), a compiled systems language with explicit ownership, effect tracking, and C FFI, paired with a native desktop interface on Blood's `pkg/ui`.

- **Single 2.8 MB native binary (3.1 MB `.app` bundle).** Ahead-of-time native code built with `--opt z --lto full` and `strip`, with no Python interpreter, no bundled browser, and no localhost HTTP server. Opening the app starts a native GPU-backed desktop window directly from the binary.
- **Explicit capability boundaries.** Filesystem I/O (`std.sys.Fs`), ONNX inference (`ff.ort.OrtEngine`), subprocess tools (`std.sys.Process`), and windowing (`ui.WindowHost`) sit behind typed Blood service boundaries. Core storage, clustering, Bayesian dating, FamilySearch scoping, and headless rendering of all 19 UI routes run in `blood test` without opening a window or loading ONNX weights.
- **Direct C FFI to ONNX Runtime.** A 480-line C shim (`pkg/ff.ort/csrc/ort_shim.c`) dynamically loads `libonnxruntime` with CoreML execution provider support and CPU fallback. Everything else runs in pure Blood: NumPy `.npy` v1/v2 I/O, EXIF and XMP region parsing, Umeyama and LMedS face alignment, `O(N^2)` nearest-neighbor-chain UPGMA clustering, 2D UMAP projection, Bowyer-Watson Delaunay morphing, and CIELAB compositing.
- **Light Table desktop UI.** Built directly on `pkg/ui` following [`DESIGN.md`](DESIGN.md), with Light and Dark modes, a `⌘K` command palette, a Photo Viewer with left-to-right face naming and "Nobody else", a canvas-drawn 2D face map, an interactive family tree, and lazy bounded GPU texture uploads.
- **Drop-in library compatibility.** Reads and writes the exact `<library>/.family-faces/` JSON schemas, `history.jsonl` diffs, and `.npy` embedding matrices used by earlier releases, so existing libraries open with no migration step.

## Matching accuracy

Measured on a real library of ~18,000 family photos using `family-faces bakeoff` (5-fold contiguous album-block cross-validation, matching each face only against other album blocks so clothing or background from the same roll cannot leak across folds):

| Model | All faces | Children under 10 | Faces under 80 px |
| --- | --- | --- | --- |
| ArcFace (`buffalo_l`) | 97.2% | 87.8% | 85.4% |
| ArcFace + AdaFace (50/50) | 97.8% | 90.9% | 88.6% |

To enable 50/50 ArcFace + AdaFace matching, place `adaface_ir101_webface12m.onnx` in your models directory and run:

```bash
./family-faces reembed
./family-faces cluster
```

## System requirements

| Component | Minimum | Recommended |
| --- | --- | --- |
| Operating system | macOS 15+ (Apple silicon) or Linux (`x86-64-v3` / `arm64`, glibc 2.27+) | macOS 15+ on Apple silicon (CoreML acceleration for ONNX models) |
| CPU | Apple silicon (`arm64`), `x86-64-v3` (AVX2), or Linux `arm64` (Armv8.2 dotprod; set `BLOOD_CPU=generic` for older arm64) | Apple M1 or newer |
| Memory (RAM) | 4 GB (browsing, naming, clustering small libraries) | 8 GB+ (running ONNX face models and clustering 10,000+ photos) |
| Disk space | ~3.1 MB for `Family Faces.app` + ~20 KB per detected face in `<library>/.family-faces/` | 1.5 GB free if installing all optional ONNX model weights |
| Build toolchain | [Blood](https://github.com/anomalyco/blood) `0.0.27` and Clang 16+ (or Xcode Command Line Tools on macOS) | Blood `0.0.27` |
| Windows | Windows 10/11 (`x86-64-v3`, experimental in Blood `0.x`; needs Clang 16+, `lld-link`, MSVC Build Tools, Windows SDK) | macOS or Linux |

Intel macOS is cross-compile only in Blood `0.0.27`.

### Optional runtime dependencies

You do not need ONNX Runtime or any extra CLI tools to build, test, or browse an already-scanned library. Add them as needed:

- **Live face detection, embeddings, and age estimation.** Install ONNX Runtime (`brew install onnxruntime` on macOS, or point `ONNXRUNTIME_LIB` at `libonnxruntime.dylib` / `libonnxruntime.so`) and place ONNX models in `~/.insightface/models/` (or set `FAMILY_FACES_MODELS_DIR`):
  - Core (`buffalo_l`): `det_10g.onnx`, `w600k_r50.onnx`, `genderage.onnx`, `2d106det.onnx`
  - Optional: `adaface_ir101_webface12m.onnx` (50/50 ArcFace + AdaFace), `mivolo_v2.onnx` (improved age estimation)
- **Extra formats and exports.** Auto-detected on `PATH` when present:
  - `jpegtran` and `exiftool` for lossless JPEG orientation rotation (`orient --apply`)
  - `sips` (built into macOS) or `djxl` for HEIC and JPEG XL conversion during Inbox import
  - `ffmpeg` for MP4 encoding of "growing up" face morph videos
  - Node.js only if you wire up the optional external FamilySearch scripts

## Install

### Download a release (macOS 15+, Apple silicon)

1. Download `Family-Faces-v0.1.0-macos-arm64.zip` from [GitHub Releases](https://github.com/laurentiusco/family-faces/releases/latest).
2. Unzip and move `Family Faces.app` to `~/Applications` or `/Applications`.
3. Open `Family Faces.app` and click **Choose photo folder...** to pick your family photo folder.

### Build from source

Install Clang 16+ (or Xcode Command Line Tools on macOS) and [Blood 0.0.27](https://github.com/anomalyco/blood), then build:

```bash
git clone https://github.com/laurentiusco/family-faces.git
cd family-faces
./build.sh
open "build/Family Faces.app"
```

`./build.sh` compiles with `--release --opt z --lto full`, strips symbols, packs `Support/AppIcon.icns` and binary `Info.plist`, and signs `build/Family Faces.app` with your Developer ID certificate (or ad-hoc if none is installed). Pass `--install` to copy the app into `~/Applications`, or `--notarize <PROFILE>` to notarize and staple a release zip.

For Linux or CLI-only builds:

```bash
blood build ff.app.main --release --opt z --lto full -o family-faces
./family-faces --library ~/Pictures/Family
```

On first start, if `clusters.json` does not exist yet and ONNX Runtime is available, Family Faces scans your album, groups faces, builds the 2D face map, and opens the desktop window. Your library path is saved in `~/.config/family-faces/config.json`, so subsequent runs only need `./family-faces` (or opening `Family Faces.app`).

Pass `--no-scan` to open the desktop app immediately without scanning, or `--data /path/to/data` to keep `.family-faces` outside your photo folder.

## Adding photos later

1. Drop photos (JPG, PNG, TIFF, HEIC, JPEG XL, WebP) into `<library>/Inbox`. Subfolders work too.
2. Click **Process new photos** in the app, or run `./family-faces import-inbox`.
3. Review new arrivals under **Imports**.

Each batch is filed under `Added photos/<YYYY-MM-DD>/`. Non-JPEG formats are converted to quality-95 JPEG with originals preserved alongside, exact SHA-256 duplicates are set aside, interrupted imports recover automatically from the journal, and embedded EXIF/XMP face regions from Apple Photos, Lightroom, or Picasa are imported.

You can also place a sidecar `<photo filename>.json` next to any photo in `Inbox`:

```json
{
  "caption": "Ann and Lee at the reunion",
  "date": "1988",
  "people": [
    {"name": "Ann Ward", "familysearch_id": "ABCD-123", "box": [0.12, 0.20, 0.31, 0.48]},
    {"name": "Lee Ward"}
  ]
}
```

`box` is the face rectangle as `[left, top, right, bottom]` fractions of image dimensions.

## Controls

| Action | Shortcut |
| --- | --- |
| Open Command Palette (jump to people, photos, or screens) | `⌘K` |
| Undo last edit | `⌘Z` |
| Redo | `⇧⌘Z` |
| Previous / next photo (in Photo Viewer) | `←` / `→` |
| Close overlay or clear bulk selection | `Esc` |
| Toggle shortcuts sheet | `?` |

## CLI

| Command | What it does |
| --- | --- |
| `./family-faces [--library DIR] [--data DIR] [--no-scan]` | Launch the native desktop GUI. |
| `./family-faces scan` | Detect and embed new photos, cluster faces, and build the 2D UMAP map. |
| `./family-faces embed` | Detect faces and compute 512-d ArcFace embeddings via ONNX Runtime. |
| `./family-faces cluster [threshold] [--only-unnamed]` | Regroup faces (default `0.55`; existing names stay intact). |
| `./family-faces map` | Project face embeddings to 2D with native UMAP and build `atlas.jpg`. |
| `./family-faces attrs` / `age` | Compute portrait quality metrics and estimate ages (`genderage` / `mivolo_v2`). |
| `./family-faces orient [--apply]` / `rotate [--apply]` | Detect sideways or upside-down photos and optionally rotate losslessly on disk. |
| `./family-faces reembed` | Re-embed aligned faces with AdaFace and write 1024-d 50/50 embeddings. |
| `./family-faces bakeoff` | Run 5-fold album-block cross-validation prototype evaluation. |
| `./family-faces import-inbox` | Convert, deduplicate, and import photos waiting in `<library>/Inbox`. |
| `./family-faces export` | Create `<library>/_by_person/<Name>/` hard links and `people_in_photos.csv`. |
| `./family-faces gedcom [OUT.ged]` | Export `tree.json` to GEDCOM 5.5.1 (stdout or file). |
| `./family-faces status` | Print library counts and ONNX Runtime availability. |

## Settings and FamilySearch

Configuration lives at `~/.config/family-faces/config.json` (override with `FAMILY_FACES_CONFIG`, `FAMILY_FACES_LIBRARY`, or `FAMILY_FACES_DATA`):

```json
{
  "library": "/Users/you/Pictures/Family",
  "data": "/Users/you/Pictures/Family/.family-faces",
  "album_name": "Family albums",
  "home_person": "Ann Ward"
}
```

`home_person` sets the default root for the Family Tree and relationship distance filters.

To enable optional two-way FamilySearch Memories tagging, point `"familysearch"` in `config.json` to your own `connection_script` and `upload_script` Node scripts so authentication stays outside Family Faces.

## Architecture and tests

[`workspace.blood`](workspace.blood) organizes the codebase into 6 Blood packages:

- [`pkg/ff.core`](pkg/ff.core) handles configuration, library storage, NumPy `.npy` v1/v2 I/O, EXIF/XMP parsing, people, family tree and GEDCOM 5.5.1 export, gallery queries, `_by_person/` export, structural diff/undo/redo history, and photo remove/restore.
- [`pkg/ff.fs`](pkg/ff.fs) implements FamilySearch hints, maternal and paternal branch scoping, region-to-face tag mapping, unlinked-person cleanup, and upload helpers.
- [`pkg/ff.ml`](pkg/ff.ml) implements linear algebra, Umeyama and LMedS face alignment, exact `O(N^2)` UPGMA clustering, age-window face similarity, suggestions, anomaly checks, duplicate detection, Bayesian photo dating, library search, UMAP 2D projection, Delaunay morphing, and CIELAB composites.
- [`pkg/ff.ort`](pkg/ff.ort) wraps `libonnxruntime` through [`csrc/ort_shim.c`](pkg/ff.ort/csrc/ort_shim.c) and drives SCRFD, ArcFace, AdaFace, GenderAge, 2d106det, MiVOLO v2, orientation checks, bakeoff evaluation, and Inbox import.
- [`pkg/ff.ui`](pkg/ff.ui) implements the native desktop app on `pkg/ui` and `ui.app.Runner` across all 5 sections, 19 routes, overlays, Light/Dark palettes, and GPU texture caching.
- [`app`](app) provides the unified CLI and native desktop entry point (`ff.app.main`).

Run checks, linter, tests, and release build:

```bash
blood check --all-errors
blood lint
blood test        # 36 tests across ff.core, ff.fs, ff.ml, ff.ort, ff.ui (headless + folder picker), and ff.app
blood build ff.app.main -o family-faces
```

## License

MIT (see [`LICENSE`](LICENSE)). The bundled ONNX Runtime C API header (`pkg/ff.ort/csrc/onnxruntime_c_api.h`) is MIT licensed by Microsoft Corporation. Pretrained face models are not included in this repository and follow their upstream licenses.

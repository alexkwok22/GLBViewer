# GLBViewer

A lightweight native Windows previewer for `.glb` / `.gltf` files.
Double-click a model, drag one onto the window, or open it with Ctrl+O.

![GLBViewer demo](docs/demo.gif)

*Material/Solid, wireframe, grid, bones, animation picker and in-place
root-motion lock. Full-quality video: [docs/demo.mp4](docs/demo.mp4).*

## See your models right in the folder

![GLB thumbnails in Windows Explorer](docs/explorer-thumbnails.png)

The bundled `GLBThumbnail.dll` is a Windows Explorer thumbnail provider:
`.glb` files show a rendered preview of the model in the folder instead
of a generic cube icon. Run `install_thumbnail.bat` once (per-user, no
admin), then refresh the thumbnail cache or restart Explorer for files
that already have a cached icon.

## Download

Grab `GLBViewer-windows-x64.zip` from the
[latest release](../../releases/latest) — a single ~1 MB exe plus the
optional Explorer thumbnail DLL. No installer, no runtime dependencies.
(Unsigned build: Windows SmartScreen may warn on first run; choose
"More info" → "Run anyway".)

Every push is built automatically by GitHub Actions; pushing a `v*` tag
publishes a release zip.

**Why native?** Electron/Tauri viewers carry a whole browser engine
(100 MB+ RAM before your model even loads). GLBViewer is Win32 + OpenGL 3.3
with no runtime dependencies: the exe is ~1 MB, idle RAM is a few tens of MB
(mostly GPU driver), and a static scene uses ~0% CPU because it only redraws
when something changes. The status bar shows live RAM usage so you can check.

## Use

```
GLBViewer.exe                 open empty, drop a file in
GLBViewer.exe model.glb       open a model (what double-click does)
GLBViewer.exe --info model.glb   print model info to console, no window
GLBViewer.exe --new-instance model.glb   force a separate window
```

By default a second double-click forwards the file to the already-open
window instead of spawning another process.

### File association

Menu **File → Register .glb file association…** writes per-user registry
entries (no admin needed). Windows 10/11 won't let any app force itself as
the default handler, so finish in **Settings → Apps → Default apps**, or
right-click a `.glb` → Open with → GLBViewer → Always.

### Controls

| Action | Input |
|---|---|
| Rotate | left-drag |
| Pan | right-drag |
| Zoom | mouse wheel |
| Reset view | F or double-click |
| Open file | Ctrl+O or drag & drop |
| Play/pause animation | Space |
| Switch animation | [ and ] |
| Restart animation | R |
| Grid / wireframe / background | G / W / B (dark, light, black, checker) |
| Exposure | + / − |
| Screenshot (PNG to Pictures) | S |
| Model info | I |
| Skeleton bones | K or Bones button |
| In-place animation (strip root motion) | P or In-place button |

The bottom toolbar mirrors common web viewers: play/pause, Material/Solid
clay display, wireframe overlay, floor grid, skeleton bones, in-place
toggle, animation picker, zoom out/in and reset. On open, the animation
named like "walk" is auto-selected (else idle, else run) and plays
in-place by default, so walk/run cycles stay centred. The top-right overlay shows topology,
face/vertex counts and an XYZ axis gizmo that follows the camera.

## Supported glTF features

- Binary `.glb` and text `.gltf` (external `.bin`/textures, Unicode paths)
- PBR metallic-roughness with base color, metallic-roughness, normal,
  occlusion and emissive maps; sRGB/linear handled per spec
- Procedural studio environment lighting (IBL approximation) + ACES tone
  mapping, so metals don't render black without an HDR file
- Alpha OPAQUE / MASK / BLEND, double-sided, vertex colors
- Skinning (joint matrices via buffer texture) and TRS animation
  (LINEAR / STEP / CUBICSPLINE), multiple animations
- `KHR_lights_punctual`, `KHR_texture_transform`, `KHR_materials_unlit`,
  `KHR_materials_emissive_strength`, `KHR_materials_specular`,
  `KHR_mesh_quantization` (normalized/quantized attributes), sparse accessors
- Auto-framing from the default (walk/idle/run) animation's first
  in-place pose, so animated characters are centred, not framed by
  their bind pose or by root-motion travel
- MSAA 4x, per-monitor DPI awareness, single instance, async loading

## Not yet supported

These fail with a clear message instead of showing a broken model:

- `KHR_draco_mesh_compression`, `EXT_meshopt_compression`
- `KHR_texture_basisu` (KTX2), `EXT_texture_webp`
- Morph targets (base shape is shown, with a note)
- Clearcoat / transmission / sheen and other advanced material extensions
  are ignored gracefully

## Build

Cross-compile from Linux/macOS with [zig](https://ziglang.org):

```sh
./build.sh            # uses `zig` from PATH, or set ZIG=/path/to/zig
```

On Windows with MSVC (from a Developer Command Prompt):

```bat
build.bat
```

Both produce a single self-contained `GLBViewer.exe` (static CRT, no DLLs
to ship besides Windows' own).

## Layout

- `src/model.h` / `src/model.cpp` — platform-independent glTF loading,
  animation sampling, bounds (unit-tested on Linux against Khronos samples)
- `src/main_win32.cpp` — Win32 window, OpenGL renderer, UI
- `third_party/` — tinygltf (MIT), nlohmann/json (MIT), stb_image /
  stb_image_write (public domain / MIT)
- `test/` — loader test harness + Khronos sample models

## Licenses

GLBViewer code: MIT. Third-party licenses are in `third_party/LICENSES.md`.
Sample models in `test/models` are from Khronos glTF-Sample-Assets
(CC-BY 4.0 / public domain per-model; not part of the shipped exe).

## Explorer thumbnails (GLBThumbnail.dll)

Shows a rendered preview of `.glb` files in File Explorer instead of the app icon.

- Build: `build_thumbnail.bat` (x64 Native Tools prompt) or `build_thumbnail.sh` (zig).
- Install: put `GLBThumbnail.dll` in a permanent folder, run `install_thumbnail.bat`
  (per-user, HKCU, no admin). Uninstall: `uninstall_thumbnail.bat`.
- Existing files keep the cached icon until the thumbnail cache is refreshed
  (Disk Cleanup > Thumbnails, or restart Explorer).
- Renders a still idle/walk/run pose (or bind pose) with a CPU rasterizer; no GPU.
- Runs isolated in `dllhost.exe`; files > 256 MB or > 3M triangles fall back to the icon.
- Draco / Meshopt / KTX2 / WebP-required files and `.gltf` with external files: icon only.
- Test on Linux: `g++ -std=c++17 -O2 -I third_party -I src test/thumb_test.cpp src/model.cpp src/thumb_render.cpp -o thumb_test`

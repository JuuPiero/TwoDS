# TwoDS — notes for Claude

pixi.js v8-like 2D framework for 3DS homebrew, C++17, namespace `two`, on top of Opengl3DS
(`../Opengl3DS`, C GL API on citro3d). TwoDS relates to Opengl3DS as pixi.js to WebGL. API names
mirror pixi.js v8 (reference: `F:\Workspace\ts\PiaEngine\node_modules\pixi.js\lib`, MIT,
`LICENSE-PIXI`). Will back a PiaEngine build target (`com.pia.3ds`) later.

## Working rules
- README.md is **Vietnamese** (user docs, pixi.js → TwoDS table, limits); this file, comments and
  identifiers English.
- Every "works" claim needs a Citra screenshot that was looked at or a passing host test.
- Local commits only (no push). LF endings (`.gitattributes`). Commit with `/e/App/Git/cmd/git.exe`.
- Opengl3DS may be extended when TwoDS needs it (separate commits there, example + docs updated):
  `GL_EXT_map_buffer_range` and `gl3dsStats.waitMs` were added for TwoDS.

## Layout
```
include/two.h                  umbrella header
include/two/*.h                math, events, device (Vertex, DrawState, CombinerProgram, Device), texture,
                               batcher, container, renderer (+ Filter base), sprite, graphics, mesh, text,
                               particles (+ Culler), filters, ticker, event_system, input, assets, application,
                               perf, platform
src/core/                      math, events (EventEmitter), container, texture, programs (built-in combiner
                               programs), renderer (traversal, masks, filters, render targets), ticker
src/scene/                     sprite (Sprite, AnimatedSprite, TilingSprite, NineSliceSprite), graphics + geom
                               (ear clipping, line building), mesh, particles (+ Culler)
src/text/                      layout (UTF-8, wrap, align), text (FontFace / stb_truetype, Text raster),
                               bitmap_font (BMFont, install, built-in 8x8, BitmapText)
src/filters/filters.cpp        AlphaFilter, ColorMatrixFilter (combiner programs), BlurFilter
src/events/event_system.cpp    hit testing + federated dispatch
src/assets/                    Assets registry, stb_image decoding, t3x (3DS only), Spritesheet, json
src/platform/platform.cpp      log, files, time, Input (libctru on the 3DS, stubs on the host)
src/gl/gl_device.cpp           the ONLY GL code: GLDevice (Device on Opengl3DS)
src/app/                       Application (3DS only), PerfHud
tests/                         host unit tests (recording_device.h = Device that records draws)
examples/<name>/               one .3dsx each (common.mk; romfs generated from assets/)
tools/                         shot.sh / citra-shot.ps1 / crop.ps1 (Citra screenshots), mkassets.cpp (assets)
assets/                        fonts/DejaVuSans.ttf (+ license), generated/ (made by tools/mkassets)
third_party/                   stb_image.h, stb_truetype.h, font8x8_basic.h
```
Everything except `src/gl`, `src/app` and the `__3DS__` parts of assets / platform is pure and
host-tested (`tests/Makefile` compiles `src/{core,scene,text,filters,events,assets,platform}`).

## Build / verify
- `make` (lib/libtwods.a), `make examples` (needs `make -C ../Opengl3DS && make -C ../Opengl3DS noglsl`:
  examples link `libopengl3ds_noglsl.a`), `make tests` (g++ from `E:\App\msys64\ucrt64`, `-static`).
- Assets: `g++ -O2 -static -o tools/bin/mkassets.exe tools/mkassets.cpp` (with ucrt64's bin on PATH)
  then `tools/bin/mkassets.exe assets/generated assets/fonts/DejaVuSans.ttf`. Example Makefiles list
  `ASSETS` (copied into romfs/) and `T3X` (converted with tex3ds); romfs/ is generated and ignored.
- Citra: portable copy from `tools/local.env` (`CITRA=...`, gitignored; the same copy the sibling
  repos use). `sh tools/shot.sh <example> [seconds]` → `screenshots/<example>.png` + `.png.err`
  (grep `OutputDebugString` for the example's log line). Window 520x649: top screen at (8,31)
  400x240, bottom at (48,271) 320x240.
- The NVIDIA Vulkan device of this PC throws `vk::OutOfDeviceMemoryError` at start: add
  `physical_device = 1` under `[Renderer]` of the portable `user/config/sdl2-config.ini` (CRLF file:
  edit with `\r?\n`), back it up first and restore it afterwards. Stereo check: `render_3d = 1`,
  `factor_3d = 100` (side-by-side capture, slider reads 1.0), restore afterwards.

## Design decisions (and why)
- **Ownership**: a parent owns its children (`~Container` deletes them, a deleted child detaches
  itself). Textures / filters / masks are not owned. `removeChild` returns ownership. Hit areas are
  owned (`setHitArea`). No shared_ptr, no RTTI / exceptions (`_asContainer`, `_asGraphics` virtuals
  instead of dynamic_cast).
- **Transforms are plain fields** compared each frame against `tcache_` (9 floats: position, scale,
  pivot, skew, rotation — they MUST stay contiguous in Container). sin/cos cached by rotation / skew.
  World matrices carry a globally unique id (`Container::nextWorldId()`); a child recomputes when
  its local changed or the parent's id differs from the one it saw. Id 1 = identity root (both
  `updateTransform()` of a root and `Renderer::render` without a transform use it, so calling
  updateTransform on a stage does not force a full recompute next frame).
- **Renderer is pure** (Device interface). `RenderContext::state()` builds the batch key; while
  writing masks it forces colorMask 0, blend None and the alpha-test program.
- **Batcher** (header-only): writes into the stream memory the device hands out; batch key =
  `DrawState` (texture source, program, blend, color mask). Indices are relative to the batch's first
  vertex (u16, batches ≤ 65536 vertices). `makeRoom` asks the device for a new stream when full.
- **GLDevice streaming**: 2 VBO/IBO pairs, alternating per frame, mapped WRITE | UNSYNCHRONIZED |
  PERSISTENT at the frame's first acquire; a second acquire in the same frame orphans
  (INVALIDATE_BUFFER). Safe because Opengl3DS frames are synchronized (SYNCDRAW at the lazy frame
  start) — this is why `ApplicationOptions` has no vsync switch. Data cache: citro3d flushes the
  whole linear heap at `C3D_FrameEnd(0)`.
- **Premultiplied output everywhere**: combiner programs output rgb x alpha for both premultiplied
  sources (PNG uploads, render targets, Text) and straight ones (t3x): `programTintPremultiplied` vs
  `programTintStraight` (stage 1 multiplies by vertex alpha or texture x vertex alpha). Vertex colors
  are always straight (tint, alpha). Blend funcs are the premultiplied pixi.js ones.
- **Texture orientation**: GL `t = 0` is the first uploaded row, so PNG uvs are pixi.js uvs. t3x data
  is in PICA order (v = 0 bottom row): `TextureSource::flipV` → `v = 1 - v` in `updateUvs`. Render
  textures: projection maps the view's top to window y = 0 (`glOrthof(l, r, top, bottom)` inverted
  vs. screens) so texture row 0 = top and uvs need no flip; scissor y is not flipped for RTs.
- **NPOT**: content placed top-left in POT storage (no resampling); `repeatable()` only for exact POT
  sources (TilingSprite / texture fills / MeshRope repeat only then).
- **Masks**: Graphics with exactly one axis-aligned rect fill (`GraphicsContext::isSingleRect`, set
  by the first fill only) + axis-aligned world matrix → scissor; otherwise stencil INCR / test EQUAL /
  DECR. Mask objects (`maskUsers_ > 0`) are skipped by normal traversal and hit testing, drawn by
  `drawMaskGeometry` through their real parent chain.
- **Filters**: content rendered at its world coordinates into a pooled RT whose view is the padded
  bounds; filters ping-pong; the last one draws into the parent target after `leave()` restored
  target / scissor / stencil / view offset. `Renderer::rebindTarget` re-applies that state after side
  passes (Blur). Filter RTs are pooled by POT size.
- **ColorMatrixFilter on combiners** (6 stages, see `channelProgram`): h = tex/2 + 1/2 (buffer),
  N = DOT3(h, 0.5 + neg/2s) (buffer), P = DOT3(buffer h, 0.5 + pos/2s), P += tex.a x posOffset/s,
  P -= N, (P - negOffset/s) x s. DOT3 computes before clamping, so negative terms never clamp early.
  Buffer timing follows Citra (stage n's write visible from n+2); the host test simulates it.
- **Stereo**: per-eye render of the top stage; `depth3D` layers flush the batch and change the
  device view offset (projection shift), no transform recomputation.
- **Text**: `Text` rasterizes coverage per glyph (stb_truetype subpixel x), stroke = disc dilation,
  shadow = shifted + box-blurred coverage, composited premultiplied on the CPU. Layout shared with
  BitmapText through `GlyphMetrics`. `FontFace::get("")`/unknown → first loaded face.
- **Events**: pixi.js EventBoundary rules (see `hitTestRecursive`); one pointer; path copied per
  dispatch (listeners may delete containers); `g_onContainerDestroyed` hook lets the EventSystem
  drop dangling over / down targets.
- **Timing**: `Application::frameCpuMs = (update + render) - gl3dsStats.waitMs`: Opengl3DS starts
  frames lazily at the first draw and waits there (previous frame + vblank).

## Gotchas
- `uint32_t` is `unsigned long` on devkitARM: `%u` with uint32_t warns; stats use `unsigned`.
- `font8x8_basic.h` uses `char` initializers > 127: x86 g++ errors on narrowing (pragma around it).
- Bash heredocs with long bodies fail in this tool: write files with Write; perl `-0pi` for small
  multi-line edits (escape `@`, `$`), check with grep afterwards.
- GL client arrays vs VBOs: `glColorPointer` captures the buffer bound at call time — binding a VBO
  before setting a client pointer made the Opengl3DS vbo example's cubes black.
- Blend `Min` with premultiplied textures shows a black box around sprites (transparent texels are
  rgb 0): same as pixi.js WebGL; documented.
- Citra timings are estimates (ticks ~ instruction counts); GPU cost is not modelled. Bunnymark
  numbers are relative; verify on hardware before quoting absolute performance.
- `Container::addBoundsRecursive` computes child matrices on the fly (no cache writes): bounds can be
  asked mid-traversal (culling) without disturbing world ids.
- Removing many children: `removeChild` / `~Container` search from the end (bunnymark removes 7000
  sprites at once).
- **Leaf-sprite fast path** (`Renderer::renderSpriteFast`, chosen in `renderContent`): a Sprite with
  `fastSprite_` (set by the Sprite constructor) and no children / filters / mask / maskUsers /
  cullable / depth3D / onRender is drawn inline: no virtual calls, no vertex cache (4 corners are
  recomputed: cheaper than validating + copying the cache), axis-aligned corner shortcut.
  `_updateWorld` compares the transform words branch-free; position-only changes update
  `localTransform.tx/ty` without `composeLocal`; children of an identity parent copy the local
  matrix. `_updateWorld`, `renderSpriteFast`, `Batcher::reserve/quad` are `TWO_ALWAYS_INLINE`
  (math.h): GCC -O2 kept them out of line and calls were a large part of the per-sprite cost
  (25.9 → 15.3 ms for 8000 bunnies in Citra). A Sprite subclass overriding `_render()` must clear
  `fastSprite_`. Test: `fast_sprite_path_matches_generic_path` (vertices vs `_worldVertices()`).
- citro2d comparison: `bench/citro2d_bunnymark` (same simulation / tint / CPU-time definition, its
  own devkitPro Makefile). Citra slope per object: citro2d 1.56 µs, Sprite 1.86 µs, particles
  0.8 µs. Run it and the TwoDS bunnymark on the same Citra copy when comparing.
- Performance experiments: `make -C tests bench` (host, ns per object; noisy when the machine is
  busy — Citra ticks are deterministic, prefer them for A/B of instruction counts). Reordering Container's
  members (hot first) gave ~12% on x86, nothing in Citra (no cache model). Building the library with
  -O3 gave ~9% fewer Citra ticks on the sprite path but bigger code (16 KB I-cache on the ARM11):
  kept -O2 until it can be measured on hardware. Citra's tick cost is ~2.5 ticks per ARM
  instruction (particle path estimate).
- Citra takes mouse clicks on its window as touches: a stray click during `shot.sh events` stops the
  scripted touch sequence (the example then logs other counters). Re-run before suspecting the code.

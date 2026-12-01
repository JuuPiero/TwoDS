# TwoDS — framework 2D kiểu PixiJS cho Nintendo 3DS

TwoDS là một framework 2D cho homebrew Nintendo 3DS, viết bằng **C++17**, có API mô phỏng
**PixiJS v8** (`Application`, `Container`, `Sprite`, `Graphics`, `Text`, `BitmapText`, `Mesh`,
`TilingSprite`, `NineSliceSprite`, `AnimatedSprite`, `Texture`, `RenderTexture`, `Assets`,
`Spritesheet`, `Ticker`, filter, sự kiện con trỏ federated...). TwoDS nằm trên
[Opengl3DS](../Opengl3DS) (OpenGL trên citro3d) giống như PixiJS nằm trên WebGL: mọi truy cập GPU
đều là lệnh GL.

Mục tiêu chính là **hiệu năng trên Old 3DS** (ARM11 268 MHz): scene graph giữ lại (retained), không
cấp phát bộ nhớ mỗi frame, gộp sprite thành ít lệnh vẽ (batching), ghi đỉnh thẳng vào VBO.

![sprites](screenshots/sprites.png) ![bunnymark](screenshots/bunnymark.png)
![graphics](screenshots/graphics.png) ![masks_filters](screenshots/masks_filters.png)

## Mục lục
1. [Cài đặt và build](#cài-đặt-và-build)
2. [Bắt đầu nhanh](#bắt-đầu-nhanh)
3. [Bảng tương ứng PixiJS → TwoDS](#bảng-tương-ứng-pixijs--twods)
4. [Các tính năng](#các-tính-năng)
5. [Batching và hiệu năng](#batching-và-hiệu-năng)
6. [Giới hạn (những gì PICA200 không làm được)](#giới-hạn)
7. [Ví dụ](#ví-dụ)
8. [Kiểm thử](#kiểm-thử)
9. [Dùng làm backend cho PiaEngine](#dùng-làm-backend-cho-piaengine)
10. [Giấy phép](#giấy-phép)

## Cài đặt và build

Yêu cầu: devkitPro (devkitARM, libctru, citro3d, `tex3ds`), Opengl3DS đã build ở thư mục bên cạnh
(`../Opengl3DS`, `make && make noglsl`), một trình biên dịch C++17 cho máy host (unit test).

```sh
make              # lib/libtwods.a
make examples     # mọi examples/*/ thành .3dsx (romfs được sinh từ assets/)
make tests        # unit test trên máy tính (g++ host)
make clean
```

`OPENGL3DS=/đường/dẫn` nếu Opengl3DS nằm chỗ khác. Ví dụ link với `libopengl3ds_noglsl.a`
(TwoDS không cần trình biên dịch GLSL lúc chạy).

Dùng trong dự án của bạn: thêm `-I<TwoDS>/include -I<Opengl3DS>/include`, link
`-ltwods -lopengl3ds_noglsl -lcitro3d -lctru -lm`, hoặc dùng `examples/common.mk` (một dòng
`include .../examples/common.mk`, thư mục `source/`, biến `ASSETS` / `T3X` cho romfs).

## Bắt đầu nhanh

```cpp
#include <3ds.h>
#include <two.h>
using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x1099bb;
    app.init(opt);                                    // màn trên app.stage, màn dưới app.bottom

    Sprite* bunny = app.stage.addChild(Sprite::from("bunny.png"));   // romfs:/bunny.png
    bunny->anchor.set(0.5f);
    bunny->position.set(200, 120);

    app.ticker.add([&](Ticker& t) { bunny->rotation += 0.1f * t.deltaTime; });
    app.run();                                        // START để thoát
}
```

Khác biệt chính với PixiJS:
- **Hai màn hình**: `app.stage` (trên, 400×240) và `app.bottom` (dưới, 320×240, nhận cảm ứng).
- **Sở hữu**: container cha sở hữu con (xoá cha là xoá cả cây); `removeChild` trả quyền sở hữu
  cho bạn. Texture, filter, mask **không** thuộc sở hữu của display object.
- **Thuộc tính là field thường**: `sprite->x = 10; sprite->scale.set(2); sprite->rotation += 0.1f;`
  — mỗi frame renderer so sánh với giá trị cũ, chỉ tính lại ma trận khi có thay đổi.
- Getter/setter có tính toán là hàm: `width()` / `setWidth()`, `angle()` / `setAngle()`,
  `texture()` / `setTexture()`, `setMask()`, `setHitArea()`, `text()` / `setText()`.
- `Assets::load<T>()` **đồng bộ** (đọc từ romfs rất nhanh), không có Promise.
- Màu là số `0xRRGGBB` + alpha riêng; `zIndex` là số nguyên.

## Bảng tương ứng PixiJS → TwoDS

| PixiJS v8 | TwoDS | Ghi chú |
|---|---|---|
| `new Application()` + `await app.init({...})` | `Application app; app.init(ApplicationOptions)` | `background`, `bottomBackground`, `stereo`, `antialias`, `bottomScreen`, `renderer.maxVertices` |
| `app.stage` | `app.stage` (trên), `app.bottom` (dưới) | |
| `app.ticker`, `Ticker.shared` | `app.ticker`, `Ticker::shared()` | `add(fn, priority)`, `addOnce`, `remove(id)`, `deltaTime`, `deltaMS`, `elapsedMS`, `speed`, `FPS()`, `setMinFPS/setMaxFPS`, `UPDATE_PRIORITY` |
| `app.renderer.render(c, {target})` | `app.renderer.render(c, RenderOptions{target, clear, clearColor, clearAlpha, transform})` | |
| `renderer.generateTexture(c)` | `renderer.generateTexture(c, {region})` | trả `RenderTexture*` (bạn sở hữu) |
| `Container` | `Container` | `addChild` / `addChildAt` / `removeChild(At)` / `removeChildren` / `getChildAt` / `getChildIndex` / `setChildIndex` / `swapChildren` / `getChildByLabel` / `sortChildren` / `destroy` |
| `position`, `x`, `y`, `scale`, `pivot`, `skew`, `rotation`, `angle` | cùng tên (`angle()` / `setAngle()`) | |
| `alpha`, `visible`, `renderable`, `tint` (kế thừa cho con), `blendMode` (mặc định `inherit`) | cùng tên | `BlendMode::Inherit/Normal/Add/Multiply/Screen/Erase/None/Min/Max/Subtract` |
| `zIndex`, `sortableChildren` | cùng tên | sắp xếp ổn định, không cấp phát; `zIndex` là `int32` (khoá sắp xếp kiểu Pia: layer × 65536 + order) |
| `getBounds()`, `getLocalBounds()`, `width/height` | `getBounds()`, `getLocalBounds()`, `width()` / `setWidth()` | |
| `toGlobal`, `toLocal`, `getGlobalPosition` | cùng tên | |
| `cullable`, `cullArea`, `culled`, `Culler.shared.cull` | `cullable`, `cullArea` + `hasCullArea`, `culled`, `Culler::shared().cull` | renderer tự cull các container `cullable` |
| `mask` | `setMask(g)` | Graphics 1 hình chữ nhật thẳng → scissor; hình khác → stencil; Sprite → cắt theo alpha ≥ 0.5 |
| `filters` | `filters` (vector `Filter*`) | xem [Filter](#filter) |
| `onRender` | `onRender` (std::function) | |
| `label` | `label` | |
| `Sprite`, `Sprite.from` | `Sprite`, `Sprite::from(path/texture)` | `anchor`, `roundPixels`, `texture()` |
| `AnimatedSprite` | `AnimatedSprite` | `animationSpeed`, `loop`, `play/stop/gotoAndPlay/gotoAndStop`, `onComplete/onLoop/onFrameChange`, `updateAnchor`, `autoUpdate`, frame có thời lượng riêng (`AnimatedFrame`) |
| `TilingSprite` | `TilingSprite` | `tilePosition`, `tileScale`, `tileRotation` |
| `NineSliceSprite` | `NineSliceSprite` | `leftWidth/topHeight/rightWidth/bottomHeight`, viền lấy từ `borders` của spritesheet |
| `Graphics` / `GraphicsContext` | `Graphics` / `GraphicsContext` | `rect, roundRect, circle, ellipse, poly, regularPoly, star, moveTo, lineTo, bezierCurveTo, quadraticCurveTo, arc, arcTo, closePath, fill, stroke, cut, texture, clear`, biến đổi `translateTransform/rotateTransform/scaleTransform/save/restore`; `new Graphics(context)` dùng chung hình |
| `FillStyle`, `StrokeStyle` | `FillStyle{color, alpha, texture, matrix}`, `StrokeStyle{width, color, alpha, alignment, cap, join, miterLimit}` | |
| `Mesh`, `MeshSimple`, `MeshPlane`, `MeshRope`, `MeshGeometry` | cùng tên | |
| `ParticleContainer`, `Particle` | cùng tên | particle là struct nằm liền nhau trong `particles` |
| `Text`, `TextStyle` | `Text`, `TextStyle` | font TrueType (`FontFace`), `fill`, `stroke{color,width}`, `dropShadow`, `wordWrap`, `wordWrapWidth`, `breakWords`, `align` (left/center/right/justify), `whiteSpace`, `lineHeight`, `letterSpacing`, `leading`, `padding`, `resolution` |
| `BitmapText`, `BitmapFont.install` | `BitmapText`, `BitmapFont::install(name, face, options)` | BMFont `.fnt` (text), font 8×8 dựng sẵn (`"font8x8"`) |
| `Texture`, `TextureSource`, `Texture.from`, `Texture.WHITE/EMPTY` | cùng tên (`Texture::WHITE()`) | `frame`, `orig`, `trim`, `rotate` (groupD8), `defaultAnchor`, `uvs` |
| `RenderTexture.create({width,height})` | `RenderTexture::create(w, h)` / `(RenderTextureOptions)` | có depth-stencil (mask trong render texture) |
| `Assets.load`, `Assets.get`, `Assets.add`, `Assets.unload` | `Assets::load<T>`, `Assets::get<T>`, `Assets::add`, `Assets::unload(All)` | `Texture` (PNG/JPEG/BMP/TGA/t3x), `Spritesheet` (JSON), `BitmapFont` (.fnt), `FontFace` (.ttf) |
| `Spritesheet` | `Spritesheet` | định dạng TexturePacker / PixiJS (hash hoặc array), `animations`, frame xoay, trim, anchor, borders |
| `AlphaFilter`, `ColorMatrixFilter`, `BlurFilter` | cùng tên | xem giới hạn |
| `eventMode`, `hitArea`, `interactiveChildren`, `on/once/off/emit` | cùng tên (`setHitArea`) | `EventMode::None/Passive/Auto/Static/Dynamic` |
| `FederatedPointerEvent` | cùng tên | `global`, `getLocalPosition`, `target`, `currentTarget`, `stopPropagation`, `detail` |
| sự kiện `pointerdown/up/upoutside/move/over/out/enter/leave/tap`, `globalpointermove`, `click`, `tap` | cùng tên | từ màn hình cảm ứng (một con trỏ) |
| `Rectangle`, `Circle`, `Ellipse`, `Polygon`, `RoundedRectangle`, `Triangle`, `Point`, `Matrix`, `Bounds` | cùng tên (`RectangleShape` làm hitArea) | |
| — | `Input` (`app.input`) | nút bấm, circle pad, cảm ứng: `isDown/justPressed/justReleased/axis` |
| — | `Container::depth3D` | độ sâu 3D lập thể theo lớp |
| — | `PerfHud` | bảng FPS / CPU / draw call |

## Các tính năng

### Scene graph và biến đổi
- Ma trận địa phương chỉ được dựng lại khi `position/scale/pivot/skew/rotation` đổi (so sánh với
  giá trị frame trước), sin/cos chỉ tính lại khi góc / skew đổi. Ma trận thế giới mang một id duy
  nhất; con chỉ tính lại khi id của cha hoặc ma trận của chính nó đổi.
- `worldAlpha`, `worldTint`, `worldBlend` lan truyền xuống con (tint nhân dồn như PixiJS v8).
- `sortableChildren` sắp xếp ổn định theo `zIndex` (insertion sort tại chỗ, chỉ chạy khi thứ tự sai).
- `cullable`: renderer bỏ qua đối tượng ngoài vùng nhìn (`cullArea` để khỏi tính bounds cả cây).

### Texture
- Ảnh không phải luỹ thừa 2 được **đặt vào góc trên-trái** một texture luỹ thừa 2 (không resample:
  frame trong atlas giữ đúng từng pixel); uv tự tính theo kích thước lưu trữ.
- PNG được nhân alpha trước khi tải lên (premultiplied, như PixiJS); t3x (tex3ds) giữ alpha thẳng và
  dữ liệu PICA nguyên trạng (`glCompressedTexImage2D` native, có mipmap); combiner xử lý cả hai.
- Định dạng tải lên: RGBA8, RGBA4, RGB565, RGBA5551, LA8, A8 (`TextureSourceOptions.format`).
- Bộ nhớ texture (linear heap): `Assets::load` một file t3x chỉ đọc phần đầu, dữ liệu được đọc khi texture được vẽ lần
  đầu. Khi hết chỗ, texture t3x không được vẽ ở frame này bị bỏ bản GPU (cũ nhất trước) rồi tải lại; chúng tự đọc lại
  từ file khi được vẽ. `device->evictTextures(frame)` bỏ mọi texture t3x không vẽ từ frame đó (`frameIndex()`,
  `textureBytes()`); ảnh vẫn không vừa được báo `TwoDS: out of texture memory: <file> needs N KB ...`.
- `scaleMode` (Linear/Nearest), `addressMode` (Clamp/Repeat/MirrorRepeat).

### Graphics
- Tam giác hoá trên CPU một lần khi gọi `fill()` / `stroke()`; lưu dưới dạng tam giác cục bộ, mỗi
  frame chỉ biến đổi đỉnh vào batch. Hình lồi → quạt; đa giác lõm → ear clipping có lỗ (`cut()`).
- Nét vẽ: join miter (có `miterLimit`) / bevel / round, cap butt / square / round, `alignment`
  0..1; dải không chồng lấn (nét trong suốt không bị đậm ở khớp).
- `fill().stroke()` dùng chung đường như PixiJS v8; texture fill (lặp lại nếu texture luỹ thừa 2).

### Text
- `Text`: raster bằng stb_truetype vào một texture (fill, viền bằng giãn nở, bóng đổ có blur), chỉ
  raster lại khi chữ / style đổi. Hỗ trợ UTF-8 (tiếng Việt với font DejaVu Sans đi kèm).
- `BitmapText`: mỗi ký tự là một quad trong batch (rẻ khi đổi chữ mỗi frame). Font: BMFont `.fnt`,
  `BitmapFont::install` từ TTF lúc chạy (đóng gói nhiều trang, viền nướng sẵn), font 8×8 dựng sẵn.
- Bố cục chung: `whiteSpace` (normal / pre / pre-line), word wrap, `breakWords`, 4 kiểu căn lề,
  kerning, `letterSpacing`, `lineHeight`, `leading`.

### Mask
- Graphics chỉ gồm một hình chữ nhật không xoay → **scissor** (rẻ nhất, giao nhau khi lồng).
- Hình bất kỳ (Graphics, Sprite, container có con) → **stencil** 8 bit (lồng nhau tới 255 mức):
  vẽ hình mask với tăng stencil, vẽ nội dung với `stencil == mức`, rồi giảm lại. Sprite làm mask
  được cắt theo alpha ≥ 0.5 (alpha test), không có mask mờ dần.
- Render texture tạo với `stencil = false` dùng hình bao của mask làm scissor.

### Filter
Container có `filters` được vẽ vào một render texture phủ vùng bao (+ `padding`), rồi từng filter
vẽ sang texture kế tiếp, filter cuối vẽ vào đích với `blendMode` của nó. PICA không có fragment
shader, nên filter là chương trình combiner, blending và lấy mẫu lại:
- `AlphaFilter(alpha)`: alpha chung cho cả nhóm.
- `ColorMatrixFilter`: ma trận 5×4 + mọi preset của PixiJS (`brightness, tint, greyscale,
  blackAndWhite, hue, contrast, saturate, desaturate, negative, sepia, technicolor, polaroid, toBGR,
  kodachrome, browni, vintage, night, predator, lsd`), `alpha` trộn với ảnh gốc. Cài đặt: DOT3 của
  combiner với các hàng được mã hoá 8 bit; hàng giống nhau (xám) hoặc ma trận chéo → 1 lượt, ma trận
  tổng quát → 1 lượt mỗi kênh màu (mask ghi màu). Kiểm tra bằng bộ mô phỏng TEV trong unit test
  (sai số ≤ 0,035).
- `BlurFilter(strength)`: giảm kích thước một nửa nhiều lần với lọc tuyến tính rồi phóng lại (kim tự
  tháp box/tent), `2^levels` ≈ `strength`.

### Sự kiện
- Hit test giống PixiJS: `eventMode`, `interactiveChildren`, `hitArea`, mask, con trên cùng trước,
  con passive của cha tương tác thì cha là target. Nổi bọt (bubbling), `stopPropagation`.
- Một con trỏ (cảm ứng): `pointerdown → pointermove → pointerup → pointertap/tap/click`, nhả ngoài
  → `pointerupoutside`; `pointerover/out/enter/leave`; `globalpointermove`. Ngón tay rời màn hình =
  con trỏ rời mọi đối tượng.
- `app.inputHook` để phát lại / giả lập cảm ứng (dùng trong ví dụ `events` khi chụp màn hình).

### 3D lập thể
`ApplicationOptions::stereo = true`: màn trên được vẽ hai lần (mỗi mắt). `Container::depth3D`
dịch cả lớp sang ngang ± `depth3D × thanh trượt 3D` pixel (dương = nổi ra trước màn hình, âm =
lùi sau). Mỗi lớp có độ sâu riêng làm ngắt batch hai lần (đầu và cuối lớp).

### Hai màn hình, Ticker, Assets
- `Application` mở Opengl3DS, romfs, chạy vòng lặp: input → sự kiện → `Ticker::shared()` →
  `app.ticker` (các callback, rồi render ở `UPDATE_PRIORITY::LOW`) → present.
- `app.frameCpuMs`: thời gian CPU của frame (cập nhật + gửi lệnh vẽ) **không tính** thời gian chờ
  frame trước / VBlank (Opengl3DS `gl3dsStats.waitMs`).
- `Assets::basePath = "romfs:/"`; đường dẫn có `:` hoặc bắt đầu bằng `/` là tuyệt đối. Frame của
  spritesheet đã nạp dùng được bằng tên: `Texture::from("bunny.png")`.

## Batching và hiệu năng

- **Một batch = một lệnh vẽ** cho mọi hình học liên tiếp có cùng texture source, blend mode, chương
  trình combiner và mask ghi màu. Các frame cùng một atlas (spritesheet, trang BitmapFont) gộp được;
  đổi texture source là ngắt batch (PICA chỉ có 3 unit texture và combiner không chọn texture theo
  đỉnh được, nên không có "multi-texture batching" như PixiJS) → **dùng atlas**.
- Đỉnh 20 byte (x, y, u, v float + màu RGBA8), ghi **thẳng vào VBO** trong linear memory: hai cặp
  VBO/IBO luân phiên theo frame, map một lần mỗi frame bằng `glMapBufferRange`
  (persistent + unsynchronized, extension mới của Opengl3DS). Đầy giữa frame → orphan buffer.
- Trạng thái GL được cache (texture, blend, combiner, mask màu, stencil, scissor, con trỏ đỉnh).
- **Đường nhanh cho sprite lá**: một `Sprite` không có con, filter, mask, culling, `onRender` hay
  `depth3D` được renderer vẽ inline (không gọi hàm ảo, không qua các nhánh mask / filter / stereo).
  Object chỉ di chuyển (không đổi xoay / scale / pivot / skew) chỉ tính lại phần dịch chuyển của ma
  trận; con của container có ma trận đơn vị không cần nhân ma trận; sprite không xoay tính 4 góc với
  nửa số phép nhân. Lớp con của `Sprite` tự override `_render()` phải đặt `fastSprite_ = false`.
- **Không cấp phát bộ nhớ mỗi frame** trên đường giữ lại (unit test `no_allocations_per_frame`
  đếm `operator new`): sprite di chuyển, sắp xếp lại, culling, Graphics, particle, mask, filter.
- `renderer.lastFrame`: `drawCalls`, `vertices`, `quads`, `objects`, `culled`, `breaksTexture/
  Blend/Full/Other`, `passes`, `streamRestarts`.

### Bunnymark (ví dụ `bunnymark`)

Đo trong **Citra** (không phải máy thật): thời gian CPU lấy từ tick hệ thống giả lập — chỉ là ước
lượng theo số lệnh, không tính cache / bộ nhớ của ARM11 thật, GPU giả lập không giới hạn tốc độ.
Coi các con số là **so sánh tương đối**; cần đo lại trên Old 3DS thật.

| Chế độ | Số thỏ | FPS (Citra) | CPU / frame | Lệnh vẽ (cả 2 màn) |
|---|---|---|---|---|
| Sprite (scene graph) | 1000 | 59.8 | 2.3 ms | 3 |
| Sprite | 2000 | 59.8 | 4.2 ms | 3 |
| Sprite | 4000 | 59.8 | 7.9 ms | 3 |
| Sprite | 8000 | 59.8 | 15.3 ms | 3 |
| ParticleContainer | 1000 | 59.8 | 1.3 ms | 3 |
| ParticleContainer | 4000 | 59.8 | 3.7 ms | 3 |
| ParticleContainer | 8000 | 59.8 | 6.9 ms | 3 |
| ParticleContainer | 16000 | 59.8 | 13.2 ms | 3 |

Nghĩa là ~1,9 µs/sprite có scene graph đầy đủ (trước khi có đường nhanh cho sprite lá: ~3,2 µs,
8000 sprite chỉ 30 FPS) và ~0,8 µs/particle (theo tick của Citra). Với nhiều đối tượng giống nhau
không cần sự kiện / con, dùng `ParticleContainer`.

**So với citro2d** (`bench/citro2d_bunnymark`: cùng mô phỏng, cùng tint, `C2D_DrawImageAt`, cùng
cách đo CPU trừ thời gian chờ; chạy trên cùng bản Citra):

| Số thỏ | citro2d | TwoDS Sprite | TwoDS ParticleContainer |
|---|---|---|---|
| 1000 | 1.60 ms | 2.31 ms | 1.30 ms |
| 4000 | 6.27 ms | 7.89 ms | 3.69 ms |
| 8000 | 12.49 ms | 15.30 ms | 6.85 ms |
| 16000 | 24.95 ms (30 FPS) | — | 13.14 ms (60 FPS) |

Phần tăng theo số đối tượng: citro2d ~1,56 µs, TwoDS Sprite ~1,86 µs (scene graph, tint / alpha /
blend kế thừa, sự kiện), ParticleContainer ~0,8 µs (nhanh gấp đôi citro2d). Mỗi quad của TwoDS là
4 đỉnh 20 byte + 6 index (92 byte), citro2d ghi 6 đỉnh 32 byte (192 byte) — trên máy thật, nơi băng
thông bộ nhớ có giá, phần này có lợi cho TwoDS hơn những gì Citra cho thấy (Citra không mô phỏng
cache / bộ nhớ). Build bench: `make -C bench/citro2d_bunnymark`.

Benchmark trên máy tính (`make -C tests bench`, x86, -O2, 10000 đối tượng, chỉ đường CPU): sprite di
chuyển 42 ns, sprite đứng yên 30 ns, particle 8 ns mỗi đối tượng. Các field của `Container` được
xếp theo mức dùng (field mà vòng duyệt đọc cho mọi đối tượng nằm đầu, field hiếm dùng nằm cuối) để
giảm số dòng cache 32 byte mà ARM11 phải nạp; việc sắp xếp lại này nhanh hơn ~12% trên x86, Citra
không mô phỏng cache nên không thấy khác biệt.

## Giới hạn

Phần cứng PICA200 không có fragment shader và chỉ có 3 unit texture, nên:
- **Không có filter tuỳ ý / shader tuỳ ý** kiểu PixiJS (`Filter` với GLSL fragment): không có
  `DisplacementFilter`, `NoiseFilter`, blend mode nâng cao (`overlay`, `color-dodge`...). Filter có
  sẵn: Alpha, ColorMatrix, Blur.
- `ColorMatrixFilter`: hệ số trong khoảng [-4, 4] (mã hoá 8 bit, bước ~0,03 khi |m| > 2); offset âm
  giả định điểm ảnh đục; hàng alpha chỉ được là `(0,0,0,1,0)` (các hệ số khác của hàng alpha bị bỏ
  qua); màu tính trên giá trị đã nhân alpha (không chia alpha như PixiJS).
- `BlurFilter` là kim tự tháp giảm/phóng kích thước, không phải Gaussian hai lượt; không có `quality`.
- **Không batch nhiều texture** trong một lệnh vẽ (xem trên). Graphics thường dùng `Texture::WHITE`
  nên một Graphics nằm giữa hai sprite cùng atlas sẽ ngắt batch.
- Mask bằng sprite là cắt theo ngưỡng alpha 0.5 (không mềm). `getBounds()` không cắt theo mask.
- Kích thước texture tối đa 1024×1024 (giới hạn PICA); render texture / filter bị kẹp ở 1024.
- Blend `Min` / `Max` dùng phương trình MIN/MAX: điểm ảnh trong suốt của texture (màu 0 sau khi
  nhân alpha) cũng tham gia — `Min` tạo khung đen quanh sprite (giống PixiJS WebGL).
- `TilingSprite` dùng lặp phần cứng khi texture là cả một source luỹ thừa 2; với frame trong atlas
  hoặc ảnh NPOT, ô được cắt trên CPU (một quad mỗi ô, tối đa 4096) và **không hỗ trợ `tileRotation`**.
- `Text` raster trên CPU (vài ms mỗi lần đổi chữ trên Citra); chữ đổi mỗi frame nên dùng `BitmapText`.
- Một con trỏ (màn cảm ứng điện trở); không có chuột / bàn phím; `cursor` không có ý nghĩa.
  `EventMode::Dynamic` hoạt động như `Static` (không có sự kiện move giả lập theo ticker).
- `Assets` đồng bộ; không có video, GIF, SVG, HTMLText, compressed texture ngoài ETC1/t3x.
- Chưa kiểm tra trên máy 3DS thật: mọi ảnh / số đo là từ Citra (xem [Kiểm thử](#kiểm-thử)).

## Ví dụ

| Ví dụ | Nội dung | Ảnh |
|---|---|---|
| `sprites` | Sprite (anchor, tint, alpha, xoay), 7 blend mode trên nền sọc, spritesheet: AnimatedSprite, frame trim (`getBounds` vẽ khung), frame xoay (mũi tên phải chỉ sang phải), texture t3x và spritesheet trên atlas t3x, ảnh PNG tải lên dạng RGBA4 / RGB565 / RGBA5551 / LA8, xoay quanh pivot, `zIndex`; màn dưới BitmapText thống kê | `screenshots/sprites.png` |
| `bunnymark` | Thỏ nảy: Sprite vs ParticleContainer, đo tự động nhiều mức, `PerfHud`; A/B thêm/bớt, Y đổi chế độ, chạm để thêm | `screenshots/bunnymark.png` |
| `graphics` | Mọi hình, lỗ, đường cong, join / cap / alignment, nét trong suốt, texture fill; MeshPlane uốn, MeshRope, TilingSprite (lặp phần cứng + ô CPU), NineSliceSprite | `screenshots/graphics.png` |
| `text` | Text TTF (viền, bóng, tiếng Việt, xuống dòng + 4 kiểu căn, letter spacing, chữ xoay), BitmapText (8×8, BMFont, `BitmapFont::install` có viền) | `screenshots/text.png` |
| `masks_filters` | RenderTexture (có mask stencil bên trong), `generateTexture`, mask scissor / stencil / sprite / lồng nhau, các filter | `screenshots/masks_filters.png` |
| `events` | Nút bấm, kéo thả, thanh trượt, hitArea tròn, nổi bọt / `stopPropagation`, Input; chuỗi chạm giả lập khi chụp | `screenshots/events.png` |
| `stereo` | Lớp 3D lập thể (`depth3D`), culling thế giới 3000 px | `screenshots/stereo.png`, `screenshots/stereo_sbs.png` (Citra side-by-side) |

## Kiểm thử

- `make tests`: 50 unit test trên máy tính — toán học, shape, màu, uv (NPOT, frame xoay, flipV),
  scene graph (biến đổi, id, bounds, sắp xếp), **quyết định batching** (thiết bị ghi lại lệnh vẽ: một
  lệnh cho 1000 sprite cùng atlas, ngắt khi đổi texture / blend, stream đầy), culling, mask (scissor /
  stencil), render texture, filter, lớp 3D, tam giác hoá (lõm, lỗ, diện tích), nét vẽ (diện tích theo
  join / alignment), bố cục chữ, BMFont, raster TTF, hit test và luồng sự kiện, Ticker, JSON /
  spritesheet, combiner của ColorMatrix trên bộ mô phỏng TEV, không cấp phát mỗi frame.
- Giả lập: `sh tools/shot.sh <ví-dụ> [giây]` chạy ví dụ trong một bản Citra **portable** (đường dẫn
  trong `tools/local.env`, không commit) và lưu `screenshots/<ví-dụ>.png` + log `.png.err` (các dòng
  `svcOutputDebugString` của ví dụ). `tools/crop.ps1` phóng to một vùng ảnh.
- `tools/mkassets.cpp` sinh mọi ảnh ví dụ (vẽ thủ tục) và BMFont từ DejaVu Sans vào `assets/generated/`.

## Dùng làm backend cho PiaEngine

TwoDS được thiết kế để sau này làm target build `com.pia.3ds` cho pipeline 2D của PiaEngine (Pia
dựng lại một scene kiểu Unity vào Pixi mỗi frame):
- đường giữ lại không cấp phát mỗi frame, biến đổi so sánh theo giá trị (Pia chỉ việc ghi field),
- `zIndex` số nguyên 32 bit = `sortingKey(layer, order)` của Pia (layer × 65536 + order),
- vòng lặp nóng (biến đổi, đỉnh sprite, batching) viết gọn, không gọi hàm ảo trong batcher,
- `Renderer` thuần (không phụ thuộc GL): có thể test trên máy tính bằng thiết bị ghi lại.

## Giấy phép

TwoDS: MIT (`LICENSE`). Tham khảo API PixiJS (MIT, `LICENSE-PIXI`). Thư viện bên thứ ba:
`stb_image.h`, `stb_truetype.h` (public domain / MIT), `font8x8_basic.h` (public domain), font
DejaVu Sans (`assets/fonts/DejaVu-LICENSE.txt`).

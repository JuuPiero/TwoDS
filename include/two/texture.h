// TwoDS - textures: TextureSource (GPU image), Texture (a frame of a source), RenderTexture.
// Mirrors pixi.js v8 rendering/renderers/shared/texture.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "math.h"

namespace two {

enum class ScaleMode : uint8_t { Linear, Nearest };
enum class AddressMode : uint8_t { ClampToEdge, Repeat, MirrorRepeat };

// CPU-side pixel formats a source can be uploaded as. Native = data already in the PICA tiled
// layout (t3x), uploaded as is with glCompressedTexImage2D (nativeFormat = GL enum).
enum class TextureFormat : uint8_t { RGBA8, RGBA4, RGB565, RGBA5551, LA8, A8, Native };

struct TextureSourceOptions {
    ScaleMode scaleMode = ScaleMode::Linear;
    AddressMode addressMode = AddressMode::ClampToEdge;
    // pixi.js alphaMode 'premultiply-alpha-on-upload' (default): rgb *= a when the pixels are set
    bool premultiplyOnUpload = true;
    TextureFormat format = TextureFormat::RGBA8;  // RGBA4 / RGB565 / RGBA5551 halve the memory
    bool mipmaps = false;
    std::string label;
};

// A GPU image. Storage is power-of-two (PICA rule, 8..1024); NPOT content is placed at the
// top-left of the storage (no resampling: frames stay pixel exact) and uvs account for it.
class TextureSource {
public:
    uint32_t width = 0, height = 0;            // content size in pixels
    uint32_t allocWidth = 8, allocHeight = 8;  // storage (power of two)
    float resolution = 1;
    ScaleMode scaleMode = ScaleMode::Linear;
    AddressMode addressMode = AddressMode::ClampToEdge;
    TextureFormat format = TextureFormat::RGBA8;
    bool premultipliedAlpha = true;  // rgb already multiplied by alpha
    bool flipV = false;              // native PICA data: v = 0 is the bottom row
    bool isRenderTarget = false;
    bool rtStencil = true;           // render targets: depth-stencil buffer attached (stencil masks)
    bool mipmaps = false;
    bool keepPixels = false;         // keep `pixels` after upload (CPU-side editing)
    bool repeatable() const { return width == allocWidth && height == allocHeight; }
    std::string label;
    uint32_t uid;

    // RGBA8 (or format-sized) rows top-down, allocWidth stride. Freed after upload unless keepPixels.
    std::vector<uint8_t> pixels;
    // Native data (t3x): every mip level concatenated, uploaded with glCompressedTexImage2D.
    uint32_t nativeFormat = 0;
    std::vector<uint8_t> nativeData;
    int nativeLevels = 1;

    uint32_t version = 1;   // bumped by update(): the device re-uploads
    uint32_t styleVersion = 1;  // scaleMode / addressMode changed
    uint32_t _gpuVersion = 0, _gpuStyle = 0;
    uint32_t _gpuHandle = 0;   // device object (GL texture name)
    void* _gpuData = nullptr;  // device private (render target framebuffer)
    // device generation that owns _gpuHandle / _gpuData: a texture kept across Application lifetimes
    // (the built-in font, an app switching libraries) re-uploads on the new device instead of
    // binding a name of the destroyed GL context
    uint32_t _gpuGen = 0;

    // Reloadable textures (t3x loaded from a file): the device may drop the GPU copy of one not drawn
    // recently (texture memory full, Device::evictTextures) and reloads it from `sourcePath` the next
    // time it is drawn. Empty = never evicted.
    std::string sourcePath;
    uint32_t lastUseFrame = 0;  // device frame of the last bind
    size_t gpuBytes = 0;        // texture memory the device holds for it (0 = none)
    bool evicted = false;       // GPU copy dropped; the data reloads on the next bind
    uint32_t _oomGen = 0;       // device "memory freed" counter when its upload last failed (0 = ok)
    // refills nativeData of an evicted source from sourcePath (installed by Assets)
    static bool (*reloader)(TextureSource* s);

    TextureSource();
    virtual ~TextureSource();
    TextureSource(const TextureSource&) = delete;
    TextureSource& operator=(const TextureSource&) = delete;

    // RGBA8 pixels (rows top-down, `stride` bytes per row, 0 = w * 4).
    static TextureSource* fromPixels(const uint8_t* rgba, int w, int h, const TextureSourceOptions& o = {},
                                     int stride = 0);
    // Allocates POT storage for w x h and copies the pixels (converting / premultiplying).
    void setPixels(const uint8_t* rgba, int w, int h, int stride, bool premultiply);
    void update() { version++; }
    void setStyle(ScaleMode s, AddressMode a) {
        if (s != scaleMode || a != addressMode) { scaleMode = s; addressMode = a; styleVersion++; }
    }
    void destroy() { delete this; }
    size_t byteSize() const;
};

struct TextureUvs {
    float x0, y0, x1, y1, x2, y2, x3, y3;  // corners: top-left, top-right, bottom-right, bottom-left
};

class Texture {
public:
    TextureSource* source = nullptr;
    Rectangle frame;            // region of the source, in pixels
    Rectangle orig;             // untrimmed size (orig.x / orig.y unused)
    Rectangle trim;             // where the frame sits inside orig (when hasTrim)
    bool hasTrim = false;
    uint8_t rotate = 0;         // pixi.js groupD8 (TexturePacker rotated frames use 2)
    Point defaultAnchor{0, 0};
    // nine-slice defaults from spritesheet "borders"
    float borderLeft = 0, borderTop = 0, borderRight = 0, borderBottom = 0;
    TextureUvs uvs{};
    uint32_t updateId = 1;
    std::string label;
    bool destroyed = false;

    Texture() = default;
    explicit Texture(TextureSource* src);
    Texture(TextureSource* src, const Rectangle& frame);
    Texture(TextureSource* src, const Rectangle& frame, const Rectangle& orig, const Rectangle* trim, uint8_t rotate,
            Point defaultAnchor = {0, 0});
    virtual ~Texture() {}
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    float width() const { return orig.width; }
    float height() const { return orig.height; }
    // recomputes uvs after frame / orig / rotate / source size changes
    void updateUvs();
    void update() { updateUvs(); updateId++; }
    // destroySource: also deletes the source
    void destroy(bool destroySource = false);

    // Shared 16x16 white texture (Graphics fills, tinted rectangles) and an empty one.
    static Texture* WHITE();
    static Texture* EMPTY();
    // Texture.from(path): Assets cache (PNG / JPEG / BMP / TGA / t3x)
    static Texture* from(const std::string& path);
};

struct RenderTextureOptions {
    int width = 256, height = 256;
    ScaleMode scaleMode = ScaleMode::Linear;
    bool stencil = true;  // depth-stencil buffer (stencil masks inside the texture)
    std::string label;
};

// A texture you can render into: renderer.render(container, {target = rt}).
class RenderTexture : public Texture {
public:
    bool stencil = true;
    static RenderTexture* create(const RenderTextureOptions& o);
    static RenderTexture* create(int width, int height) {
        RenderTextureOptions o;
        o.width = width;
        o.height = height;
        return create(o);
    }
    // new content size (storage grows to the next power of two; content is lost)
    void resize(int width, int height);
};

// pixi.js groupD8 subset used by texture rotation.
namespace groupD8 {
int uX(int ind);
int uY(int ind);
int vX(int ind);
int vY(int ind);
inline int add(int a, int b) { return (a + b) & 7; }  // rotations only
}  // namespace groupD8

}  // namespace two

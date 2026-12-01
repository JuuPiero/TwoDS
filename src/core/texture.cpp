// TwoDS - TextureSource, Texture, RenderTexture.
#include "two/texture.h"
#include <cstring>
#include "two/assets.h"
#include "two/device.h"

namespace two {

static Device* g_device = nullptr;
Device* currentDevice() { return g_device; }
void setCurrentDevice(Device* d) { g_device = d; }

static uint32_t g_sourceUid = 1;

bool (*TextureSource::reloader)(TextureSource* s) = nullptr;

TextureSource::TextureSource() : uid(g_sourceUid++) {}

TextureSource::~TextureSource() {
    if (g_device) g_device->releaseTexture(this);
}

static int bytesPerPixel(TextureFormat f) {
    switch (f) {
        case TextureFormat::RGBA8: return 4;
        case TextureFormat::RGBA4:
        case TextureFormat::RGB565:
        case TextureFormat::RGBA5551:
        case TextureFormat::LA8: return 2;
        case TextureFormat::A8: return 1;
        default: return 4;
    }
}

size_t TextureSource::byteSize() const {
    if (format == TextureFormat::Native) return gpuBytes ? gpuBytes : nativeData.size();
    return (size_t)allocWidth * allocHeight * bytesPerPixel(format);
}

TextureSource* TextureSource::fromPixels(const uint8_t* rgba, int w, int h, const TextureSourceOptions& o, int stride) {
    TextureSource* s = new TextureSource();
    s->scaleMode = o.scaleMode;
    s->addressMode = o.addressMode;
    s->format = o.format == TextureFormat::Native ? TextureFormat::RGBA8 : o.format;
    s->mipmaps = o.mipmaps;
    s->label = o.label;
    s->setPixels(rgba, w, h, stride, o.premultiplyOnUpload);
    return s;
}

void TextureSource::setPixels(const uint8_t* rgba, int w, int h, int stride, bool premultiply) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 1024) w = 1024;
    if (h > 1024) h = 1024;
    if (!stride) stride = w * 4;
    width = (uint32_t)w;
    height = (uint32_t)h;
    allocWidth = nextPow2((uint32_t)w);
    allocHeight = nextPow2((uint32_t)h);
    premultipliedAlpha = premultiply;
    const int bpp = bytesPerPixel(format);
    pixels.assign((size_t)allocWidth * allocHeight * bpp, 0);
    for (int y = 0; y < h; y++) {
        const uint8_t* src = rgba ? rgba + (size_t)y * stride : nullptr;
        uint8_t* dst = &pixels[(size_t)y * allocWidth * bpp];
        for (int x = 0; x < w; x++) {
            uint32_t r = 255, g = 255, b = 255, a = 255;
            if (src) {
                r = src[x * 4]; g = src[x * 4 + 1]; b = src[x * 4 + 2]; a = src[x * 4 + 3];
            }
            if (premultiply && a != 255) {
                r = (r * a + 127) / 255;
                g = (g * a + 127) / 255;
                b = (b * a + 127) / 255;
            }
            switch (format) {
                case TextureFormat::RGBA8:
                    dst[x * 4] = (uint8_t)r; dst[x * 4 + 1] = (uint8_t)g; dst[x * 4 + 2] = (uint8_t)b; dst[x * 4 + 3] = (uint8_t)a;
                    break;
                case TextureFormat::RGBA4: {
                    uint16_t v = (uint16_t)(((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | (a >> 4));
                    std::memcpy(dst + x * 2, &v, 2);
                    break;
                }
                case TextureFormat::RGB565: {
                    uint16_t v = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
                    std::memcpy(dst + x * 2, &v, 2);
                    break;
                }
                case TextureFormat::RGBA5551: {
                    uint16_t v = (uint16_t)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128 ? 1 : 0));
                    std::memcpy(dst + x * 2, &v, 2);
                    break;
                }
                case TextureFormat::LA8:
                    dst[x * 2] = (uint8_t)((r * 77 + g * 151 + b * 28) >> 8);
                    dst[x * 2 + 1] = (uint8_t)a;
                    break;
                case TextureFormat::A8: dst[x] = (uint8_t)a; break;
                default: break;
            }
        }
    }
    version++;
}

// ---------------------------------------------------------------------------------------------
namespace groupD8 {
static const int ux[8] = {1, 1, 0, -1, -1, -1, 0, 1};
static const int uy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int vx[8] = {0, -1, -1, -1, 0, 1, 1, 1};
static const int vy[8] = {1, 1, 0, -1, -1, -1, 0, 1};
int uX(int i) { return ux[i & 7]; }
int uY(int i) { return uy[i & 7]; }
int vX(int i) { return vx[i & 7]; }
int vY(int i) { return vy[i & 7]; }
}  // namespace groupD8

Texture::Texture(TextureSource* src) : source(src) {
    float w = src ? (float)src->width : 1, h = src ? (float)src->height : 1;
    frame = Rectangle(0, 0, w, h);
    orig = Rectangle(0, 0, w, h);
    updateUvs();
}

Texture::Texture(TextureSource* src, const Rectangle& f) : source(src), frame(f), orig(0, 0, f.width, f.height) {
    updateUvs();
}

Texture::Texture(TextureSource* src, const Rectangle& f, const Rectangle& o, const Rectangle* t, uint8_t rot, Point anchor)
    : source(src), frame(f), orig(o), rotate(rot), defaultAnchor(anchor) {
    if (t) {
        trim = *t;
        hasTrim = true;
    }
    updateUvs();
}

void Texture::updateUvs() {
    float W = source ? (float)source->allocWidth : 1, H = source ? (float)source->allocHeight : 1;
    float nX = frame.x / W, nY = frame.y / H, nW = frame.width / W, nH = frame.height / H;
    TextureUvs& u = uvs;
    if (rotate) {
        float w2 = nW / 2, h2 = nH / 2, cX = nX + w2, cY = nY + h2;
        int r = groupD8::add(rotate, 5);  // NW
        u.x0 = cX + w2 * groupD8::uX(r); u.y0 = cY + h2 * groupD8::uY(r);
        r = groupD8::add(r, 2);
        u.x1 = cX + w2 * groupD8::uX(r); u.y1 = cY + h2 * groupD8::uY(r);
        r = groupD8::add(r, 2);
        u.x2 = cX + w2 * groupD8::uX(r); u.y2 = cY + h2 * groupD8::uY(r);
        r = groupD8::add(r, 2);
        u.x3 = cX + w2 * groupD8::uX(r); u.y3 = cY + h2 * groupD8::uY(r);
    } else {
        u.x0 = nX; u.y0 = nY;
        u.x1 = nX + nW; u.y1 = nY;
        u.x2 = nX + nW; u.y2 = nY + nH;
        u.x3 = nX; u.y3 = nY + nH;
    }
    if (source && source->flipV) {
        u.y0 = 1 - u.y0; u.y1 = 1 - u.y1; u.y2 = 1 - u.y2; u.y3 = 1 - u.y3;
    }
}

void Texture::destroy(bool destroySource) {
    if (destroySource && source) {
        delete source;
        source = nullptr;
    }
    delete this;
}

Texture* Texture::WHITE() {
    static Texture* t = nullptr;
    if (!t) {
        uint8_t px[16 * 16 * 4];
        std::memset(px, 255, sizeof(px));
        TextureSourceOptions o;
        o.label = "WHITE";
        o.scaleMode = ScaleMode::Nearest;
        TextureSource* s = TextureSource::fromPixels(px, 16, 16, o);
        s->keepPixels = true;  // re-uploaded if the device restarts
        t = new Texture(s);
        t->label = "WHITE";
    }
    return t;
}

Texture* Texture::EMPTY() {
    static Texture* t = nullptr;
    if (!t) {
        uint8_t px[8 * 8 * 4];
        std::memset(px, 0, sizeof(px));
        TextureSourceOptions o;
        o.label = "EMPTY";
        TextureSource* s = TextureSource::fromPixels(px, 8, 8, o);
        s->keepPixels = true;
        t = new Texture(s);
        t->orig = Rectangle(0, 0, 1, 1);
        t->label = "EMPTY";
    }
    return t;
}

Texture* Texture::from(const std::string& path) { return Assets::load<Texture>(path); }

// ---------------------------------------------------------------------------------------------
RenderTexture* RenderTexture::create(const RenderTextureOptions& o) {
    TextureSource* s = new TextureSource();
    s->isRenderTarget = true;
    s->premultipliedAlpha = true;
    s->scaleMode = o.scaleMode;
    s->label = o.label;
    RenderTexture* rt = new RenderTexture();
    rt->source = s;
    rt->stencil = o.stencil;
    s->rtStencil = o.stencil;
    rt->label = o.label;
    rt->resize(o.width, o.height);
    return rt;
}

void RenderTexture::resize(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 1024) w = 1024;
    if (h > 1024) h = 1024;
    uint32_t aw = nextPow2((uint32_t)w), ah = nextPow2((uint32_t)h);
    if (aw != source->allocWidth || ah != source->allocHeight) {
        if (g_device) g_device->releaseTexture(source);
        source->allocWidth = aw;
        source->allocHeight = ah;
        source->version++;
    }
    source->width = (uint32_t)w;
    source->height = (uint32_t)h;
    frame = Rectangle(0, 0, (float)w, (float)h);
    orig = frame;
    update();
}

}  // namespace two

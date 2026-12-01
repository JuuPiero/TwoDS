// TwoDS - Assets, image decoding, Spritesheet.
#include "two/assets.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include "json.h"
#include "two/platform.h"
#include "two/text.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PSD
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_GIF
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#include "../../third_party/stb_image.h"

#ifdef __3DS__
#include <3ds.h>
#include <citro3d.h>
#include <tex3ds.h>
#include <GL/gl.h>
#include <GL/glext.h>
#endif

namespace two {

std::string Assets::basePath =
#ifdef __3DS__
    "romfs:/";
#else
    "";
#endif
TextureSourceOptions Assets::textureOptions;

namespace {
struct Registry {
    std::map<std::string, Assets::Entry> entries;
    std::map<std::string, std::string> aliases;
    std::map<std::string, Texture*> frames;  // spritesheet frame names (not owned)
};
Registry& reg() {
    static Registry r;
    return r;
}
}  // namespace

bool decodeImage(const uint8_t* data, size_t size, std::vector<uint8_t>& rgba, int& w, int& h) {
    int comp = 0;
    unsigned char* px = stbi_load_from_memory(data, (int)size, &w, &h, &comp, 4);
    if (!px) return false;
    rgba.assign(px, px + (size_t)w * h * 4);
    stbi_image_free(px);
    return true;
}

#ifdef __3DS__
static uint32_t glNativeFormat(GPU_TEXCOLOR f) {
    switch (f) {
        case GPU_RGBA8: return GL_RGBA8_NATIVE_3DS;
        case GPU_RGB8: return GL_RGB8_NATIVE_3DS;
        case GPU_RGBA5551: return GL_RGB5_A1_NATIVE_3DS;
        case GPU_RGB565: return GL_RGB565_NATIVE_3DS;
        case GPU_RGBA4: return GL_RGBA4_NATIVE_3DS;
        case GPU_LA8: return GL_LUMINANCE8_ALPHA8_NATIVE_3DS;
        case GPU_L8: return GL_LUMINANCE8_NATIVE_3DS;
        case GPU_A8: return GL_ALPHA8_NATIVE_3DS;
        case GPU_LA4: return GL_LUMINANCE4_ALPHA4_NATIVE_3DS;
        case GPU_L4: return GL_LUMINANCE4_NATIVE_3DS;
        case GPU_A4: return GL_ALPHA4_NATIVE_3DS;
        case GPU_ETC1: return GL_ETC1_RGB8_NATIVE_3DS;
        case GPU_ETC1A4: return GL_ETC1_ALPHA4_NATIVE_3DS;
        default: return 0;
    }
}

// bits per pixel of a GPU_TEXCOLOR
static int gpuBpp(int f) {
    switch (f) {
        case GPU_RGBA8: return 32;
        case GPU_RGB8: return 24;
        case GPU_L8:
        case GPU_A8:
        case GPU_LA4:
        case GPU_ETC1A4: return 8;
        case GPU_L4:
        case GPU_A4:
        case GPU_ETC1: return 4;
        default: return 16;
    }
}

// Reads a 2D .t3x straight into s->nativeData (libctru's decompress: no linear-heap copy through a
// C3D_Tex). Header: u16 subtextures, u8 log2 sizes - 3 (w bits 0-2, h bits 3-5, bit 6 = cube map),
// u8 GPU format, u8 mipmap levels, subtextures (6 x u16), then the compressed texture data.
// headerOnly: the description alone (data = the first 17 bytes at least); dataOnly: refills nativeData
static bool parseT3x(const uint8_t* data, size_t size, TextureSource* s, bool dataOnly, bool headerOnly = false) {
    if (size < 5) return false;
    const unsigned subs = data[0] | (data[1] << 8);
    const uint8_t sizes = data[2];
    if (sizes & 0x40) return false;  // cube map: not a TextureSource
    const int fmt = data[3];
    const uint32_t glFmt = glNativeFormat((GPU_TEXCOLOR)fmt);
    if (!glFmt) return false;
    const uint32_t w = 1u << ((sizes & 7) + 3), h = 1u << (((sizes >> 3) & 7) + 3);
    const int levels = data[4] + 1;
    size_t off = 5 + (size_t)subs * 12;
    if (off > size) return false;
    size_t total = 0;
    for (int l = 0; l < levels; l++) total += (size_t)(w >> l) * (h >> l) * gpuBpp(fmt) / 8;
    if (!dataOnly) {
        s->format = TextureFormat::Native;
        s->nativeFormat = glFmt;
        s->nativeLevels = levels;
        s->allocWidth = w;
        s->allocHeight = h;
        s->width = subs ? (uint32_t)(data[5] | (data[6] << 8)) : w;
        s->height = subs ? (uint32_t)(data[7] | (data[8] << 8)) : h;
        s->flipV = true;                // PICA order: v = 0 is the bottom row
        s->premultipliedAlpha = false;  // tex3ds keeps straight alpha
        s->mipmaps = levels > 1;
    }
    if (headerOnly) return true;
    s->nativeData.resize(total);
    if (!decompress(s->nativeData.data(), total, nullptr, (void*)(data + off), size - off)) {
        std::vector<uint8_t>().swap(s->nativeData);
        return false;
    }
    return true;
}

static TextureSource* loadT3x(const uint8_t* data, size_t size, const TextureSourceOptions& o) {
    TextureSource* s = new TextureSource();
    if (!parseT3x(data, size, s, false)) {
        delete s;
        return nullptr;
    }
    s->scaleMode = o.scaleMode;
    s->addressMode = o.addressMode;
    return s;
}

// TextureSource::reloader: the data of an evicted t3x texture, read again from its file
static bool reloadT3x(TextureSource* s) {
    std::vector<uint8_t> data;
    if (!readFile(s->sourcePath, data)) return false;
    return parseT3x(data.data(), data.size(), s, true);
}

// A t3x texture described by its header only: the data is read from the file when it is first drawn (the device
// reloads it like an evicted texture), so textures of hidden objects cost no memory
static TextureSource* lazyT3x(const std::string& path, const TextureSourceOptions& o) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    uint8_t head[17];
    size_t n = fread(head, 1, sizeof head, f);
    fclose(f);
    TextureSource* s = new TextureSource();
    if (n < 5 || !parseT3x(head, n, s, false, true)) {
        delete s;
        return nullptr;
    }
    s->scaleMode = o.scaleMode;
    s->addressMode = o.addressMode;
    s->label = path;
    s->sourcePath = path;
    s->evicted = true;
    TextureSource::reloader = reloadT3x;
    return s;
}
#endif

TextureSource* textureSourceFromFile(const std::string& path, const uint8_t* data, size_t size, const TextureSourceOptions& o) {
    if (extension(path) == ".t3x") {
#ifdef __3DS__
        TextureSource* s = loadT3x(data, size, o);
        if (s) {
            s->label = path;
            s->sourcePath = path;  // reloadable: the device may evict it
            TextureSource::reloader = reloadT3x;
        }
        return s;
#else
        return nullptr;
#endif
    }
    std::vector<uint8_t> rgba;
    int w, h;
    if (!decodeImage(data, size, rgba, w, h)) return nullptr;
    TextureSourceOptions opt = o;
    opt.label = path;
    return TextureSource::fromPixels(rgba.data(), w, h, opt);
}

std::string Assets::resolve(const std::string& path) {
    auto& r = reg();
    auto a = r.aliases.find(path);
    const std::string& p = a != r.aliases.end() ? a->second : path;
    if (p.find(':') != std::string::npos || (!p.empty() && p[0] == '/')) return p;
    return basePath + p;
}

void Assets::add(const std::string& alias, const std::string& src) { reg().aliases[alias] = src; }

void* Assets::find(const std::string& key, Kind kind) {
    auto& r = reg();
    auto it = r.entries.find(resolve(key));
    if (it != r.entries.end() && it->second.kind == kind) return it->second.object;
    return nullptr;
}

void Assets::store(const std::string& key, Kind kind, void* object) { reg().entries[resolve(key)] = Entry{kind, object}; }

static void destroyEntry(Assets::Entry& e) {
    auto& r = reg();
    switch (e.kind) {
        case Assets::Kind::Texture: {
            Texture* t = (Texture*)e.object;
            t->destroy(true);
            break;
        }
        case Assets::Kind::Spritesheet: {
            Spritesheet* s = (Spritesheet*)e.object;
            for (auto it = r.frames.begin(); it != r.frames.end();) {
                bool mine = false;
                for (auto& kv : s->textures)
                    if (kv.second == it->second) mine = true;
                it = mine ? r.frames.erase(it) : std::next(it);
            }
            delete s;
            break;
        }
        case Assets::Kind::BitmapFont: delete (BitmapFont*)e.object; break;
        case Assets::Kind::FontFace: delete (FontFace*)e.object; break;
    }
}

void Assets::unload(const std::string& key) {
    auto& r = reg();
    auto it = r.entries.find(resolve(key));
    if (it == r.entries.end()) return;
    Entry e = it->second;
    r.entries.erase(it);
    destroyEntry(e);
}

void Assets::unloadAll() {
    auto& r = reg();
    // fonts and sheets before textures they may reference
    std::map<std::string, Entry> all;
    all.swap(r.entries);
    for (int pass = 0; pass < 2; pass++)
        for (auto& kv : all) {
            bool tex = kv.second.kind == Kind::Texture;
            if ((pass == 0) != tex) destroyEntry(kv.second);
        }
    r.frames.clear();
}

template <>
Texture* Assets::get<Texture>(const std::string& key) {
    auto& r = reg();
    auto f = r.frames.find(key);
    if (f != r.frames.end()) return f->second;
    return (Texture*)find(key, Kind::Texture);
}
template <>
Spritesheet* Assets::get<Spritesheet>(const std::string& key) { return (Spritesheet*)find(key, Kind::Spritesheet); }
template <>
BitmapFont* Assets::get<BitmapFont>(const std::string& key) { return (BitmapFont*)find(key, Kind::BitmapFont); }
template <>
FontFace* Assets::get<FontFace>(const std::string& key) { return (FontFace*)find(key, Kind::FontFace); }

template <>
Texture* Assets::load<Texture>(const std::string& path) {
    if (Texture* t = get<Texture>(path)) return t;
    std::string full = resolve(path);
    TextureSource* s = nullptr;
#ifdef __3DS__
    if (extension(full) == ".t3x") s = lazyT3x(full, textureOptions);
#endif
    std::vector<uint8_t> data;
    if (!s && !readFile(full, data)) {
        log("TwoDS: cannot read %s\n", full.c_str());
        return Texture::EMPTY();
    }
    if (!s) s = textureSourceFromFile(full, data.data(), data.size(), textureOptions);
    if (!s) {
        log("TwoDS: cannot decode %s\n", full.c_str());
        return Texture::EMPTY();
    }
    Texture* t = new Texture(s);
    t->label = path;
    store(path, Kind::Texture, t);
    return t;
}

template <>
Spritesheet* Assets::load<Spritesheet>(const std::string& path) {
    if (Spritesheet* s = get<Spritesheet>(path)) return s;
    std::string full = resolve(path);
    std::string text;
    if (!readTextFile(full, text)) {
        log("TwoDS: cannot read %s\n", full.c_str());
        return nullptr;
    }
    Spritesheet* s = Spritesheet::parse(text, dirName(full));
    if (!s) return nullptr;
    store(path, Kind::Spritesheet, s);
    auto& r = reg();
    for (auto& kv : s->textures) r.frames[kv.first] = kv.second;
    return s;
}

template <>
BitmapFont* Assets::load<BitmapFont>(const std::string& path) {
    if (BitmapFont* f = get<BitmapFont>(path)) return f;
    BitmapFont* f = BitmapFont::load(resolve(path));
    if (f) store(path, Kind::BitmapFont, f);
    return f;
}

template <>
FontFace* Assets::load<FontFace>(const std::string& path) {
    if (FontFace* f = get<FontFace>(path)) return f;
    FontFace* f = FontFace::load(resolve(path));
    if (f) store(path, Kind::FontFace, f);
    return f;
}

// ---------------------------------------------------------------------------------------------
// Spritesheet

Spritesheet* Spritesheet::parse(const std::string& text, const std::string& dir, TextureSource* image) {
    json::Value root;
    std::string err;
    if (!json::parse(text, root, &err)) {
        log("TwoDS: spritesheet JSON: %s\n", err.c_str());
        return nullptr;
    }
    const json::Value* meta = root.get("meta");
    std::string imageName = meta ? meta->string("image") : std::string();
    float resolution = 1;
    if (meta) {
        const json::Value* sc = meta->get("scale");
        if (sc && sc->type == json::Value::Number) resolution = (float)sc->num;
        else if (sc && sc->type == json::Value::String) resolution = (float)std::atof(sc->str.c_str());
        if (resolution <= 0) resolution = 1;
    }
    Spritesheet* sheet = new Spritesheet();
    if (image) {
        sheet->source = image;
    } else {
        std::string ipath = joinPath(dir, imageName);
        sheet->imagePath = ipath;
        std::vector<uint8_t> data;
        if (!readFile(ipath, data) ||
            !(sheet->source = textureSourceFromFile(ipath, data.data(), data.size(), Assets::textureOptions))) {
            log("TwoDS: spritesheet image %s missing\n", ipath.c_str());
            delete sheet;
            return nullptr;
        }
    }
    auto addFrame = [&](const std::string& name, const json::Value& d) {
        const json::Value* fr = d.get("frame");
        if (!fr) return;
        float fx = std::floor((float)fr->number("x")), fy = std::floor((float)fr->number("y"));
        float fw = std::floor((float)fr->number("w")), fh = std::floor((float)fr->number("h"));
        bool rotated = d.boolean("rotated");
        bool trimmed = d.boolean("trimmed", true);
        const json::Value* ss = d.get("sourceSize");
        float ow = fw, oh = fh;
        if (trimmed && ss) {
            ow = std::floor((float)ss->number("w", fw));
            oh = std::floor((float)ss->number("h", fh));
        }
        Rectangle frame = rotated ? Rectangle(fx, fy, fh, fw) : Rectangle(fx, fy, fw, fh);
        Rectangle orig(0, 0, ow / resolution, oh / resolution);
        frame.x /= resolution; frame.y /= resolution; frame.width /= resolution; frame.height /= resolution;
        Rectangle trim;
        const json::Value* sss = d.get("spriteSourceSize");
        bool hasTrim = trimmed && sss && (ow != fw || oh != fh || sss->number("x") != 0 || sss->number("y") != 0);
        if (hasTrim)
            trim = Rectangle(std::floor((float)sss->number("x")) / resolution, std::floor((float)sss->number("y")) / resolution,
                             fw / resolution, fh / resolution);
        Point anchor{0, 0};
        if (const json::Value* an = d.get("anchor")) anchor = Point((float)an->number("x"), (float)an->number("y"));
        else if (const json::Value* pv = d.get("pivot")) anchor = Point((float)pv->number("x"), (float)pv->number("y"));
        Texture* t = new Texture(sheet->source, frame, orig, hasTrim ? &trim : nullptr, rotated ? 2 : 0, anchor);
        if (const json::Value* b = d.get("borders")) {
            t->borderLeft = (float)b->number("left");
            t->borderTop = (float)b->number("top");
            t->borderRight = (float)b->number("right");
            t->borderBottom = (float)b->number("bottom");
        }
        t->label = name;
        if (sheet->textures.count(name)) delete sheet->textures[name];
        else sheet->frameOrder.push_back(name);
        sheet->textures[name] = t;
    };
    if (const json::Value* frames = root.get("frames")) {
        if (frames->isObject()) {
            for (auto& kv : frames->obj) addFrame(kv.first, kv.second);
        } else if (frames->isArray()) {
            for (auto& f : frames->arr) addFrame(f.string("filename"), f);
        }
    }
    if (const json::Value* anims = root.get("animations")) {
        for (auto& kv : anims->obj) {
            std::vector<Texture*> list;
            for (auto& n : kv.second.arr)
                if (Texture* t = sheet->get(n.str)) list.push_back(t);
            sheet->animations[kv.first] = list;
        }
    }
    return sheet;
}

Spritesheet::~Spritesheet() {
    for (auto& kv : textures) delete kv.second;
    textures.clear();
    delete source;
}

Texture* Spritesheet::get(const std::string& frame) const {
    auto it = textures.find(frame);
    return it == textures.end() ? nullptr : it->second;
}

const std::vector<Texture*>& Spritesheet::animation(const std::string& name) const {
    static const std::vector<Texture*> empty;
    auto it = animations.find(name);
    return it == animations.end() ? empty : it->second;
}

}  // namespace two

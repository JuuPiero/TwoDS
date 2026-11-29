// Host tool: generates the example assets (procedural art, no third-party images) as PNG + JSON,
// and a BMFont (.fnt + page PNG) rasterized from a TrueType font with stb_truetype.
//   g++ -O2 -o tools/bin/mkassets tools/mkassets.cpp && tools/bin/mkassets <outdir> [font.ttf]
// Writes: bunny.png, sheet.png + sheet.json (TexturePacker hash format: coin / walk animations,
// a trimmed gem, a rotated arrow, a nine-slice panel), tile.png (32x32 POT), tile_npot.png (24x24),
// rope.png, glow.png, and with a font: dejavu20.fnt + dejavu20_0.png.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb_truetype.h"

static uint32_t crcTable[256];
static void initCrc() {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
}
static uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return c;
}
static void be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24)); v.push_back((uint8_t)(x >> 16)); v.push_back((uint8_t)(x >> 8)); v.push_back((uint8_t)x);
}
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    be32(out, (uint32_t)data.size());
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    be32(out, crc(td.data(), td.size()) ^ 0xFFFFFFFFu);
}

// RGBA PNG with stored (uncompressed) deflate blocks.
static bool writePng(const std::string& path, int w, int h, const std::vector<uint8_t>& px) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), px.begin() + (size_t)y * w * 4, px.begin() + (size_t)(y + 1) * w * 4);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    for (;;) {
        size_t n = raw.size() - pos;
        if (n > 65535) n = 65535;
        bool last = pos + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)n); z.push_back((uint8_t)(n >> 8));
        z.push_back((uint8_t)~n); z.push_back((uint8_t)(~n >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
        if (last) break;
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    be32(z, (b << 16) | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    be32(ihdr, (uint32_t)w); be32(ihdr, (uint32_t)h);
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    std::printf("wrote %s (%dx%d)\n", path.c_str(), w, h);
    return true;
}

// --------------------------------------------------------------------------------------------
// A tiny canvas with 4x4 supersampled shapes.
struct Canvas {
    int w, h;
    std::vector<float> c;  // premultiplied rgba floats
    Canvas(int w_, int h_) : w(w_), h(h_), c((size_t)w_ * h_ * 4, 0) {}
    template <class F>
    void shape(F inside, uint32_t rgb, float alpha = 1) {
        float r = ((rgb >> 16) & 255) / 255.0f, g = ((rgb >> 8) & 255) / 255.0f, b = (rgb & 255) / 255.0f;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int n = 0;
                for (int sy = 0; sy < 4; sy++)
                    for (int sx = 0; sx < 4; sx++) n += inside(x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4);
                if (!n) continue;
                float a = alpha * n / 16.0f;
                float* p = &c[((size_t)y * w + x) * 4];
                p[0] = r * a + p[0] * (1 - a);
                p[1] = g * a + p[1] * (1 - a);
                p[2] = b * a + p[2] * (1 - a);
                p[3] = a + p[3] * (1 - a);
            }
    }
    void ellipse(float cx, float cy, float rx, float ry, uint32_t rgb, float alpha = 1) {
        shape([&](float x, float y) { float dx = (x - cx) / rx, dy = (y - cy) / ry; return dx * dx + dy * dy <= 1; }, rgb, alpha);
    }
    void rect(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha = 1) {
        shape([&](float x, float y) { return x >= x0 && x < x1 && y >= y0 && y < y1; }, rgb, alpha);
    }
    // straight rgba bytes
    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> out((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; i++) {
            float a = c[i * 4 + 3];
            for (int k = 0; k < 3; k++) out[i * 4 + k] = (uint8_t)std::round(std::min(1.0f, a > 0 ? c[i * 4 + k] / a : 0) * 255);
            out[i * 4 + 3] = (uint8_t)std::round(std::min(1.0f, a) * 255);
        }
        return out;
    }
    void blit(const Canvas& src, int dx, int dy, bool rotateCW = false) {
        for (int y = 0; y < src.h; y++)
            for (int x = 0; x < src.w; x++) {
                // rotated 90 degrees clockwise: (x, y) -> (h - 1 - y, x) (TexturePacker "rotated")
                int tx = rotateCW ? dx + (src.h - 1 - y) : dx + x;
                int ty = rotateCW ? dy + x : dy + y;
                if (tx < 0 || ty < 0 || tx >= w || ty >= h) continue;
                std::memcpy(&c[((size_t)ty * w + tx) * 4], &src.c[((size_t)y * src.w + x) * 4], 16);
            }
    }
};

static void bunny(Canvas& cv, float ox, float oy) {
    // 26 x 37 like the pixi.js bunny: ears, head, body, eyes
    cv.ellipse(ox + 8, oy + 8, 3.2f, 8, 0xFFFFFF);
    cv.ellipse(ox + 18, oy + 8, 3.2f, 8, 0xFFFFFF);
    cv.ellipse(ox + 8, oy + 9, 1.4f, 5.5f, 0xF4A0B8);
    cv.ellipse(ox + 18, oy + 9, 1.4f, 5.5f, 0xF4A0B8);
    cv.ellipse(ox + 13, oy + 28, 10, 8.5f, 0xFFFFFF);
    cv.ellipse(ox + 13, oy + 19, 8, 6.5f, 0xFFFFFF);
    cv.ellipse(ox + 10, oy + 18, 1.3f, 1.6f, 0x202030);
    cv.ellipse(ox + 16, oy + 18, 1.3f, 1.6f, 0x202030);
    cv.ellipse(ox + 13, oy + 21.5f, 1.2f, 0.9f, 0xE07090);
}

struct Frame {
    std::string name;
    int x, y, w, h;           // in the atlas (w, h as stored)
    bool rotated = false;
    bool trimmed = false;
    int sx = 0, sy = 0, sw = 0, sh = 0;  // sourceSize + spriteSourceSize offset
    float ax = -1, ay = -1;
    int bl = 0, bt = 0, br = 0, bb = 0;
};

static std::string sheetJson(const std::vector<Frame>& frames, const char* image, int W, int H) {
    std::string j = "{\n  \"frames\": {\n";
    for (size_t i = 0; i < frames.size(); i++) {
        const Frame& f = frames[i];
        char buf[512];
        int fw = f.w, fh = f.h;  // TexturePacker: frame w / h are the unrotated sprite size
        int ow = f.trimmed ? f.sw : fw, oh = f.trimmed ? f.sh : fh;
        snprintf(buf, sizeof(buf),
                 "    \"%s\": {\"frame\": {\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}, \"rotated\": %s, \"trimmed\": %s, "
                 "\"spriteSourceSize\": {\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}, \"sourceSize\": {\"w\":%d,\"h\":%d}",
                 f.name.c_str(), f.x, f.y, fw, fh, f.rotated ? "true" : "false", f.trimmed ? "true" : "false", f.sx, f.sy,
                 fw, fh, ow, oh);
        j += buf;
        if (f.ax >= 0) {
            snprintf(buf, sizeof(buf), ", \"anchor\": {\"x\":%g,\"y\":%g}", f.ax, f.ay);
            j += buf;
        }
        if (f.bl) {
            snprintf(buf, sizeof(buf), ", \"borders\": {\"left\":%d,\"top\":%d,\"right\":%d,\"bottom\":%d}", f.bl, f.bt, f.br, f.bb);
            j += buf;
        }
        j += i + 1 < frames.size() ? "},\n" : "}\n";
    }
    j += "  },\n  \"animations\": {\n";
    j += "    \"coin\": [\"coin_0.png\",\"coin_1.png\",\"coin_2.png\",\"coin_3.png\",\"coin_4.png\",\"coin_5.png\"],\n";
    j += "    \"walk\": [\"walk_0.png\",\"walk_1.png\",\"walk_2.png\",\"walk_3.png\"]\n";
    char meta[256];
    snprintf(meta, sizeof(meta), "  },\n  \"meta\": {\"image\": \"%s\", \"format\": \"RGBA8888\", \"size\": {\"w\":%d,\"h\":%d}, \"scale\": \"1\"}\n}\n",
             image, W, H);
    j += meta;
    return j;
}

static bool writeText(const std::string& path, const std::string& s) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    std::fclose(f);
    std::printf("wrote %s\n", path.c_str());
    return true;
}

static void makeFont(const std::string& dir, const char* ttf, float px, const char* name) {
    FILE* f = std::fopen(ttf, "rb");
    if (!f) { std::printf("no font %s\n", ttf); return; }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> data((size_t)n);
    if (std::fread(data.data(), 1, (size_t)n, f) != (size_t)n) { std::fclose(f); return; }
    std::fclose(f);
    stbtt_fontinfo info;
    stbtt_InitFont(&info, data.data(), 0);
    float scale = stbtt_ScaleForMappingEmToPixels(&info, px);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    const int S = 256, pad = 1;
    std::vector<uint8_t> page((size_t)S * S * 4, 0);
    std::string chars;
    int x = pad, y = pad, rowH = 0, count = 0;
    std::vector<uint32_t> cps;
    for (uint32_t c = 32; c < 127; c++) cps.push_back(c);
    const uint32_t extra[] = {0xE0, 0xE1, 0xE2, 0xE3, 0xE8, 0xE9, 0xEA, 0xEC, 0xED, 0xF2, 0xF3, 0xF4, 0xF5, 0xF9, 0xFA, 0x103,
                              0x111, 0x1A1, 0x1B0, 0x1EA1, 0x1EB7, 0x1EBF, 0x1EC7, 0x1ED9, 0x1EDB, 0x1EE5, 0x1EF3};
    for (uint32_t c : extra) cps.push_back(c);
    for (uint32_t cp : cps) {
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&info, (int)cp, scale, scale, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&info, (int)cp, &adv, &lsb);
        if (x + gw + pad > S) { x = pad; y += rowH + pad; rowH = 0; }
        if (gw > 0 && gh > 0) {
            std::vector<uint8_t> g((size_t)gw * gh);
            stbtt_MakeCodepointBitmap(&info, g.data(), gw, gh, gw, scale, scale, (int)cp);
            for (int yy = 0; yy < gh; yy++)
                for (int xx = 0; xx < gw; xx++) {
                    uint8_t* p = &page[((size_t)(y + yy) * S + x + xx) * 4];
                    p[0] = p[1] = p[2] = 255;
                    p[3] = g[(size_t)yy * gw + xx];
                }
        }
        char buf[256];
        snprintf(buf, sizeof(buf), "char id=%u x=%d y=%d width=%d height=%d xoffset=%d yoffset=%d xadvance=%d page=0 chnl=15\n", cp,
                 x, y, gw, gh, x0, (int)std::round(asc * scale) + y0, (int)std::round(adv * scale));
        chars += buf;
        count++;
        x += gw + pad;
        if (gh > rowH) rowH = gh;
    }
    std::string kern;
    int kc = 0;
    for (uint32_t a : cps)
        for (uint32_t b : cps) {
            int k = (int)std::round(stbtt_GetCodepointKernAdvance(&info, (int)a, (int)b) * scale);
            if (k) {
                char buf[96];
                snprintf(buf, sizeof(buf), "kerning first=%u second=%u amount=%d\n", a, b, k);
                kern += buf;
                kc++;
            }
        }
    char head[512];
    snprintf(head, sizeof(head),
             "info face=\"%s\" size=%d bold=0 italic=0 charset=\"\" unicode=1 stretchH=100 smooth=1 aa=1 padding=0,0,0,0 spacing=1,1\n"
             "common lineHeight=%d base=%d scaleW=%d scaleH=%d pages=1 packed=0\n"
             "page id=0 file=\"%s_0.png\"\nchars count=%d\n",
             name, (int)px, (int)std::round((asc - desc + gap) * scale), (int)std::round(asc * scale), S, S, name, count);
    writeText(dir + "/" + name + ".fnt", std::string(head) + chars + "kernings count=" + std::to_string(kc) + "\n" + kern);
    writePng(dir + "/" + name + "_0.png", S, S, page);
}

int main(int argc, char** argv) {
    initCrc();
    std::string dir = argc > 1 ? argv[1] : ".";
    {
        Canvas cv(26, 37);
        bunny(cv, 0, 0);
        writePng(dir + "/bunny.png", cv.w, cv.h, cv.bytes());
    }
    // ---- spritesheet 128x128
    {
        Canvas atlas(128, 128);
        std::vector<Frame> frames;
        // coin: 6 frames 16x16 (spinning: ellipse width)
        for (int i = 0; i < 6; i++) {
            Canvas c(16, 16);
            float rx = 7.0f * std::fabs(std::cos(i * 3.14159f / 6)) + 1.0f;
            c.ellipse(8, 8, rx, 7, 0xC08010);
            c.ellipse(8, 8, rx * 0.75f, 5.2f, 0xFFD040);
            c.rect(8 - rx * 0.15f, 4, 8 + rx * 0.15f + 0.5f, 12, 0xFFF0A0);
            atlas.blit(c, i * 16, 0);
            frames.push_back({"coin_" + std::to_string(i) + ".png", i * 16, 0, 16, 16});
        }
        // walk: 4 frames 24x32, anchor at the feet
        for (int i = 0; i < 4; i++) {
            Canvas c(24, 32);
            float swing = std::sin(i * 3.14159f / 2) * 4;
            c.rect(9 + swing, 22, 12 + swing, 31, 0x304080);   // leg
            c.rect(12 - swing, 22, 15 - swing, 31, 0x203060);  // leg
            c.rect(7, 11, 17, 23, 0xD04030);                   // body
            c.ellipse(12, 7, 5, 5, 0xF0C090);                  // head
            c.rect(14, 6, 16, 8, 0x202020);                    // eye (facing right)
            c.rect(4 - swing * 0.5f, 12, 7, 20, 0xF0C090);     // arm
            atlas.blit(c, i * 24, 16);
            Frame f{"walk_" + std::to_string(i) + ".png", i * 24, 16, 24, 32};
            f.ax = 0.5f;
            f.ay = 1;
            frames.push_back(f);
        }
        // gem: trimmed 14x14 inside a 24x24 source, offset (5, 6)
        {
            Canvas c(14, 14);
            c.shape([](float x, float y) { return std::fabs(x - 7) + std::fabs(y - 7) <= 7; }, 0x20C0E0);
            c.shape([](float x, float y) { return std::fabs(x - 6) + std::fabs(y - 5) <= 3; }, 0xC0F8FF);
            atlas.blit(c, 96, 16);
            Frame f{"gem.png", 96, 16, 14, 14};
            f.trimmed = true;
            f.sx = 5; f.sy = 6; f.sw = 24; f.sh = 24;
            frames.push_back(f);
        }
        // arrow 32x12 pointing right, stored rotated (12 wide x 32 tall in the atlas)
        {
            Canvas c(32, 12);
            c.rect(0, 4, 22, 8, 0x40E040);
            c.shape([](float x, float y) { return x >= 20 && std::fabs(y - 6) <= (32 - x) * 0.55f; }, 0x40E040);
            atlas.blit(c, 112, 16, true);
            Frame f{"arrow.png", 112, 16, 32, 12};
            f.rotated = true;
            frames.push_back(f);
        }
        // nine-slice panel 24x24, borders 8
        {
            Canvas c(24, 24);
            c.shape([](float x, float y) {
                float dx = std::max(std::max(6 - x, x - 18), 0.0f), dy = std::max(std::max(6 - y, y - 18), 0.0f);
                return dx * dx + dy * dy <= 36;
            }, 0x2050A0);
            c.shape([](float x, float y) {
                float dx = std::max(std::max(7 - x, x - 17), 0.0f), dy = std::max(std::max(7 - y, y - 17), 0.0f);
                return dx * dx + dy * dy <= 16;
            }, 0x80B0F0);
            c.rect(4, 4, 20, 20, 0x3060B0, 0.0f);
            atlas.blit(c, 0, 48);
            Frame f{"panel.png", 0, 48, 24, 24};
            f.bl = f.bt = f.br = f.bb = 8;
            frames.push_back(f);
        }
        // bunny in the atlas too (bunnymark from a sheet)
        {
            Canvas c(26, 37);
            bunny(c, 0, 0);
            atlas.blit(c, 32, 48);
            frames.push_back({"bunny.png", 32, 48, 26, 37});
        }
        writePng(dir + "/sheet.png", atlas.w, atlas.h, atlas.bytes());
        writeText(dir + "/sheet.json", sheetJson(frames, "sheet.png", 128, 128));
        // the same frames on the tex3ds version of the atlas (examples convert sheet.png to sheet.t3x)
        writeText(dir + "/sheet_t3x.json", sheetJson(frames, "sheet.t3x", 128, 128));
    }
    // ---- tiles
    {
        Canvas t(32, 32);
        t.rect(0, 0, 32, 32, 0x3A7D44);
        t.rect(0, 0, 16, 16, 0x58A05E);
        t.rect(16, 16, 32, 32, 0x58A05E);
        t.ellipse(8, 8, 3, 3, 0xE8E070);
        writePng(dir + "/tile.png", 32, 32, t.bytes());
        Canvas n(24, 24);
        n.rect(0, 0, 24, 24, 0x8A5A30);
        n.rect(1, 1, 23, 11, 0xB07848);
        n.rect(0, 13, 11, 23, 0xB07848);
        n.rect(13, 13, 24, 23, 0xB07848);
        writePng(dir + "/tile_npot.png", 24, 24, n.bytes());
    }
    // ---- rope texture 64x16 (snake skin) and a glow
    {
        Canvas r(64, 16);
        for (int i = 0; i < 8; i++) r.ellipse(i * 8 + 4.0f, 8, 4.5f, 7, i % 2 ? 0x60C030 : 0x308020);
        r.rect(0, 7, 64, 9, 0xF0E060, 0.6f);
        writePng(dir + "/rope.png", 64, 16, r.bytes());
        Canvas g(32, 32);
        for (int k = 0; k < 8; k++) g.ellipse(16, 16, 16 - k * 2.0f, 16 - k * 2.0f, 0xFFFFFF, 0.15f);
        writePng(dir + "/glow.png", 32, 32, g.bytes());
    }
    if (argc > 2) makeFont(dir, argv[2], 20, "dejavu20");
    return 0;
}

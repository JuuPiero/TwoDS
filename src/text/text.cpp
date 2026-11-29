// TwoDS - FontFace (stb_truetype) and Text (rasterized into a texture).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include "two/platform.h"
#include "two/renderer.h"
#include "two/text.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb_truetype.h"

namespace two {

namespace {
std::map<std::string, FontFace*>& faces() {
    static std::map<std::string, FontFace*> m;
    return m;
}
FontFace* g_defaultFace = nullptr;
}  // namespace

FontFace* FontFace::fromMemory(std::vector<uint8_t> data, const std::string& family) {
    FontFace* f = new FontFace();
    f->data = static_cast<std::vector<uint8_t>&&>(data);
    stbtt_fontinfo* info = new stbtt_fontinfo();
    if (!stbtt_InitFont(info, f->data.data(), stbtt_GetFontOffsetForIndex(f->data.data(), 0))) {
        delete info;
        delete f;
        return nullptr;
    }
    f->_info = info;
    f->family = family;
    stbtt_GetFontVMetrics(info, &f->ascent, &f->descent, &f->lineGap);
    faces()[family] = f;
    if (!g_defaultFace) g_defaultFace = f;
    return f;
}

FontFace* FontFace::load(const std::string& path) {
    std::vector<uint8_t> d;
    if (!readFile(path, d)) {
        log("TwoDS: cannot read font %s\n", path.c_str());
        return nullptr;
    }
    return fromMemory(static_cast<std::vector<uint8_t>&&>(d), baseName(path));
}

FontFace* FontFace::get(const std::string& family) {
    auto it = faces().find(family);
    if (it != faces().end()) return it->second;
    return family.empty() ? g_defaultFace : g_defaultFace;  // unknown family: the first loaded face
}

FontFace::~FontFace() {
    auto it = faces().find(family);
    if (it != faces().end() && it->second == this) faces().erase(it);
    if (g_defaultFace == this) g_defaultFace = faces().empty() ? nullptr : faces().begin()->second;
    delete (stbtt_fontinfo*)_info;
}

bool FontFace::hasGlyph(uint32_t cp) const { return stbtt_FindGlyphIndex((stbtt_fontinfo*)_info, (int)cp) != 0; }

float FontFace::scaleForSize(float px) const { return stbtt_ScaleForMappingEmToPixels((stbtt_fontinfo*)_info, px); }

float faceAdvance(FontFace* f, uint32_t cp, float px) {
    int adv, lsb;
    stbtt_GetCodepointHMetrics((stbtt_fontinfo*)f->_info, (int)cp, &adv, &lsb);
    return adv * f->scaleForSize(px);
}

float faceKerning(FontFace* f, uint32_t a, uint32_t b, float px) {
    return stbtt_GetCodepointKernAdvance((stbtt_fontinfo*)f->_info, (int)a, (int)b) * f->scaleForSize(px);
}

// metrics adapter for the layout
namespace {
struct FaceMetrics : GlyphMetrics {
    stbtt_fontinfo* info;
    float scale;
    float lh, asc;
    std::map<uint32_t, float> cache;
    FaceMetrics(FontFace* f, float px) : info((stbtt_fontinfo*)f->_info), scale(f->scaleForSize(px)) {
        lh = (f->ascent - f->descent + f->lineGap) * scale;
        asc = f->ascent * scale;
    }
    float advance(uint32_t cp) override {
        auto it = cache.find(cp);
        if (it != cache.end()) return it->second;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(info, (int)cp, &adv, &lsb);
        float a = adv * scale;
        cache[cp] = a;
        return a;
    }
    float kerning(uint32_t a, uint32_t b) override { return stbtt_GetCodepointKernAdvance(info, (int)a, (int)b) * scale; }
    float lineHeight() override { return lh; }
    float ascent() override { return asc; }
};

// coverage helpers
void dilate(const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, int w, int h, float r) {
    dst.assign(src.size(), 0);
    int ri = (int)std::ceil(r);
    std::vector<std::pair<int, int>> offs;
    for (int dy = -ri; dy <= ri; dy++)
        for (int dx = -ri; dx <= ri; dx++)
            if (dx * dx + dy * dy <= r * r + 0.5f) offs.push_back({dx, dy});
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t v = src[(size_t)y * w + x];
            if (!v) continue;
            for (auto& o : offs) {
                int xx = x + o.first, yy = y + o.second;
                if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                uint8_t& d = dst[(size_t)yy * w + xx];
                if (v > d) d = v;
            }
        }
}

void boxBlur(std::vector<uint8_t>& a, int w, int h, int r) {
    if (r <= 0) return;
    std::vector<uint8_t> t(a.size());
    int win = r * 2 + 1;
    for (int y = 0; y < h; y++) {
        int sum = 0;
        for (int x = -r; x <= r; x++) sum += a[(size_t)y * w + std::min(std::max(x, 0), w - 1)];
        for (int x = 0; x < w; x++) {
            t[(size_t)y * w + x] = (uint8_t)(sum / win);
            int add = std::min(x + r + 1, w - 1), rem = std::max(x - r, 0);
            sum += a[(size_t)y * w + add] - a[(size_t)y * w + rem];
        }
    }
    for (int x = 0; x < w; x++) {
        int sum = 0;
        for (int y = -r; y <= r; y++) sum += t[(size_t)std::min(std::max(y, 0), h - 1) * w + x];
        for (int y = 0; y < h; y++) {
            a[(size_t)y * w + x] = (uint8_t)(sum / win);
            int add = std::min(y + r + 1, h - 1), rem = std::max(y - r, 0);
            sum += t[(size_t)add * w + x] - t[(size_t)rem * w + x];
        }
    }
}
}  // namespace

// Renders glyph coverage of a layout into an 8-bit buffer (shared with BitmapFont::install).
void rasterizeGlyphs(FontFace* face, float px, const TextLayout& lay, float ox, float oy, std::vector<uint8_t>& cov, int w,
                     int h) {
    stbtt_fontinfo* info = (stbtt_fontinfo*)face->_info;
    float scale = face->scaleForSize(px);
    std::vector<uint8_t> tmp;
    for (const LayoutGlyph& g : lay.glyphs) {
        float x = ox + g.x;
        float base = oy + g.line * lay.lineHeight + lay.ascent;
        float fx = x - std::floor(x);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBoxSubpixel(info, (int)g.cp, scale, scale, fx, 0, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw <= 0 || gh <= 0) continue;
        tmp.assign((size_t)gw * gh, 0);
        stbtt_MakeCodepointBitmapSubpixel(info, tmp.data(), gw, gh, gw, scale, scale, fx, 0, (int)g.cp);
        int bx = (int)std::floor(x) + x0, by = (int)std::floor(base + 0.5f) + y0;
        for (int yy = 0; yy < gh; yy++) {
            int ty = by + yy;
            if (ty < 0 || ty >= h) continue;
            for (int xx = 0; xx < gw; xx++) {
                int tx = bx + xx;
                if (tx < 0 || tx >= w) continue;
                uint8_t v = tmp[(size_t)yy * gw + xx];
                uint8_t& d = cov[(size_t)ty * w + tx];
                int s = d + v;
                d = (uint8_t)(s > 255 ? 255 : s);
            }
        }
    }
}

// premultiplied "over": dst = src + dst * (1 - src.a)
static inline void over(uint8_t* d, uint32_t rgb, float alpha, uint8_t cov) {
    if (!cov) return;
    float a = alpha * cov / 255.0f;
    float r = ((rgb >> 16) & 255) * a, g = ((rgb >> 8) & 255) * a, b = (rgb & 255) * a;
    float k = 1 - a;
    d[0] = (uint8_t)std::min(255.0f, r + d[0] * k + 0.5f);
    d[1] = (uint8_t)std::min(255.0f, g + d[1] * k + 0.5f);
    d[2] = (uint8_t)std::min(255.0f, b + d[2] * k + 0.5f);
    d[3] = (uint8_t)std::min(255.0f, a * 255.0f + d[3] * k + 0.5f);
}

// ---------------------------------------------------------------------------------------------
// Text

Text::Text(const std::string& text, const TextStyle& style) : text_(text), style_(style) {}

Text::~Text() {
    delete texture_;
    delete source_;
}

void Text::updateText() {
    if (!dirty_) return;
    dirty_ = false;
    FontFace* face = FontFace::get(style_.fontFamily);
    float res = resolution > 0 ? resolution : 1;
    if (!face) {
        static bool warned = false;
        if (!warned) { warned = true; log("TwoDS: Text needs a FontFace (Assets::load<FontFace>)\n"); }
        texW_ = texH_ = 0;
        return;
    }
    TextStyle s = style_;
    s.fontSize *= res;
    s.wordWrapWidth *= res;
    s.letterSpacing *= res;
    s.lineHeight *= res;
    s.leading *= res;
    FaceMetrics fm(face, s.fontSize);
    std::vector<uint32_t> cps;
    decodeUtf8(text_, cps);
    TextLayout lay;
    layoutText(cps, s, fm, lay);

    float sw = style_.stroke.width * res;
    float sdx = 0, sdy = 0, blur = 0;
    if (style_.dropShadow.enabled) {
        sdx = std::cos(style_.dropShadow.angle) * style_.dropShadow.distance * res;
        sdy = std::sin(style_.dropShadow.angle) * style_.dropShadow.distance * res;
        blur = style_.dropShadow.blur * res;
    }
    float pad = style_.padding * res + sw * 0.5f + blur + 1;
    float padR = pad + std::max(sdx, 0.0f), padB = pad + std::max(sdy, 0.0f);
    float padL = pad + std::max(-sdx, 0.0f), padT = pad + std::max(-sdy, 0.0f);
    int W = (int)std::ceil(lay.width + padL + padR), H = (int)std::ceil(lay.height + padT + padB);
    if (W > 1024) W = 1024;
    if (H > 1024) H = 1024;
    if (W < 1) W = 1;
    if (H < 1) H = 1;

    std::vector<uint8_t> fill((size_t)W * H, 0), stroke, shadow;
    rasterizeGlyphs(face, s.fontSize, lay, padL, padT, fill, W, H);
    if (sw > 0) dilate(fill, stroke, W, H, sw * 0.5f);
    std::vector<uint8_t> rgba((size_t)W * H * 4, 0);
    if (style_.dropShadow.enabled) {
        const std::vector<uint8_t>& srcCov = sw > 0 ? stroke : fill;
        shadow.assign(srcCov.size(), 0);
        int ix = (int)std::round(sdx), iy = (int)std::round(sdy);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int sx = x - ix, sy = y - iy;
                if (sx >= 0 && sy >= 0 && sx < W && sy < H) shadow[(size_t)y * W + x] = srcCov[(size_t)sy * W + sx];
            }
        boxBlur(shadow, W, H, (int)std::round(blur));
        for (size_t i = 0; i < shadow.size(); i++) over(&rgba[i * 4], style_.dropShadow.color, style_.dropShadow.alpha, shadow[i]);
    }
    if (sw > 0)
        for (size_t i = 0; i < stroke.size(); i++) over(&rgba[i * 4], style_.stroke.color, 1, stroke[i]);
    for (size_t i = 0; i < fill.size(); i++) over(&rgba[i * 4], style_.fill, style_.fillAlpha, fill[i]);

    if (!source_) {
        source_ = new TextureSource();
        source_->label = "Text";
        texture_ = new Texture();
        texture_->source = source_;
    }
    source_->setPixels(rgba.data(), W, H, 0, false);
    source_->premultipliedAlpha = true;
    texture_->frame = Rectangle(0, 0, (float)W, (float)H);
    texture_->orig = Rectangle(0, 0, W / res, H / res);
    texture_->trim = Rectangle(-padL / res, -padT / res, W / res, H / res);
    texture_->update();
    texW_ = lay.width / res;
    texH_ = lay.height / res;
    padL_ = padL / res;
    padT_ = padT / res;
}

void Text::localQuad(float& x0, float& y0, float& x1, float& y1) {
    updateText();
    x0 = -anchor.x * texW_ - padL_;
    y0 = -anchor.y * texH_ - padT_;
    x1 = x0 + (texture_ ? texture_->orig.width : 0);
    y1 = y0 + (texture_ ? texture_->orig.height : 0);
}

void Text::_render(RenderContext& ctx) {
    updateText();
    if (!texture_ || texW_ <= 0) return;
    float x0, y0, x1, y1;
    localQuad(x0, y0, x1, y1);
    const Matrix& m = worldTransform;
    float xy[8] = {m.a * x0 + m.c * y0 + m.tx, m.b * x0 + m.d * y0 + m.ty, m.a * x1 + m.c * y0 + m.tx,
                   m.b * x1 + m.d * y0 + m.ty, m.a * x1 + m.c * y1 + m.tx, m.b * x1 + m.d * y1 + m.ty,
                   m.a * x0 + m.c * y1 + m.tx, m.b * x0 + m.d * y1 + m.ty};
    if (roundPixels)
        for (float& v : xy) v = std::floor(v + 0.5f);
    ctx.batcher.quad(ctx.state(source_, worldBlend), xy, texture_->uvs, packVertexColor(worldTint, worldAlpha));
}

void Text::_addOwnBounds(Bounds& b, const Matrix& m) {
    updateText();
    float x0 = -anchor.x * texW_, y0 = -anchor.y * texH_;
    if (texW_ > 0) b.addFrame(x0, y0, x0 + texW_, y0 + texH_, m);
}

bool Text::_containsOwn(float lx, float ly) {
    updateText();
    float x0 = -anchor.x * texW_, y0 = -anchor.y * texH_;
    return lx >= x0 && lx < x0 + texW_ && ly >= y0 && ly < y0 + texH_;
}

float Text::width() { updateText(); return std::fabs(scale.x) * texW_; }
float Text::height() { updateText(); return std::fabs(scale.y) * texH_; }
void Text::setWidth(float w) { updateText(); if (texW_ > 0) scale.x = w / texW_; }
void Text::setHeight(float h) { updateText(); if (texH_ > 0) scale.y = h / texH_; }

}  // namespace two

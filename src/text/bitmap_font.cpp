// TwoDS - BitmapFont (BMFont .fnt, TTF install, built-in 8x8) and BitmapText.
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include "two/assets.h"
#include "two/platform.h"
#include "two/renderer.h"
#include "two/text.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#include "../../third_party/font8x8_basic.h"
#pragma GCC diagnostic pop

namespace two {

void rasterizeGlyphs(FontFace* face, float px, const TextLayout& lay, float ox, float oy, std::vector<uint8_t>& cov, int w,
                     int h);
float faceAdvance(FontFace* f, uint32_t cp, float px);
float faceKerning(FontFace* f, uint32_t a, uint32_t b, float px);

namespace {
std::map<std::string, BitmapFont*>& fonts() {
    static std::map<std::string, BitmapFont*> m;
    return m;
}
inline uint64_t pairKey(uint32_t a, uint32_t b) { return ((uint64_t)a << 32) | b; }
}  // namespace

BitmapFont::~BitmapFont() {
    auto it = fonts().find(fontFamily);
    if (it != fonts().end() && it->second == this) fonts().erase(it);
    for (auto& kv : chars) delete kv.second.texture;
    for (TextureSource* s : pages) delete s;
}

void BitmapFont::registerFont(BitmapFont* f) { fonts()[f->fontFamily] = f; }

BitmapFont* BitmapFont::get(const std::string& name) {
    auto it = fonts().find(name);
    return it == fonts().end() ? nullptr : it->second;
}

float BitmapFont::advance(uint32_t cp) {
    auto it = chars.find(cp);
    if (it == chars.end()) {
        it = chars.find('?');
        if (it == chars.end()) return fontSize * 0.5f * scale_;
    }
    return it->second.xAdvance * scale_;
}

float BitmapFont::kerning(uint32_t a, uint32_t b) {
    if (kernings.empty()) return 0;
    auto it = kernings.find(pairKey(a, b));
    return it == kernings.end() ? 0 : it->second * scale_;
}

// ---------------------------------------------------------------------------------------------
// BMFont text format

namespace {
// key=value pairs of one line ("char id=65 x=2 ..."); values may be quoted
void parseFields(const std::string& line, std::string& tag, std::map<std::string, std::string>& kv) {
    kv.clear();
    size_t i = 0, n = line.size();
    while (i < n && line[i] == ' ') i++;
    size_t s = i;
    while (i < n && line[i] != ' ') i++;
    tag = line.substr(s, i - s);
    while (i < n) {
        while (i < n && (line[i] == ' ' || line[i] == '\t')) i++;
        size_t k0 = i;
        while (i < n && line[i] != '=' && line[i] != ' ') i++;
        std::string key = line.substr(k0, i - k0);
        if (i >= n || line[i] != '=') continue;
        i++;
        std::string val;
        if (i < n && line[i] == '"') {
            size_t v0 = ++i;
            while (i < n && line[i] != '"') i++;
            val = line.substr(v0, i - v0);
            if (i < n) i++;
        } else {
            size_t v0 = i;
            while (i < n && line[i] != ' ' && line[i] != '\t') i++;
            val = line.substr(v0, i - v0);
        }
        kv[key] = val;
    }
}
float num(const std::map<std::string, std::string>& kv, const char* k, float def = 0) {
    auto it = kv.find(k);
    return it == kv.end() ? def : (float)std::atof(it->second.c_str());
}
}  // namespace

BitmapFont* BitmapFont::parseFnt(const std::string& text, const std::string& dir) {
    BitmapFont* f = new BitmapFont();
    std::map<int, TextureSource*> pageById;
    std::string tag;
    std::map<std::string, std::string> kv;
    size_t pos = 0;
    struct CharDef {
        uint32_t id;
        float x, y, w, h, xo, yo, xa;
        int page;
    };
    std::vector<CharDef> defs;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = e + 1;
        parseFields(line, tag, kv);
        if (tag == "info") {
            f->fontFamily = kv.count("face") ? kv["face"] : std::string("bitmap");
            f->fontSize = std::fabs(num(kv, "size", 16));
        } else if (tag == "common") {
            f->lineHeightPx = num(kv, "lineHeight");
            f->baseLine = num(kv, "base");
        } else if (tag == "page") {
            std::string file = kv["file"];
            std::string p = joinPath(dir, file);
            std::vector<uint8_t> data;
            TextureSource* s = nullptr;
            if (readFile(p, data)) {
                TextureSourceOptions o;
                o.label = p;
                s = textureSourceFromFile(p, data.data(), data.size(), o);
            }
            if (!s) log("TwoDS: BMFont page %s missing\n", p.c_str());
            else {
                pageById[(int)num(kv, "id")] = s;
                f->pages.push_back(s);
            }
        } else if (tag == "char") {
            defs.push_back({(uint32_t)num(kv, "id"), num(kv, "x"), num(kv, "y"), num(kv, "width"), num(kv, "height"),
                            num(kv, "xoffset"), num(kv, "yoffset"), num(kv, "xadvance"), (int)num(kv, "page")});
        } else if (tag == "kerning") {
            f->kernings[pairKey((uint32_t)num(kv, "first"), (uint32_t)num(kv, "second"))] = num(kv, "amount");
        }
    }
    for (auto& d : defs) {
        auto pg = pageById.find(d.page);
        BitmapFontChar c;
        c.xOffset = d.xo;
        c.yOffset = d.yo;
        c.xAdvance = d.xa;
        if (pg != pageById.end() && d.w > 0 && d.h > 0) c.texture = new Texture(pg->second, Rectangle(d.x, d.y, d.w, d.h));
        f->chars[d.id] = c;
    }
    if (f->fontSize <= 0) f->fontSize = f->lineHeightPx;
    return f;
}

BitmapFont* BitmapFont::load(const std::string& path) {
    std::string text;
    if (!readTextFile(path, text)) {
        log("TwoDS: cannot read %s\n", path.c_str());
        return nullptr;
    }
    BitmapFont* f = parseFnt(text, dirName(path));
    if (f) registerFont(f);
    return f;
}

// ---------------------------------------------------------------------------------------------
// BitmapFont.install: glyphs of a TrueType face packed into pages (shelf packing)

BitmapFont* BitmapFont::install(const std::string& name, FontFace* face, const BitmapFontInstallOptions& o) {
    if (!face) return nullptr;
    std::vector<uint32_t> cps;
    if (o.chars.empty()) {
        for (uint32_t c = 32; c < 127; c++) cps.push_back(c);
    } else {
        decodeUtf8(o.chars, cps);
    }
    BitmapFont* f = new BitmapFont();
    f->fontFamily = name;
    f->fontSize = o.fontSize;
    float scale = face->scaleForSize(o.fontSize);
    f->lineHeightPx = (face->ascent - face->descent + face->lineGap) * scale;
    f->baseLine = face->ascent * scale;
    const int S = (int)o.textureSize;
    const float sw = o.stroke.width;
    const int pad = (int)std::ceil(o.padding + sw * 0.5f);
    // each glyph rendered alone through the layout path (one glyph at x = 0)
    struct Page {
        std::vector<uint8_t> cov, stroke;
    };
    std::vector<Page> pages(1);
    pages[0].cov.assign((size_t)S * S, 0);
    int px = 0, py = 0, rowH = 0;
    TextStyle st;
    st.fontSize = o.fontSize;
    std::vector<std::pair<uint32_t, Rectangle>> rects;
    std::vector<int> rectPage;
    for (uint32_t cp : cps) {
        if (!face->hasGlyph(cp) && cp != ' ') continue;
        // glyph box from a one-glyph layout
        TextLayout lay;
        lay.lineHeight = f->lineHeightPx;
        lay.ascent = f->baseLine;
        lay.glyphs.push_back({cp, 0, 0});
        int gw = (int)std::ceil(o.fontSize * 1.5f) + pad * 2, gh = (int)std::ceil(f->lineHeightPx) + pad * 2;
        std::vector<uint8_t> tmp((size_t)gw * gh, 0);
        rasterizeGlyphs(face, o.fontSize, lay, (float)pad, (float)pad, tmp, gw, gh);
        // tight box
        int x0 = gw, y0 = gh, x1 = -1, y1 = -1;
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++)
                if (tmp[(size_t)y * gw + x]) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
        BitmapFontChar c;
        if (x1 < 0) {
            // empty glyph (space)
            f->chars[cp] = c;
            rects.push_back({cp, Rectangle()});
            rectPage.push_back(-1);
            continue;
        }
        x0 = std::max(0, x0 - pad);
        y0 = std::max(0, y0 - pad);
        x1 = std::min(gw - 1, x1 + pad);
        y1 = std::min(gh - 1, y1 + pad);
        int w = x1 - x0 + 1, h = y1 - y0 + 1;
        if (px + w > S) {
            px = 0;
            py += rowH + 1;
            rowH = 0;
        }
        if (py + h > S) {
            pages.emplace_back();
            pages.back().cov.assign((size_t)S * S, 0);
            px = py = rowH = 0;
        }
        Page& pg = pages.back();
        for (int y = 0; y < h; y++)
            std::memcpy(&pg.cov[(size_t)(py + y) * S + px], &tmp[(size_t)(y0 + y) * gw + x0], (size_t)w);
        c.xOffset = (float)(x0 - pad);
        c.yOffset = (float)(y0 - pad);
        f->chars[cp] = c;
        rects.push_back({cp, Rectangle((float)px, (float)py, (float)w, (float)h)});
        rectPage.push_back((int)pages.size() - 1);
        px += w + 1;
        if (h > rowH) rowH = h;
    }
    // pages -> textures (white + coverage, premultiplied; optional baked stroke)
    for (Page& pg : pages) {
        std::vector<uint8_t> rgba((size_t)S * S * 4, 0);
        std::vector<uint8_t> strokeCov;
        if (sw > 0) {
            strokeCov.assign(pg.cov.size(), 0);
            int r = (int)std::ceil(sw * 0.5f);
            for (int y = 0; y < S; y++)
                for (int x = 0; x < S; x++) {
                    uint8_t v = pg.cov[(size_t)y * S + x];
                    if (!v) continue;
                    for (int dy = -r; dy <= r; dy++)
                        for (int dx = -r; dx <= r; dx++) {
                            if (dx * dx + dy * dy > r * r) continue;
                            int xx = x + dx, yy = y + dy;
                            if (xx < 0 || yy < 0 || xx >= S || yy >= S) continue;
                            uint8_t& d = strokeCov[(size_t)yy * S + xx];
                            if (v > d) d = v;
                        }
                }
        }
        for (size_t i = 0; i < pg.cov.size(); i++) {
            float fa = pg.cov[i] / 255.0f, sa = sw > 0 ? strokeCov[i] / 255.0f : 0;
            float sr = ((o.stroke.color >> 16) & 255) / 255.0f, sg = ((o.stroke.color >> 8) & 255) / 255.0f,
                  sb = (o.stroke.color & 255) / 255.0f;
            // fill (white) over stroke
            float r = fa + sr * sa * (1 - fa), g = fa + sg * sa * (1 - fa), b = fa + sb * sa * (1 - fa);
            float a = fa + sa * (1 - fa);
            rgba[i * 4] = (uint8_t)(r * 255 + 0.5f);
            rgba[i * 4 + 1] = (uint8_t)(g * 255 + 0.5f);
            rgba[i * 4 + 2] = (uint8_t)(b * 255 + 0.5f);
            rgba[i * 4 + 3] = (uint8_t)(a * 255 + 0.5f);
        }
        TextureSourceOptions to;
        to.label = name;
        to.scaleMode = o.nearest ? ScaleMode::Nearest : ScaleMode::Linear;
        to.premultiplyOnUpload = false;
        TextureSource* s = TextureSource::fromPixels(rgba.data(), S, S, to);
        s->premultipliedAlpha = true;
        f->pages.push_back(s);
    }
    for (size_t i = 0; i < rects.size(); i++) {
        BitmapFontChar& c = f->chars[rects[i].first];
        if (rectPage[i] >= 0) c.texture = new Texture(f->pages[rectPage[i]], rects[i].second);
    }
    // advances and kerning from the face
    for (auto& kv : f->chars) kv.second.xAdvance = faceAdvance(face, kv.first, o.fontSize);
    for (auto& a : f->chars)
        for (auto& b : f->chars) {
            float k = faceKerning(face, a.first, b.first, o.fontSize);
            if (k != 0) f->kernings[pairKey(a.first, b.first)] = k;
        }
    registerFont(f);
    return f;
}

// ---------------------------------------------------------------------------------------------
// built-in 8x8 font

BitmapFont* BitmapFont::builtin() {
    static BitmapFont* f = nullptr;
    if (f) return f;
    f = new BitmapFont();
    f->fontFamily = "font8x8";
    f->fontSize = 8;
    f->lineHeightPx = 9;
    f->baseLine = 7;
    const int S = 128;  // 16 x 8 cells
    std::vector<uint8_t> rgba((size_t)S * 64 * 4, 0);
    for (int ch = 0; ch < 128; ch++) {
        int cx = (ch % 16) * 8, cy = (ch / 16) * 8;
        for (int y = 0; y < 8; y++) {
            uint8_t row = (uint8_t)font8x8_basic[ch][y];
            for (int x = 0; x < 8; x++)
                if (row & (1 << x)) {
                    uint8_t* p = &rgba[((size_t)(cy + y) * S + cx + x) * 4];
                    p[0] = p[1] = p[2] = p[3] = 255;
                }
        }
    }
    TextureSourceOptions o;
    o.label = "font8x8";
    o.scaleMode = ScaleMode::Nearest;
    TextureSource* s = TextureSource::fromPixels(rgba.data(), S, 64, o);
    s->keepPixels = true;
    f->pages.push_back(s);
    for (int ch = 32; ch < 127; ch++) {
        BitmapFontChar c;
        c.texture = new Texture(s, Rectangle((float)((ch % 16) * 8), (float)((ch / 16) * 8), 8, 8));
        c.xAdvance = 8;
        f->chars[(uint32_t)ch] = c;
    }
    registerFont(f);
    return f;
}

// ---------------------------------------------------------------------------------------------
// BitmapText

BitmapText::BitmapText(const std::string& text, const TextStyle& style) : text_(text), style_(style) {}

BitmapFont* BitmapText::font() {
    BitmapFont* f = BitmapFont::get(style_.fontFamily);
    return f ? f : BitmapFont::builtin();
}

void BitmapText::updateText() {
    if (!dirty_) return;
    dirty_ = false;
    BitmapFont* f = font();
    float s = f->fontSize > 0 ? style_.fontSize / f->fontSize : 1;
    f->scale_ = s;
    decodeUtf8(text_, cps_);
    layoutText(cps_, style_, *f, layout_);
    quads_.clear();
    float step = layout_.lineHeight + style_.leading;
    for (const LayoutGlyph& g : layout_.glyphs) {
        auto it = f->chars.find(g.cp);
        if (it == f->chars.end()) it = f->chars.find('?');
        if (it == f->chars.end() || !it->second.texture) continue;
        const BitmapFontChar& c = it->second;
        float x0 = g.x + c.xOffset * s, y0 = g.line * step + c.yOffset * s;
        quads_.push_back({x0, y0, x0 + c.texture->frame.width * s, y0 + c.texture->frame.height * s, c.texture});
    }
    w_ = layout_.width;
    h_ = layout_.height;
}

void BitmapText::_render(RenderContext& ctx) {
    updateText();
    if (quads_.empty()) return;
    const Matrix& m = worldTransform;
    float ox = -anchor.x * w_, oy = -anchor.y * h_;
    uint32_t color = packVertexColor(multiplyColors(style_.fill, worldTint), style_.fillAlpha * worldAlpha);
    for (const Quad& q : quads_) {
        float x0 = q.x0 + ox, y0 = q.y0 + oy, x1 = q.x1 + ox, y1 = q.y1 + oy;
        float xy[8] = {m.a * x0 + m.c * y0 + m.tx, m.b * x0 + m.d * y0 + m.ty, m.a * x1 + m.c * y0 + m.tx,
                       m.b * x1 + m.d * y0 + m.ty, m.a * x1 + m.c * y1 + m.tx, m.b * x1 + m.d * y1 + m.ty,
                       m.a * x0 + m.c * y1 + m.tx, m.b * x0 + m.d * y1 + m.ty};
        if (roundPixels)
            for (float& v : xy) v = std::floor(v + 0.5f);
        ctx.batcher.quad(ctx.state(q.texture->source, worldBlend), xy, q.texture->uvs, color);
    }
}

void BitmapText::_addOwnBounds(Bounds& b, const Matrix& m) {
    updateText();
    float x0 = -anchor.x * w_, y0 = -anchor.y * h_;
    if (w_ > 0) b.addFrame(x0, y0, x0 + w_, y0 + h_, m);
}

bool BitmapText::_containsOwn(float lx, float ly) {
    updateText();
    float x0 = -anchor.x * w_, y0 = -anchor.y * h_;
    return lx >= x0 && lx < x0 + w_ && ly >= y0 && ly < y0 + h_;
}

float BitmapText::width() { updateText(); return std::fabs(scale.x) * w_; }
float BitmapText::height() { updateText(); return std::fabs(scale.y) * h_; }

}  // namespace two

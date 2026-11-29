// TwoDS - text: TextStyle, layout (TextMetrics), Text (TTF rasterized into a texture with
// stb_truetype, like pixi.js canvas Text), BitmapFont / BitmapText (glyph quads in the batch).
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "container.h"
#include "texture.h"

namespace two {

enum class TextAlign : uint8_t { Left, Center, Right, Justify };
enum class WhiteSpace : uint8_t { Normal, Pre, PreLine };

struct TextDropShadow {
    bool enabled = false;
    uint32_t color = 0x000000;
    float alpha = 1;
    float angle = PI / 6;
    float distance = 5;
    float blur = 0;   // box blur radius in pixels (Text only)
};

struct TextStroke {
    uint32_t color = 0x000000;
    float width = 0;  // 0 = no stroke (Text only)
};

struct TextStyle {
    std::string fontFamily;     // Text: a FontFace name (file name without extension); BitmapText: a BitmapFont name
    float fontSize = 26;
    uint32_t fill = 0xFFFFFF;   // pixi.js default is black; white is handier on dark 3DS screens
    float fillAlpha = 1;
    TextAlign align = TextAlign::Left;
    WhiteSpace whiteSpace = WhiteSpace::Pre;
    bool wordWrap = false;
    float wordWrapWidth = 100;
    bool breakWords = false;
    float lineHeight = 0;       // 0 = the font's line height
    float letterSpacing = 0;
    float leading = 0;          // extra space between lines
    float padding = 0;
    TextStroke stroke;
    TextDropShadow dropShadow;
};

// Glyph metrics provider used by the layout (FontFace at a size, BitmapFont scaled).
class GlyphMetrics {
public:
    virtual ~GlyphMetrics() {}
    virtual float advance(uint32_t cp) = 0;
    virtual float kerning(uint32_t a, uint32_t b) { return 0; }
    virtual float lineHeight() = 0;
    virtual float ascent() = 0;   // baseline distance from the line top
};

struct LayoutGlyph {
    uint32_t cp;
    float x;      // left edge of the glyph cell (pen position)
    int line;
};

struct TextLayout {
    std::vector<LayoutGlyph> glyphs;  // visible glyphs (spaces / newlines excluded)
    std::vector<float> lineWidths;
    float width = 0;                  // widest line
    float height = 0;                 // lines * lineHeight (last line without leading)
    float lineHeight = 0;
    float ascent = 0;
};

// UTF-8 -> code points (invalid bytes become U+FFFD)
void decodeUtf8(const std::string& s, std::vector<uint32_t>& out);
// Lays out text: whitespace handling, word wrap, alignment (x offsets inside `width`).
void layoutText(const std::vector<uint32_t>& cps, const TextStyle& style, GlyphMetrics& m, TextLayout& out);

// A TrueType font (stb_truetype). Font data stays in memory.
class FontFace {
public:
    std::string family;
    static FontFace* load(const std::string& path);  // registered under its file name (no extension)
    static FontFace* fromMemory(std::vector<uint8_t> data, const std::string& family);
    static FontFace* get(const std::string& family);
    ~FontFace();
    bool hasGlyph(uint32_t cp) const;
    float scaleForSize(float pixelHeight) const;  // pixel size = ascent - descent (CSS-like em)
    // unscaled metrics
    int ascent = 0, descent = 0, lineGap = 0;
    void* _info = nullptr;  // stbtt_fontinfo
    std::vector<uint8_t> data;

private:
    FontFace() = default;
};

class Text : public Container {
public:
    Point anchor{0, 0};
    bool roundPixels = false;
    float resolution = 1;  // raster scale (2 = sharper when scaled up)

    explicit Text(const std::string& text = "", const TextStyle& style = TextStyle());
    ~Text() override;
    const std::string& text() const { return text_; }
    void setText(const std::string& t) { if (t != text_) { text_ = t; dirty_ = true; } }
    const TextStyle& style() const { return style_; }
    TextStyle& editStyle() { dirty_ = true; return style_; }  // modify then it re-rasterizes
    void setStyle(const TextStyle& s) { style_ = s; dirty_ = true; }
    // rasterizes now if needed (otherwise done at render / bounds time)
    void updateText();
    Texture* texture() { updateText(); return texture_; }
    float width() override;
    float height() override;
    void setWidth(float w) override;
    void setHeight(float h) override;

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }

private:
    std::string text_;
    TextStyle style_;
    bool dirty_ = true;
    TextureSource* source_ = nullptr;
    Texture* texture_ = nullptr;
    float texW_ = 0, texH_ = 0;  // laid-out text size in local units
    float padL_ = 0, padT_ = 0;  // texture margin left / top of the text box
    void localQuad(float& x0, float& y0, float& x1, float& y1);
};

struct BitmapFontChar {
    Texture* texture = nullptr;  // owned by the font
    float xOffset = 0, yOffset = 0, xAdvance = 0;
};

struct BitmapFontInstallOptions {
    float fontSize = 24;
    // characters to include (UTF-8); empty = printable ASCII
    std::string chars;
    uint32_t textureSize = 256;
    float padding = 2;
    bool nearest = false;
    TextStroke stroke;   // baked outline (pixel size)
};

class BitmapFont : public GlyphMetrics {
public:
    std::string fontFamily;
    float fontSize = 0;      // size the glyphs were made at
    float lineHeightPx = 0;
    float baseLine = 0;      // baseline from the line top
    std::unordered_map<uint32_t, BitmapFontChar> chars;
    std::unordered_map<uint64_t, float> kernings;
    std::vector<TextureSource*> pages;  // owned
    float scale_ = 1;        // layout scale (fontSize / this->fontSize), set by BitmapText

    ~BitmapFont() override;
    // BMFont text format (.fnt) with its page images loaded from `dir`
    static BitmapFont* parseFnt(const std::string& fntText, const std::string& dir);
    static BitmapFont* load(const std::string& path);  // .fnt; registered by its face name
    // pixi.js BitmapFont.install: glyphs rasterized from a TrueType face into atlas pages
    static BitmapFont* install(const std::string& name, FontFace* face, const BitmapFontInstallOptions& o = {});
    // built-in 8x8 pixel font (public domain font8x8), fontFamily "font8x8"
    static BitmapFont* builtin();
    static BitmapFont* get(const std::string& name);
    static void registerFont(BitmapFont* f);

    float advance(uint32_t cp) override;
    float kerning(uint32_t a, uint32_t b) override;
    float lineHeight() override { return lineHeightPx * scale_; }
    float ascent() override { return baseLine * scale_; }
};

class BitmapText : public Container {
public:
    Point anchor{0, 0};
    bool roundPixels = false;

    explicit BitmapText(const std::string& text = "", const TextStyle& style = TextStyle());
    const std::string& text() const { return text_; }
    void setText(const std::string& t) { if (t != text_) { text_ = t; dirty_ = true; } }
    const TextStyle& style() const { return style_; }
    TextStyle& editStyle() { dirty_ = true; return style_; }
    void setStyle(const TextStyle& s) { style_ = s; dirty_ = true; }
    BitmapFont* font();
    void updateText();
    float width() override;
    float height() override;
    // laid-out glyph quads (local): x0, y0, x1, y1 + texture, for tests
    struct Quad {
        float x0, y0, x1, y1;
        Texture* texture;
    };
    const std::vector<Quad>& quads() { updateText(); return quads_; }

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }

private:
    std::string text_;
    TextStyle style_;
    bool dirty_ = true;
    std::vector<Quad> quads_;
    float w_ = 0, h_ = 0;
    std::vector<uint32_t> cps_;
    TextLayout layout_;
};

}  // namespace two

// Text layout, BitmapFont / BitmapText, FontFace / Text rasterization, BMFont parsing.
#include "recording_device.h"
#include "test.h"

using namespace two;

namespace {
// every glyph 10 wide, line height 20
struct Fixed : GlyphMetrics {
    float advance(uint32_t) override { return 10; }
    float lineHeight() override { return 20; }
    float ascent() override { return 15; }
};
std::vector<uint32_t> cps(const char* s) {
    std::vector<uint32_t> v;
    decodeUtf8(s, v);
    return v;
}
}  // namespace

TEST(utf8_decode) {
    std::vector<uint32_t> v = cps("A\xC3\xA9\xE1\xBB\x87\xF0\x9F\x98\x80");  // A é ệ 😀
    CHECK_EQ(v.size(), 4);
    CHECK_EQ(v[0], 'A');
    CHECK_EQ(v[1], 0xE9);
    CHECK_EQ(v[2], 0x1EC7);
    CHECK_EQ(v[3], 0x1F600);
    std::vector<uint32_t> bad = cps("a\xC3");
    CHECK_EQ(bad.back(), 0xFFFD);
}

TEST(layout_wrap_align) {
    Fixed m;
    TextStyle s;
    TextLayout l;
    layoutText(cps("hello world"), s, m, l);
    CHECK_EQ(l.lineWidths.size(), 1);
    CHECK_NEAR(l.width, 110, 0);
    CHECK_EQ(l.glyphs.size(), 10);  // space not emitted
    CHECK_NEAR(l.glyphs[5].x, 60, 0);
    s.wordWrap = true;
    s.wordWrapWidth = 70;
    // "hello" + " " + "world" = 110 > 70, "world" + " " + "foo" = 90 > 70: three lines
    layoutText(cps("hello world foo"), s, m, l);
    CHECK_EQ(l.lineWidths.size(), 3);
    CHECK_NEAR(l.lineWidths[0], 50, 0);
    CHECK_NEAR(l.lineWidths[1], 50, 0);
    CHECK_NEAR(l.lineWidths[2], 30, 0);
    CHECK_NEAR(l.glyphs[5].x, 0, 0);  // "w" starts line 1
    CHECK_EQ(l.glyphs[5].line, 1);
}

TEST(layout_wrap_exact) {
    Fixed m;
    TextStyle s;
    s.wordWrap = true;
    s.wordWrapWidth = 70;
    TextLayout l;
    layoutText(cps("aaa bbb ccc"), s, m, l);
    // "aaa bbb" = 70 fits, "ccc" wraps
    CHECK_EQ(l.lineWidths.size(), 2);
    CHECK_NEAR(l.lineWidths[0], 70, 0);
    CHECK_NEAR(l.lineWidths[1], 30, 0);
    CHECK_EQ(l.glyphs.back().line, 1);
    CHECK_NEAR(l.height, 40, 0);
    // breakWords splits a long word
    s.breakWords = true;
    layoutText(cps("abcdefghijkl"), s, m, l);
    CHECK_EQ(l.lineWidths.size(), 2);
    CHECK_NEAR(l.lineWidths[0], 70, 0);
    // alignment
    s.wordWrap = false;
    s.align = TextAlign::Right;
    layoutText(cps("ab\nabcd"), s, m, l);
    CHECK_NEAR(l.glyphs[0].x, 20, 0);
    s.align = TextAlign::Center;
    layoutText(cps("ab\nabcd"), s, m, l);
    CHECK_NEAR(l.glyphs[0].x, 10, 0);
    s.align = TextAlign::Justify;
    layoutText(cps("a b c\nabcdefg"), s, m, l);
    // line 0: 3 letters + 2 spaces = 50, stretched to 70: each space +10
    CHECK_NEAR(l.glyphs[1].x, 30, 0);
    CHECK_NEAR(l.glyphs[2].x, 60, 0);
}

TEST(layout_whitespace_modes) {
    Fixed m;
    TextStyle s;
    TextLayout l;
    s.whiteSpace = WhiteSpace::Normal;
    layoutText(cps("  a   b \n c  "), s, m, l);
    CHECK_EQ(l.lineWidths.size(), 1);
    CHECK_NEAR(l.width, 50, 0);  // "a b c"
    s.whiteSpace = WhiteSpace::PreLine;
    layoutText(cps("  a   b \n c  "), s, m, l);
    CHECK_EQ(l.lineWidths.size(), 2);
    s.whiteSpace = WhiteSpace::Pre;
    layoutText(cps("a  b"), s, m, l);
    CHECK_NEAR(l.width, 40, 0);
    s.letterSpacing = 2;
    s.lineHeight = 30;
    s.leading = 5;
    layoutText(cps("ab\ncd"), s, m, l);
    CHECK_NEAR(l.width, 24, 0);
    CHECK_NEAR(l.height, 65, 0);
}

TEST(bitmap_text_builtin) {
    BitmapFont* f = BitmapFont::builtin();
    CHECK(f->chars.count('A'));
    TextStyle s;
    s.fontFamily = "font8x8";
    s.fontSize = 16;  // 2x
    BitmapText t("Hi!", s);
    CHECK_NEAR(t.width(), 48, 0);
    CHECK_NEAR(t.height(), 18, 0);
    const auto& q = t.quads();
    CHECK_EQ(q.size(), 3);
    CHECK_NEAR(q[1].x0, 16, 0);
    CHECK_NEAR(q[1].x1 - q[1].x0, 16, 0);
    // render: one draw, tinted by fill
    RecordingDevice dev;
    Renderer r;
    r.init(&dev);
    Container stage;
    t.editStyle().fill = 0xFF0000;
    stage.addChild(&t);
    r.beginFrame();
    r.render(&stage);
    r.endFrame();
    stage.removeChild(&t);
    CHECK_EQ(dev.draws.size(), 1);
    CHECK_EQ(dev.draws[0].vertices[0].color, packVertexColor(0xFF0000, 1));
    setCurrentDevice(nullptr);
}

TEST(bmfont_parse) {
    // a 2-glyph BMFont whose page cannot be loaded: glyph metrics still parse
    const char* fnt =
        "info face=\"Test Font\" size=-32 bold=0\n"
        "common lineHeight=40 base=30 scaleW=256 scaleH=256 pages=1\n"
        "page id=0 file=\"missing.png\"\n"
        "chars count=2\n"
        "char id=65 x=0 y=0 width=20 height=24 xoffset=1 yoffset=6 xadvance=22 page=0 chnl=15\n"
        "char id=66 x=20 y=0 width=18 height=24 xoffset=2 yoffset=6 xadvance=20 page=0 chnl=15\n"
        "kernings count=1\n"
        "kerning first=65 second=66 amount=-3\n";
    BitmapFont* f = BitmapFont::parseFnt(fnt, "nowhere/");
    CHECK(f->fontFamily == "Test Font");
    CHECK_NEAR(f->fontSize, 32, 0);
    CHECK_NEAR(f->lineHeightPx, 40, 0);
    CHECK_NEAR(f->baseLine, 30, 0);
    CHECK_EQ(f->chars.size(), 2);
    CHECK_NEAR(f->chars['A'].xAdvance, 22, 0);
    f->scale_ = 0.5f;
    CHECK_NEAR(f->kerning('A', 'B'), -1.5, 1e-6);
    CHECK_NEAR(f->advance('B'), 10, 1e-6);
    delete f;
}

TEST(font_face_text_raster) {
    FontFace* face = FontFace::load("../assets/fonts/DejaVuSans.ttf");
    CHECK(face != nullptr);
    if (!face) return;
    CHECK(face->hasGlyph('A'));
    CHECK(face->hasGlyph(0x1EC7));  // Vietnamese ệ
    TextStyle s;
    s.fontFamily = "DejaVuSans";
    s.fontSize = 20;
    s.stroke.width = 2;
    s.dropShadow.enabled = true;
    Text t("Xin chào 3DS", s);
    t.updateText();
    Texture* tex = t.texture();
    CHECK(tex != nullptr);
    CHECK(t.width() > 80 && t.width() < 200);
    CHECK(t.height() > 18 && t.height() < 30);
    // the texture has coverage
    TextureSource* src = tex->source;
    int opaque = 0;
    for (size_t i = 3; i < src->pixels.size(); i += 4) opaque += src->pixels[i] > 128;
    CHECK(opaque > 100);
    CHECK(src->premultipliedAlpha);
    // word wrap makes it taller
    t.editStyle().wordWrap = true;
    t.editStyle().wordWrapWidth = 60;
    float h1 = t.height();
    CHECK(h1 > 40);
    // BitmapFont.install from the face
    BitmapFontInstallOptions o;
    o.fontSize = 16;
    o.chars = "ABCabc xin chào";
    BitmapFont* bf = BitmapFont::install("dv16", face, o);
    CHECK(bf->chars.count('a'));
    CHECK(bf->chars.count(0xE0));  // à
    CHECK(bf->chars['A'].texture != nullptr);
    CHECK(bf->chars['A'].xAdvance > 8);
    TextStyle bs;
    bs.fontFamily = "dv16";
    bs.fontSize = 16;
    BitmapText bt("abc", bs);
    CHECK(bt.width() > 20 && bt.width() < 40);
    delete bf;
}

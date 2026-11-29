// TwoDS example: text.
// Top screen: Text rasterized from a TrueType font (DejaVu Sans, stb_truetype): stroke + drop
// shadow title, Vietnamese, word wrap with left / center / right / justify alignment, letter
// spacing, a rotating label, a counter re-rasterized once per second (Text caches its texture).
// Bottom screen: BitmapText with the built-in 8x8 font, a BMFont (.fnt made by tools/mkassets),
// and a BitmapFont installed at run time from the TTF (with a baked outline); a per-frame counter.
#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <two.h>

using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x2a2040;
    opt.bottomBackground = 0x182028;
    app.init(opt);

    double t0 = Ticker::now();
    FontFace* face = Assets::load<FontFace>("DejaVuSans.ttf");
    double tFace = Ticker::now() - t0;

    // ---------------------------------------------------------------- Text (TTF)
    TextStyle title;
    title.fontFamily = "DejaVuSans";
    title.fontSize = 30;
    title.fill = 0xFFD040;
    title.stroke.color = 0x803000;
    title.stroke.width = 4;
    title.dropShadow.enabled = true;
    title.dropShadow.color = 0x000000;
    title.dropShadow.alpha = 0.6f;
    title.dropShadow.distance = 4;
    title.dropShadow.blur = 2;
    t0 = Ticker::now();
    Text* t1 = app.stage.addChild(new Text("TwoDS Text", title));
    t1->updateText();
    double tTitle = Ticker::now() - t0;
    t1->anchor.set(0.5f, 0);
    t1->position.set(200, 4);

    TextStyle vi;
    vi.fontFamily = "DejaVuSans";
    vi.fontSize = 16;
    vi.fill = 0xFFFFFF;
    Text* t2 = app.stage.addChild(new Text("Xin chào! Tiếng Việt có dấu: ắ ặ ề ộ ữ đ", vi));
    t2->position.set(8, 50);

    const char* para = "The quick brown fox jumps over the lazy dog, twice.";
    const TextAlign aligns[4] = {TextAlign::Left, TextAlign::Center, TextAlign::Right, TextAlign::Justify};
    for (int i = 0; i < 4; i++) {
        TextStyle w;
        w.fontFamily = "DejaVuSans";
        w.fontSize = 11;
        w.fill = 0xC0E0FF;
        w.wordWrap = true;
        w.wordWrapWidth = 88;
        w.align = aligns[i];
        Graphics* box = app.stage.addChild(new Graphics());
        box->rect(8 + i * 98.0f, 78, 90, 62).fill(0x000000, 0.35f);
        Text* p = app.stage.addChild(new Text(para, w));
        p->position.set(9 + i * 98.0f, 80);
    }

    TextStyle spaced = vi;
    spaced.letterSpacing = 4;
    spaced.fill = 0x80FF80;
    Text* t3 = app.stage.addChild(new Text("LETTER SPACING", spaced));
    t3->position.set(8, 150);

    TextStyle rot = vi;
    rot.fontSize = 20;
    rot.fill = 0xFF80C0;
    Text* spin = app.stage.addChild(new Text("rotate", rot));
    spin->anchor.set(0.5f);
    spin->position.set(330, 190);

    TextStyle cnt = vi;
    cnt.fontSize = 18;
    Text* counter = app.stage.addChild(new Text("", cnt));
    counter->position.set(8, 180);

    // ---------------------------------------------------------------- BitmapText
    TextStyle b8;
    b8.fontFamily = "font8x8";
    b8.fontSize = 8;
    BitmapText* small = app.bottom.addChild(new BitmapText("Built-in 8x8 font (font8x8, public domain)", b8));
    small->position.set(6, 6);
    b8.fontSize = 16;
    b8.fill = 0xFFA040;
    BitmapText* big = app.bottom.addChild(new BitmapText("8x8 at 16px", b8));
    big->position.set(6, 18);

    BitmapFont* fnt = Assets::load<BitmapFont>("dejavu20.fnt");
    TextStyle bm;
    bm.fontFamily = fnt ? fnt->fontFamily : "";
    bm.fontSize = 20;
    BitmapText* bmText = app.bottom.addChild(new BitmapText("BMFont .fnt: Kerning AV To", bm));
    bmText->position.set(6, 40);
    bm.fontSize = 14;
    bm.fill = 0x80FFFF;
    BitmapText* bmSmall = app.bottom.addChild(new BitmapText("scaled to 14px, tinted", bm));
    bmSmall->position.set(6, 64);

    BitmapFontInstallOptions io;
    io.fontSize = 18;
    io.chars = " !?0123456789:.,abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZàáạảãâầấậẩẫăằắặẳẵèéẹẻẽêềếệểễìíịỉĩòóọỏõôồốộổỗơờớợởỡùúụủũưừứựửữỳýỵỷỹđĐ";
    io.stroke.width = 3;
    io.stroke.color = 0x000000;
    t0 = Ticker::now();
    BitmapFont* installed = BitmapFont::install("dejavu18", face, io);
    double tInstall = Ticker::now() - t0;
    TextStyle is;
    is.fontFamily = "dejavu18";
    is.fontSize = 18;
    BitmapText* iText = app.bottom.addChild(new BitmapText("BitmapFont.install: Chào bạn!", is));
    iText->position.set(6, 86);
    is.fill = 0x60FF60;
    is.wordWrap = true;
    is.wordWrapWidth = 300;
    is.align = TextAlign::Center;
    BitmapText* wrapped = app.bottom.addChild(
        new BitmapText("Word wrap and center alignment work for BitmapText too, glyphs are batched quads.", is));
    wrapped->position.set(10, 112);

    TextStyle fc = is;
    fc.wordWrap = false;
    fc.fill = 0xFFFFFF;
    fc.align = TextAlign::Left;
    BitmapText* frameText = app.bottom.addChild(new BitmapText("", fc));
    frameText->position.set(6, 210);

    log("text: face load %.1f ms, title raster %.1f ms, install %d glyphs %.1f ms, fnt %s\n", tFace, tTitle,
        installed ? (int)installed->chars.size() : 0, tInstall, fnt ? "ok" : "missing");

    float t = 0;
    int frame = 0, lastSecond = -1;
    app.ticker.add([&](Ticker& tk) {
        t += tk.deltaTime / 60.0f;
        spin->rotation = t;
        int sec = (int)t;
        if (sec != lastSecond) {
            lastSecond = sec;
            char buf[64];
            snprintf(buf, sizeof(buf), "Text counter: %d s", sec);
            double r0 = Ticker::now();
            counter->setText(buf);
            counter->updateText();
            if (sec == 3) log("text: counter re-raster %.2f ms\n", Ticker::now() - r0);
        }
        char fb[64];
        snprintf(fb, sizeof(fb), "BitmapText per frame: %d", frame);
        frameText->setText(fb);
        if (++frame == 240) {
            const RenderStats& s = app.renderer.lastFrame;
            log("text: draws %u quads %u objects %u\n", s.drawCalls, s.quads, s.objects);
        }
    });
    app.run();
    return 0;
}

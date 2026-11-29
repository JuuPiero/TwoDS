// TwoDS example: core scene graph + sprites.
//  - Sprite: anchor, tint, alpha, scale, rotation, blend modes (normal / add / multiply / screen /
//    min / max / subtract over a striped background)
//  - Spritesheet (TexturePacker JSON): AnimatedSprite (coin, walk with a feet anchor), a trimmed
//    frame (gem, its getBounds() outlined), a rotated frame (arrow must point right)
//  - Container hierarchy with pivot rotation, zIndex sorting (sortableChildren), t3x texture
//  - bottom screen: BitmapText (built-in 8x8 font) with live stats
#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <two.h>

using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x1a2a3a;
    opt.bottomBackground = 0x101418;
    app.init(opt);

    Texture* bunny = Assets::load<Texture>("bunny.png");
    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");
    Texture* tile = Assets::load<Texture>("tile.t3x");

    // ---- blend modes over stripes (left part of the top screen)
    Graphics* stripes = app.stage.addChild(new Graphics());
    for (int i = 0; i < 8; i++) stripes->rect(4, 4 + i * 12.0f, 196, 12).fill(i & 1 ? 0x3080ff : 0xff8030);
    const BlendMode modes[7] = {BlendMode::Normal, BlendMode::Add, BlendMode::Multiply, BlendMode::Screen,
                                BlendMode::Min, BlendMode::Max, BlendMode::Subtract};
    for (int i = 0; i < 7; i++) {
        Sprite* s = app.stage.addChild(new Sprite(bunny));
        s->anchor.set(0.5f);
        s->position.set(18 + i * 27.0f, 52);
        s->tint = 0xC0FFC0;
        s->blendMode = modes[i];
    }

    // ---- tint / alpha / scale / rotation row
    std::vector<Sprite*> spinners;
    const uint32_t tints[5] = {0xFFFFFF, 0xFF6060, 0x60FF60, 0x6060FF, 0xFFFF40};
    for (int i = 0; i < 5; i++) {
        Sprite* s = app.stage.addChild(new Sprite(bunny));
        s->anchor.set(0.5f);
        s->position.set(24 + i * 40.0f, 130);
        s->tint = tints[i];
        s->alpha = 1.0f - i * 0.15f;
        s->scale.set(0.8f + i * 0.15f);
        spinners.push_back(s);
    }

    // ---- spritesheet: animations, trimmed and rotated frames
    AnimatedSprite* coin = app.stage.addChild(new AnimatedSprite(sheet->animation("coin")));
    coin->animationSpeed = 0.2f;
    coin->anchor.set(0.5f);
    coin->scale.set(2);
    coin->position.set(240, 30);
    coin->play();
    AnimatedSprite* walker = app.stage.addChild(new AnimatedSprite(sheet->animation("walk")));
    walker->animationSpeed = 0.12f;
    walker->updateAnchor = true;  // feet anchor from the JSON
    walker->position.set(220, 228);
    walker->scale.set(2);
    walker->play();
    Graphics* ground = app.stage.addChild(new Graphics());
    ground->rect(0, 228, 400, 12).fill(0x405030);

    Sprite* gem = app.stage.addChild(new Sprite(sheet->get("gem.png")));
    gem->anchor.set(0.5f);
    gem->scale.set(3);
    gem->position.set(300, 40);
    Graphics* gemBox = app.stage.addChild(new Graphics());

    Sprite* arrow = app.stage.addChild(new Sprite(sheet->get("arrow.png")));
    arrow->position.set(330, 70);
    arrow->scale.set(2);

    // ---- t3x texture (tex3ds, PICA layout)
    Sprite* t3x = app.stage.addChild(new Sprite(tile));
    t3x->position.set(350, 20);
    t3x->scale.set(1.25f);

    // ---- the same spritesheet on a t3x atlas (tex3ds, PICA order: uvs flipped by TextureSource::flipV)
    Spritesheet* sheetT3x = Assets::load<Spritesheet>("sheet_t3x.json");
    Sprite* arrowT3x = app.stage.addChild(new Sprite(sheetT3x->get("arrow.png")));  // rotated frame
    arrowT3x->position.set(350, 100);
    AnimatedSprite* coinT3x = app.stage.addChild(new AnimatedSprite(sheetT3x->animation("coin")));
    coinT3x->animationSpeed = 0.2f;
    coinT3x->anchor.set(0.5f);
    coinT3x->scale.set(1.5f);
    coinT3x->position.set(382, 150);
    coinT3x->play();
    Sprite* gemT3x = app.stage.addChild(new Sprite(sheetT3x->get("gem.png")));  // trimmed frame
    gemT3x->anchor.set(0.5f);
    gemT3x->position.set(355, 150);

    // ---- the same PNG uploaded in the 16-bit / 8-bit formats (TextureSourceOptions::format)
    {
        std::vector<uint8_t> file, rgba;
        int w, h;
        if (readFile(Assets::resolve("bunny.png"), file) && decodeImage(file.data(), file.size(), rgba, w, h)) {
            const TextureFormat fmts[4] = {TextureFormat::RGBA4, TextureFormat::RGB565, TextureFormat::RGBA5551,
                                           TextureFormat::LA8};
            for (int i = 0; i < 4; i++) {
                TextureSourceOptions o;
                o.format = fmts[i];
                Texture* tex = new Texture(TextureSource::fromPixels(rgba.data(), w, h, o));  // leaked on exit (demo)
                Sprite* s = app.stage.addChild(new Sprite(tex));
                s->position.set(4 + i * 30.0f, 160);
            }
        }
    }

    // ---- hierarchy: a pivoted container with children orbiting
    Container* orbit = app.stage.addChild(new Container());
    orbit->position.set(300, 150);
    orbit->pivot.set(0, 0);
    for (int i = 0; i < 6; i++) {
        Sprite* s = orbit->addChild(new Sprite(sheet->get("bunny.png")));
        s->anchor.set(0.5f);
        float a = i * PI_2 / 6;
        s->position.set(std::cos(a) * 40, std::sin(a) * 40);
        s->scale.set(0.6f);
        s->tint = tints[i % 5];
    }

    // ---- zIndex sorting: three overlapping squares, the front one changes every second
    Container* sorted = app.stage.addChild(new Container());
    sorted->sortableChildren = true;
    sorted->position.set(205, 95);
    Graphics* sq[3];
    const uint32_t sqc[3] = {0xE04040, 0x40E040, 0x4040E0};
    for (int i = 0; i < 3; i++) {
        sq[i] = sorted->addChild(new Graphics());
        sq[i]->roundRect(0, 0, 30, 30, 5).fill(sqc[i]).stroke(StrokeStyle(2, 0xFFFFFF));
        sq[i]->position.set(i * 12.0f, i * 12.0f);
    }

    // ---- bottom screen text
    TextStyle st;
    st.fontFamily = "font8x8";
    st.fontSize = 8;
    BitmapText* title = app.bottom.addChild(new BitmapText("TwoDS - sprites", st));
    title->position.set(8, 8);
    title->editStyle().fontSize = 16;
    title->editStyle().fill = 0xFFD040;
    BitmapText* info = app.bottom.addChild(new BitmapText("", st));
    info->position.set(8, 40);

    int frame = 0;
    float t = 0;
    app.ticker.add([&](Ticker& tk) {
        t += tk.deltaTime / 60.0f;
        for (size_t i = 0; i < spinners.size(); i++) spinners[i]->rotation = t * (0.5f + i * 0.3f);
        orbit->rotation = t * 0.8f;
        walker->x = 220 + std::fmod(t * 30, 160);
        gem->rotation = std::sin(t) * 0.4f;
        Rectangle b = gem->getBounds();
        gemBox->clear();
        gemBox->rect(b.x, b.y, b.width, b.height).stroke(StrokeStyle(1, 0xFFFFFF, 0.8f));
        int front = ((int)t) % 3;
        for (int i = 0; i < 3; i++) sq[i]->zIndex = i == front ? 10 : i;
        char buf[256];
        const RenderStats& s = app.renderer.lastFrame;
        snprintf(buf, sizeof(buf),
                 "frame %d\ndraw calls %u\nquads %u  vertices %u\nobjects %u\nbatch breaks: tex %u blend %u\n"
                 "coin frame %d  walk frame %d\nfront square %d",
                 frame, s.drawCalls, s.quads, s.vertices, s.objects, s.breaksTexture, s.breaksBlend, coin->currentFrame(),
                 walker->currentFrame(), front);
        info->setText(buf);
        if (++frame == 240)
            log("sprites: frame %d draws %u quads %u verts %u objects %u breaks tex %u blend %u other %u\n", frame,
                s.drawCalls, s.quads, s.vertices, s.objects, s.breaksTexture, s.breaksBlend, s.breaksOther);
    });
    app.run();
    return 0;
}

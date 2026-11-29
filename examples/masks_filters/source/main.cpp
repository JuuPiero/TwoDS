// TwoDS example: render textures, masks, filters.
// Top screen:
//  - a small scene (bunnies + a label + a stencil-masked circle inside) rendered every frame into a
//    RenderTexture and shown by two sprites (upright and rotated): the label must read normally
//  - generateTexture of a Graphics star (static snapshot sprite)
//  - masks: rectangle Graphics (scissor), circle Graphics (stencil, moving), sprite (alpha cut-out),
//    nested masks (circle inside a rectangle)
// Bottom screen: the same little scene with filters: none, AlphaFilter (group alpha: overlaps
// stay opaque inside the group), ColorMatrix greyscale / sepia / negative / hue / saturate,
// Blur 4 and 12, and a chain (blur + greyscale).
#include <3ds.h>
#include <cmath>
#include <two.h>

using namespace two;

static Container* makeScene(Texture* bunny, Texture* tile, bool label) {
    Container* c = new Container();
    Graphics* bg = c->addChild(new Graphics());
    bg->rect(0, 0, 90, 70).fill(0x203050);
    bg->circle(25, 25, 18).fill(0xFF4040);
    bg->circle(45, 30, 18).fill(0x40FF40, 0.8f);
    bg->circle(35, 45, 18).fill(0x4060FF, 0.8f);
    Sprite* b = c->addChild(new Sprite(bunny));
    b->position.set(58, 20);
    Sprite* t = c->addChild(new Sprite(tile));
    t->position.set(62, 2);
    t->scale.set(0.5f);
    if (label) {
        TextStyle s;
        s.fontFamily = "font8x8";
        s.fontSize = 8;
        BitmapText* l = c->addChild(new BitmapText("RT ok", s));
        l->position.set(4, 58);
    }
    return c;
}

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x303030;
    opt.bottomBackground = 0x202020;
    app.init(opt);

    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");
    Texture* bunny = Assets::load<Texture>("bunny.png");
    Texture* tile = Assets::load<Texture>("tile.png");

    // ---------------------------------------------------------------- render texture
    Container* rtScene = makeScene(bunny, tile, true);  // not in the stage: rendered into rt
    // a stencil mask inside the render texture
    Graphics* rtMask = rtScene->addChild(new Graphics());
    rtMask->circle(0, 0, 14).fill(0xFFFFFF);
    rtMask->position.set(78, 55);
    Container* masked = rtScene->addChild(new Container());
    Sprite* inside = masked->addChild(new Sprite(tile));
    inside->position.set(62, 39);
    masked->setMask(rtMask);
    RenderTexture* rt = RenderTexture::create(90, 70);
    Sprite* rtView = app.stage.addChild(new Sprite(rt));
    rtView->position.set(6, 6);
    Sprite* rtView2 = app.stage.addChild(new Sprite(rt));
    rtView2->anchor.set(0.5f);
    rtView2->position.set(150, 45);
    rtView2->scale.set(0.8f);

    // generateTexture: a snapshot of a Graphics
    Graphics* star = new Graphics();
    star->star(30, 30, 7, 28, 14).fill(0xFFD040).stroke(StrokeStyle(3, 0xA05000));
    RenderTexture* starTex = app.renderer.generateTexture(star);
    delete star;
    Sprite* starSprite = app.stage.addChild(new Sprite(starTex));
    starSprite->position.set(200, 10);
    TextStyle lbl;
    lbl.fontFamily = "font8x8";
    lbl.fontSize = 8;
    BitmapText* l1 = app.stage.addChild(new BitmapText("RenderTexture x2  generateTexture", lbl));
    l1->position.set(6, 80);

    // ---------------------------------------------------------------- masks
    // 1. rectangle -> scissor
    Container* m1 = app.stage.addChild(new Container());
    m1->position.set(6, 100);
    TilingSprite* ts1 = m1->addChild(new TilingSprite(tile, 120, 120));
    ts1->position.set(-20, -20);
    Graphics* r1 = m1->addChild(new Graphics());
    r1->rect(0, 0, 80, 60).fill(0xFFFFFF);
    m1->setMask(r1);
    // 2. moving circle -> stencil
    Container* m2 = app.stage.addChild(new Container());
    m2->position.set(100, 100);
    m2->addChild(new TilingSprite(tile, 90, 70));
    Graphics* c2 = m2->addChild(new Graphics());
    c2->circle(0, 0, 26).fill(0xFFFFFF);
    m2->setMask(c2);
    // 3. sprite mask (alpha cut-out): the bunny shape
    Container* m3 = app.stage.addChild(new Container());
    m3->position.set(200, 100);
    TilingSprite* ts3 = m3->addChild(new TilingSprite(tile, 80, 80));
    (void)ts3;
    Sprite* s3 = m3->addChild(new Sprite(sheet->get("bunny.png")));
    s3->scale.set(2);
    s3->position.set(14, 0);
    m3->setMask(s3);
    // 4. nested: circle mask inside a rectangle mask
    Container* outer = app.stage.addChild(new Container());
    outer->position.set(290, 100);
    Graphics* r4 = outer->addChild(new Graphics());
    r4->rect(0, 0, 100, 40).fill(0xFFFFFF);
    outer->setMask(r4);
    Container* inner = outer->addChild(new Container());
    TilingSprite* ts4 = inner->addChild(new TilingSprite(tile, 100, 80));
    (void)ts4;
    Graphics* c4 = inner->addChild(new Graphics());
    c4->circle(50, 40, 32).fill(0xFFFFFF);
    inner->setMask(c4);
    BitmapText* l2 = app.stage.addChild(new BitmapText("scissor     stencil     sprite      nested", lbl));
    l2->position.set(6, 186);

    // ---------------------------------------------------------------- filters (bottom)
    AlphaFilter alphaF(0.5f);
    ColorMatrixFilter grey, sepia, neg, hue, sat, greyChain;
    grey.greyscale(0.33f);
    sepia.sepia();
    neg.negative();
    hue.hue(120);
    sat.saturate(1);
    greyChain.blackAndWhite();
    BlurFilter blur4(4), blur12(12), blurChain(6);
    struct Cell {
        const char* name;
        std::vector<Filter*> filters;
    };
    Cell cells[10] = {{"none", {}},
                      {"alpha", {&alphaF}},
                      {"grey", {&grey}},
                      {"sepia", {&sepia}},
                      {"negative", {&neg}},
                      {"hue 120", {&hue}},
                      {"saturate", {&sat}},
                      {"blur 4", {&blur4}},
                      {"blur 12", {&blur12}},
                      {"blur+b&w", {&blurChain, &greyChain}}};
    for (int i = 0; i < 10; i++) {
        float x = 6 + (i % 5) * 63.0f, y = 6 + (i / 5) * 118.0f;
        Container* sc = app.bottom.addChild(makeScene(bunny, tile, false));
        sc->position.set(x, y);
        sc->scale.set(0.62f);
        sc->filters = cells[i].filters;
        BitmapText* l = app.bottom.addChild(new BitmapText(cells[i].name, lbl));
        l->position.set(x, y + 48);
    }

    float t = 0;
    int frame = 0;
    app.ticker.add([&](Ticker& tk) {
        t += tk.deltaTime / 60.0f;
        rtView2->rotation = std::sin(t) * 0.5f;
        rtScene->children[1]->rotation = t;  // the bunny spins inside the render texture
        rtMask->x = 70 + std::sin(t * 2) * 10;
        RenderOptions ro;
        ro.target = rt;
        ro.clearColor = 0x000000;
        ro.clearAlpha = 0;
        app.renderer.render(rtScene, ro);
        c2->position.set(45 + std::sin(t * 1.5f) * 25, 35 + std::cos(t * 1.1f) * 15);
        ts1->tilePosition.x = t * 10;
        if (++frame == 180) {
            const RenderStats& s = app.renderer.lastFrame;
            log("masks_filters: draws %u quads %u passes %u breaks other %u objects %u\n", s.drawCalls, s.quads, s.passes,
                s.breaksOther, s.objects);
        }
    }, UPDATE_PRIORITY::HIGH);
    app.run();
    delete rtScene;
    rt->destroy(true);
    starTex->destroy(true);
    return 0;
}

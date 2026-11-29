// TwoDS example: stereoscopic 3D layers + culling of a large scrolling world.
// The top screen is rendered once per eye (ApplicationOptions::stereo); Container::depth3D shifts
// a layer horizontally by +/- depth3D x 3D slider pixels per eye: the sky is behind the screen
// (negative), the world on it (0), the HUD and the coins in front (positive).
// The world is 3000 x 240 px with 1200 cullable sprites; the camera scrolls, and only the
// visible ones reach the batcher (renderer.lastFrame.culled counts the rest).
#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <two.h>

using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x80B0E0;
    opt.stereo = true;
    app.init(opt);
    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");

    // sky layer, behind the screen
    Container* sky = app.stage.addChild(new Container());
    sky->depth3D = -6;
    Graphics* clouds = sky->addChild(new Graphics());
    for (int i = 0; i < 8; i++) clouds->ellipse(30 + i * 55.0f, 30 + (i % 3) * 18.0f, 26, 10).fill(0xFFFFFF, 0.9f);

    // world (screen depth), scrolled by moving the container
    Container* world = app.stage.addChild(new Container());
    const float WORLD_W = 3000;
    uint32_t seed = 7;
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < 1200; i++) {
        static const char* names[3] = {"bunny.png", "gem.png", "panel.png"};
        Sprite* s = world->addChild(new Sprite(sheet->get(names[i % 3])));  // one atlas: one batch
        s->position.set(rnd() * WORLD_W, 40 + rnd() * 160);
        s->scale.set(0.6f + rnd() * 0.6f);
        s->cullable = true;
    }
    // coins in front of the screen, inside the world (a child layer with its own depth)
    Container* front = world->addChild(new Container());
    front->depth3D = 6;
    for (int i = 0; i < 60; i++) {
        AnimatedSprite* c = front->addChild(new AnimatedSprite(sheet->animation("coin")));
        c->animationSpeed = 0.15f;
        c->gotoAndPlay(i % 6);
        c->anchor.set(0.5f);
        c->scale.set(1.5f);
        c->position.set(i * 50.0f, 120 + std::sin(i * 0.7f) * 60);
        c->cullable = true;
    }

    // HUD, in front
    TextStyle st;
    st.fontFamily = "font8x8";
    st.fontSize = 8;
    Container* hud = app.stage.addChild(new Container());
    hud->depth3D = 10;
    Graphics* panel = hud->addChild(new Graphics());
    panel->roundRect(4, 4, 200, 34, 4).fill(0x000000, 0.6f);
    BitmapText* info = hud->addChild(new BitmapText("", st));
    info->position.set(10, 10);

    TextStyle bs = st;
    bs.fontSize = 8;
    BitmapText* help = app.bottom.addChild(new BitmapText(
        "Stereo layers (Container::depth3D):\n  sky -6, world 0, coins +6, HUD +10\nMove the 3D slider.\n\n"
        "Culling: 1260 cullable sprites in a\n3000 px world, only visible ones drawn.",
        bs));
    help->position.set(8, 8);

    float camX = 0;
    int frame = 0;
    app.ticker.add([&](Ticker& tk) {
        camX += 2 * tk.deltaTime;
        if (camX > WORLD_W - 400) camX = 0;
        world->x = -camX;
        const RenderStats& s = app.renderer.lastFrame;
        char b[160];
        snprintf(b, sizeof(b), "slider %.2f  camera %4.0f\ndrawn %u objs, culled %u\ndraws %u", app.device()->slider3D(), camX,
                 s.objects, s.culled, s.drawCalls);
        info->setText(b);
        if (++frame == 240) log("stereo: slider %.2f objects %u culled %u draws %u passes %u\n", app.device()->slider3D(),
                                s.objects, s.culled, s.drawCalls, s.passes);
    });
    app.run();
    return 0;
}

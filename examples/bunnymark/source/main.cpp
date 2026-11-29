// TwoDS example: bunnymark (the pixi.js classic) - batching stress test.
// Bunnies bounce under gravity. Two modes: Sprites in a Container (full scene graph: transforms,
// world ids, vertex caching) and a ParticleContainer (no scene graph per bunny). A scripted run
// measures several counts in both modes and logs FPS, CPU time per frame (update + render
// submission, before the vsync wait) and draw calls; afterwards: A / B add / remove 500 bunnies,
// Y switches the mode, touch adds bunnies at the touch point.
// Citra caveat: the emulator's timings are not those of a real 3DS (see README).
#include <3ds.h>
#include <cstdio>
#include <cstdlib>
#include <two.h>

using namespace two;

namespace {
struct Bunny {
    float x, y, vx, vy;
};
const float GRAVITY = 0.5f;
const float MAXX = 400, MAXY = 240;

uint32_t rng = 12345;
float frand() {
    rng = rng * 1664525u + 1013904223u;
    return (rng >> 8) / 16777216.0f;
}
}  // namespace

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x1099bb;
    opt.renderer.maxVertices = 65536;   // 16384 quads per stream buffer
    opt.renderer.maxIndices = 98304;
    app.init(opt);

    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");
    Texture* bunnyTex = sheet->get("bunny.png");
    const uint32_t tints[5] = {0xFFFFFF, 0xFFB0B0, 0xB0FFB0, 0xB0B0FF, 0xFFFFA0};

    Container* spriteLayer = app.stage.addChild(new Container());
    ParticleContainer* particleLayer = app.stage.addChild(new ParticleContainer(bunnyTex, 20000));
    std::vector<Bunny> bunnies;
    std::vector<Sprite*> sprites;
    bool particles = false;

    auto setCount = [&](size_t n) {
        while (bunnies.size() < n) {
            Bunny b{frand() * 50, frand() * 40, frand() * 10, frand() * 10 - 5};
            uint32_t tint = tints[bunnies.size() % 5];
            bunnies.push_back(b);
            Sprite* s = spriteLayer->addChild(new Sprite(bunnyTex));
            s->anchor.set(0.5f, 1);
            s->tint = tint;
            sprites.push_back(s);
            Particle p;
            p.anchorX = 0.5f;
            p.anchorY = 1;
            p.tint = tint;
            particleLayer->addParticle(p);
        }
        while (bunnies.size() > n) {
            bunnies.pop_back();
            delete sprites.back();  // detaches itself from the layer
            sprites.pop_back();
            particleLayer->particles.pop_back();
        }
    };
    auto setMode = [&](bool p) {
        particles = p;
        spriteLayer->visible = !p;
        particleLayer->visible = p;
    };

    // bottom screen: HUD + help
    PerfHud* hud = app.bottom.addChild(new PerfHud(&app, 500));
    hud->position.set(4, 4);
    TextStyle st;
    st.fontFamily = "font8x8";
    st.fontSize = 8;
    st.fill = 0xC0D0FF;
    BitmapText* help = app.bottom.addChild(
        new BitmapText("A/B: +/- 500 bunnies   Y: mode\ntouch: add bunnies\n\nscripted run results:", st));
    help->position.set(4, 64);
    BitmapText* results = app.bottom.addChild(new BitmapText("", st));
    results->position.set(4, 100);
    std::string resultText;

    // scripted measurement: (count, mode) phases, 60 frames to settle, 120 measured
    struct Phase {
        size_t count;
        bool particles;
    };
    const Phase phases[] = {{1000, false}, {2000, false}, {4000, false}, {8000, false},
                            {1000, true},  {2000, true},  {4000, true},  {8000, true}, {16000, true}};
    const int nPhases = sizeof(phases) / sizeof(phases[0]);
    int phase = 0, phaseFrame = 0;
    double phaseStart = 0;
    float cpuSum = 0;
    unsigned draws = 0;
    setCount(phases[0].count);
    setMode(phases[0].particles);

    app.ticker.add([&](Ticker& t) {
        // ---- simulation
        const size_t n = bunnies.size();
        for (size_t i = 0; i < n; i++) {
            Bunny& b = bunnies[i];
            b.x += b.vx;
            b.y += b.vy;
            b.vy += GRAVITY;
            if (b.x > MAXX) { b.vx *= -1; b.x = MAXX; }
            else if (b.x < 0) { b.vx *= -1; b.x = 0; }
            if (b.y > MAXY) {
                b.vy *= -0.85f;
                b.y = MAXY;
                if (frand() > 0.5f) b.vy -= frand() * 6;
            } else if (b.y < 0) {
                b.vy = 0;
                b.y = 0;
            }
        }
        if (particles) {
            Particle* p = particleLayer->particles.data();
            for (size_t i = 0; i < n; i++) { p[i].x = bunnies[i].x; p[i].y = bunnies[i].y; }
        } else {
            for (size_t i = 0; i < n; i++) { sprites[i]->x = bunnies[i].x; sprites[i]->y = bunnies[i].y; }
        }
        char extra[64];
        snprintf(extra, sizeof(extra), "bunnies %u (%s)", (unsigned)n, particles ? "particles" : "sprites");
        hud->extra = extra;

        // ---- scripted phases
        if (phase < nPhases) {
            phaseFrame++;
            if (phaseFrame == 60) {
                phaseStart = Ticker::now();
                cpuSum = 0;
            } else if (phaseFrame > 60) {
                cpuSum += app.frameCpuMs;
                draws = app.renderer.lastFrame.drawCalls;
            }
            if (phaseFrame == 180) {
                double secs = (Ticker::now() - phaseStart) / 1000.0;
                float fps = (float)(120 / secs), cpu = cpuSum / 120;
                log("bunnymark: %s %5u bunnies: %.1f FPS, cpu %.2f ms/frame, %u draws, %u quads\n",
                    particles ? "particles" : "sprites  ", (unsigned)n, fps, cpu, draws, app.renderer.lastFrame.quads);
                char line[96];
                snprintf(line, sizeof(line), "%c %5u: %4.1f fps %5.2f ms %u dc\n", particles ? 'P' : 'S', (unsigned)n, fps, cpu,
                         draws);
                resultText += line;
                results->setText(resultText);
                phase++;
                phaseFrame = 0;
                if (phase < nPhases) {
                    setCount(phases[phase].count);
                    setMode(phases[phase].particles);
                } else {
                    log("bunnymark: scripted run done\n");
                }
            }
            return;
        }
        // ---- interactive
        if (app.input.justPressed(Key::A)) setCount(bunnies.size() + 500);
        if (app.input.justPressed(Key::B)) setCount(bunnies.size() > 500 ? bunnies.size() - 500 : 0);
        if (app.input.justPressed(Key::Y)) setMode(!particles);
        if (app.input.touching) setCount(bunnies.size() + 20);
        (void)t;
    });
    app.run();
    return 0;
}

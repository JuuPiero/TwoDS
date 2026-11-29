// No per-frame heap allocation on the retained path: a scene with moving sprites, graphics,
// particles, nine-slice / tiling sprites, zIndex sorting, culling, masks and filters is rendered
// for a few frames to warm up, then the next frames must not call operator new.
#include <cstdlib>
#include <new>
#include "recording_device.h"
#include "test.h"

static long g_allocs = 0;
static bool g_counting = false;

void* operator new(size_t n) {
    if (g_counting) g_allocs++;
    void* p = std::malloc(n ? n : 1);
    if (!p) std::abort();
    return p;
}
void* operator new[](size_t n) {
    if (g_counting) g_allocs++;
    void* p = std::malloc(n ? n : 1);
    if (!p) std::abort();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
void operator delete[](void* p, size_t) noexcept { std::free(p); }

using namespace two;

namespace {
// a device that only counts (the recording device copies every draw)
class CountingDevice : public RecordingDevice {
public:
    unsigned drawsSeen = 0;
    void draw(const DrawState&, uint32_t, uint32_t, uint32_t, uint32_t) override { drawsSeen++; }
    void beginTarget(const RenderTargetDesc&) override {}
    void clear(bool, uint32_t, float, bool) override {}
    void setScissor(const Rectangle*) override {}
    void setStencil(StencilMode, uint8_t) override {}
};
}  // namespace

TEST(no_allocations_per_frame) {
    CountingDevice dev;
    Renderer r;
    r.init(&dev);
    TextureSource* s = makeSource(64, 64);
    Texture t(s), f(s, Rectangle(0, 0, 16, 16));
    Container stage;
    stage.sortableChildren = true;
    std::vector<Sprite*> sprites;
    for (int i = 0; i < 200; i++) {
        Sprite* sp = stage.addChild(new Sprite(i & 1 ? &t : &f));
        sp->cullable = true;
        sprites.push_back(sp);
    }
    Graphics* g = stage.addChild(new Graphics());
    g->rect(0, 0, 50, 50).fill(0xFF0000).circle(10, 10, 5).stroke(StrokeStyle(2, 0xFFFFFF));
    ParticleContainer* pc = stage.addChild(new ParticleContainer(&f, 100));
    for (int i = 0; i < 100; i++) pc->addParticle(Particle());
    stage.addChild(new NineSliceSprite(&t, 4, 4, 4, 4));
    stage.addChild(new TilingSprite(&f, 100, 40));
    TextStyle ts;
    ts.fontFamily = "font8x8";
    stage.addChild(new BitmapText("static text", ts));
    Container* masked = stage.addChild(new Container());
    Graphics* m = stage.addChild(new Graphics());
    m->circle(20, 20, 20).fill(0xFFFFFF);
    masked->setMask(m);
    masked->addChild(new Sprite(&t));
    Container* scissored = stage.addChild(new Container());
    Graphics* rm = scissored->addChild(new Graphics());
    rm->rect(0, 0, 30, 30).fill(0xFFFFFF);
    scissored->setMask(rm);
    scissored->addChild(new Sprite(&t));
    Container* filtered = stage.addChild(new Container());
    filtered->addChild(new Sprite(&t));
    ColorMatrixFilter cm;
    cm.sepia();
    BlurFilter blur(4);
    filtered->filters.push_back(&cm);
    filtered->filters.push_back(&blur);

    auto frame = [&](int k) {
        for (size_t i = 0; i < sprites.size(); i++) {
            sprites[i]->x = (float)((i * 7 + k * 3) % 420) - 10;
            sprites[i]->y = (float)((i * 13 + k) % 240);
            sprites[i]->rotation = k * 0.01f;
            sprites[i]->zIndex = (int)((i + k) % 7);  // re-sorted every frame
        }
        for (auto& p : pc->particles) p.x += 1;
        masked->x = (float)(k % 50);
        filtered->y = (float)(k % 20);
        r.beginFrame();
        r.render(&stage);
        r.endFrame();
    };
    for (int k = 0; k < 5; k++) frame(k);  // warm-up: pools, vectors, lazily built programs
    g_allocs = 0;
    g_counting = true;
    for (int k = 5; k < 25; k++) frame(k);
    g_counting = false;
    if (g_allocs) std::printf("  %ld allocations in 20 frames\n", g_allocs);
    CHECK_EQ(g_allocs, 0);
    CHECK(r.lastFrame.drawCalls > 5);
    CHECK(r.lastFrame.passes >= 3);  // screen + filter textures
    stage.destroyChildren();
    delete s;
    setCurrentDevice(nullptr);
}

// Host micro-benchmark of the retained path (not a test): ns per object for moving sprites,
// static sprites and particles through the Renderer with a device that only counts draws.
//   make -C tests bench
#include <chrono>
#include <cstdio>
#include <vector>
#include "../recording_device.h"

using namespace two;

namespace {
class NullDevice : public RecordingDevice {
public:
    void draw(const DrawState&, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void beginTarget(const RenderTargetDesc&) override {}
    void clear(bool, uint32_t, float, bool) override {}
    void setScissor(const Rectangle*) override {}
    void setStencil(StencilMode, uint8_t) override {}
};

double nowNs() {
    using namespace std::chrono;
    return (double)duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}
}  // namespace

int main() {
    NullDevice dev;
    Renderer r;
    r.init(&dev);
    TextureSource* s = makeSource(64, 64);
    Texture t(s, Rectangle(0, 0, 26, 37));
    const int N = 10000, FRAMES = 200;

    Container stage;
    std::vector<Sprite*> sprites;
    for (int i = 0; i < N; i++) {
        Sprite* sp = stage.addChild(new Sprite(&t));
        sp->anchor.set(0.5f, 1);
        sprites.push_back(sp);
    }
    auto run = [&](const char* name, bool move) {
        double best = 1e30;
        for (int rep = 0; rep < 3; rep++) {
            double t0 = nowNs();
            for (int f = 0; f < FRAMES; f++) {
                if (move)
                    for (int i = 0; i < N; i++) {
                        sprites[i]->x = (float)((i * 7 + f) % 400);
                        sprites[i]->y = (float)((i * 13 + f) % 240);
                    }
                r.beginFrame();
                r.render(&stage);
                r.endFrame();
            }
            double ns = (nowNs() - t0) / FRAMES / N;
            if (ns < best) best = ns;
        }
        std::printf("%-22s %7.1f ns / object\n", name, best);
    };
    run("sprites moving", true);
    run("sprites static", false);
    stage.destroyChildren();

    ParticleContainer* pc = stage.addChild(new ParticleContainer(&t, N));
    for (int i = 0; i < N; i++) {
        Particle p;
        p.anchorX = 0.5f;
        p.anchorY = 1;
        pc->addParticle(p);
    }
    double best = 1e30;
    for (int rep = 0; rep < 3; rep++) {
        double t0 = nowNs();
        for (int f = 0; f < FRAMES; f++) {
            for (int i = 0; i < N; i++) {
                pc->particles[i].x = (float)((i * 7 + f) % 400);
                pc->particles[i].y = (float)((i * 13 + f) % 240);
            }
            r.beginFrame();
            r.render(&stage);
            r.endFrame();
        }
        double ns = (nowNs() - t0) / FRAMES / N;
        if (ns < best) best = ns;
    }
    std::printf("%-22s %7.1f ns / object\n", "particles moving", best);
    stage.destroyChildren();
    delete s;
    setCurrentDevice(nullptr);
    return 0;
}

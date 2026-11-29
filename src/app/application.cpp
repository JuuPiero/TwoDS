// TwoDS - Application (3DS: Opengl3DS context, romfs, the frame loop).
#include "two/application.h"
#include <3ds.h>
#include <gl3ds.h>
#include "../gl/gl_device.h"
#include "two/assets.h"
#include "two/platform.h"

namespace two {

static EventSystem* g_events = nullptr;
static void forgetContainer(Container* c) {
    if (g_events) g_events->forget(c);
}

Application::Application() {}

Application::~Application() {
    if (!initialized_) return;
    g_onContainerDestroyed = nullptr;
    g_events = nullptr;
    ticker.removeAll();
    stage.destroyChildren();
    bottom.destroyChildren();
    Assets::unloadAll();
    renderer.releaseResources();
    delete device_;
    setCurrentDevice(nullptr);
    romfsExit();
    gl3dsExit();
}

bool Application::init(const ApplicationOptions& o) {
    if (initialized_) return true;
    options = o;
    gl3dsConfig cfg = {0, 0, 0};
    if (o.stereo) cfg.flags |= GL3DS_INIT_STEREO;
    if (o.antialias) cfg.flags |= GL3DS_INIT_ANTIALIAS;
    if (!o.bottomScreen) cfg.flags |= GL3DS_INIT_NO_BOTTOM;
    // TwoDS streams its vertices through its own buffers: a small Opengl3DS ring is enough.
    // vsync stays on: the stream double-buffering relies on frames being synchronized.
    cfg.vertexRingSize = 128 * 1024;
    if (!gl3dsInitEx(&cfg)) return false;
    romfsInit();
    device_ = createGLDevice(o.renderer);
    renderer.init(device_, o.renderer);
    events.setRoot(&bottom);
    g_events = &events;
    g_onContainerDestroyed = forgetContainer;
    ticker.start();
    Ticker::shared().start();
    renderId_ = ticker.add([this](Ticker&) { render(); }, UPDATE_PRIORITY::LOW);
    initialized_ = true;
    running_ = true;
    return true;
}

void Application::render() {
    renderer.beginFrame();
    RenderOptions ro;
    ro.clear = options.clearBeforeRender;
    ro.clearColor = options.background;
    float slider = options.stereo ? device_->slider3D() : 0;
    if (slider > 0) {
        renderer.stereoSlider = slider;
        ro.eye = 0;
        renderer.render(&stage, ro);
        ro.eye = 1;
        renderer.render(&stage, ro);
        renderer.stereoSlider = 0;
    } else {
        renderer.render(&stage, ro);
    }
    if (options.bottomScreen) {
        RenderOptions rb;
        rb.screen = 1;
        rb.clear = options.clearBeforeRender;
        rb.clearColor = options.bottomBackground;
        renderer.render(&bottom, rb);
    }
}

bool Application::step() {
    if (!aptMainLoop()) return false;
    hidScanInput();
    input.poll();
    if (inputHook) inputHook(input);
    if (options.quitOnStart && input.justPressed(Key::Start)) return false;
    double t0 = nowMs();
    events.update(input.touching, input.touch.x, input.touch.y, t0);
    if (&Ticker::shared() != &ticker) Ticker::shared().update(t0);
    ticker.update(t0);
    double t1 = nowMs();
    renderer.endFrame();  // submits and presents
    // CPU work = update + render submission, minus the wait for the previous frame / vblank
    // (Opengl3DS starts a frame lazily at its first draw and waits there)
    frameCpuMs = (float)(t1 - t0) - device_->lastFrameWaitMs();
    if (frameCpuMs < 0) frameCpuMs = 0;
    return running_;
}

void Application::run() {
    running_ = true;
    while (step()) {
    }
}

}  // namespace two

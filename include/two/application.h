// TwoDS - Application (pixi.js Application): two screens, a stage per screen, a ticker, touch
// events on the bottom screen, the frame loop.
//
//   two::Application app;
//   app.init({.background = 0x1099bb});
//   auto* bunny = app.stage.addChild(two::Sprite::from("bunny.png"));
//   app.ticker.add([&](two::Ticker& t) { bunny->rotation += 0.1f * t.deltaTime; });
//   app.run();
#pragma once
#include "container.h"
#include "event_system.h"
#include "input.h"
#include "renderer.h"
#include "ticker.h"

namespace two {

struct ApplicationOptions {
    uint32_t background = 0x1099bb;
    uint32_t bottomBackground = 0x000000;
    bool bottomScreen = true;   // false: leave the bottom screen to a libctru console
    bool stereo = false;        // top screen 3D (Container::depth3D layers)
    bool antialias = false;     // 2x2 supersampling of the top screen
    bool vsync = true;
    bool clearBeforeRender = true;
    RendererOptions renderer;
    bool quitOnStart = true;    // START ends run()
};

class Application {
public:
    Container stage;    // top screen (400 x 240)
    Container bottom;   // bottom screen (320 x 240), receives touch events
    Renderer renderer;
    Ticker ticker;
    EventSystem events;
    Input input;
    Rectangle screen{0, 0, 400, 240};
    Rectangle bottomScreen{0, 0, 320, 240};
    ApplicationOptions options;
    // time spent in the last frame before presenting (update + render submission), ms
    float frameCpuMs = 0;
    // called after the hardware input is read, before events: replays, tests, remapping
    std::function<void(Input&)> inputHook;

    Application();
    ~Application();
    bool init(const ApplicationOptions& o = {});
    void run();     // until stop(), START (quitOnStart) or the system asks to quit
    void stop() { running_ = false; }
    // one frame: input, events, ticker (callbacks + render), present
    bool step();
    void render();  // both screens (registered on the ticker at UPDATE_PRIORITY::LOW)
    Device* device() const { return device_; }

private:
    Device* device_ = nullptr;
    bool running_ = false;
    bool initialized_ = false;
    uint32_t renderId_ = 0;
};

}  // namespace two

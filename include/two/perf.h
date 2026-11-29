// TwoDS - PerfHud: FPS, frame CPU time, draw calls, quads, vertices, batch breaks, in the
// built-in 8x8 font over a translucent panel.
#pragma once
#include "container.h"

namespace two {

class Application;
class BitmapText;
class Graphics;

class PerfHud : public Container {
public:
    explicit PerfHud(Application* app, float updateIntervalMs = 500);
    ~PerfHud() override;
    // extra line appended to the panel (e.g. "bunnies: 4000")
    std::string extra;
    // averaged values of the last interval
    float fps = 0, cpuMs = 0;
    unsigned drawCalls = 0, quads = 0, vertices = 0, objects = 0;
    void refresh();

private:
    Application* app_;
    BitmapText* text_;
    Graphics* panel_;
    uint32_t tickerId_ = 0;
    double windowStart_ = -1;
    int frames_ = 0;
    float cpuSum_ = 0;
    float interval_;
};

}  // namespace two

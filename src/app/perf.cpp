// TwoDS - PerfHud.
#include "two/perf.h"
#include <cstdio>
#include "two/application.h"
#include "two/graphics.h"
#include "two/text.h"

namespace two {

PerfHud::PerfHud(Application* app, float intervalMs) : app_(app), interval_(intervalMs) {
    panel_ = addChild(new Graphics());
    TextStyle st;
    st.fontFamily = "font8x8";
    st.fontSize = 8;
    st.fill = 0xFFFFFF;
    text_ = addChild(new BitmapText("", st));
    text_->x = 3;
    text_->y = 3;
    tickerId_ = app_->ticker.add([this](Ticker&) {
        double now = Ticker::now();
        if (windowStart_ < 0) windowStart_ = now;
        frames_++;
        cpuSum_ += app_->frameCpuMs;
        const RenderStats& s = app_->renderer.lastFrame;
        drawCalls = s.drawCalls;
        quads = s.quads;
        vertices = s.vertices;
        objects = s.objects;
        if (now - windowStart_ >= interval_) {
            fps = (float)(frames_ * 1000.0 / (now - windowStart_));
            cpuMs = cpuSum_ / frames_;
            frames_ = 0;
            cpuSum_ = 0;
            windowStart_ = now;
            refresh();
        }
    }, UPDATE_PRIORITY::UTILITY);
    refresh();
}

PerfHud::~PerfHud() {
    if (tickerId_) app_->ticker.remove(tickerId_);
}

void PerfHud::refresh() {
    char buf[256];
    snprintf(buf, sizeof(buf), "FPS %.1f  CPU %.2fms\ndraws %u  quads %u\nverts %u  objs %u%s%s", fps, cpuMs, drawCalls,
             quads, vertices, objects, extra.empty() ? "" : "\n", extra.c_str());
    text_->setText(buf);
    float w = text_->width() + 6, h = text_->height() + 6;
    panel_->clear();
    panel_->rect(0, 0, w, h).fill(0x000000, 0.6f);
}

}  // namespace two

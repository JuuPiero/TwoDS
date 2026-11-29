// TwoDS - EventSystem (pixi.js v8 EventSystem + EventBoundary): touch screen -> federated pointer
// events on the bottom-screen stage. Hit testing follows pixi.js: eventMode, interactiveChildren,
// hitArea, masks, children before parents (top-most first), passive children of an interactive
// parent make the parent the target.
#pragma once
#include <vector>
#include "container.h"
#include "events.h"

namespace two {

class EventSystem {
public:
    Container* root = nullptr;  // usually app.bottom
    bool enabled = true;
    Point pointer{0, 0};
    bool pointerDown = false;
    float moveThreshold = 0.5f;  // pixels before a pointermove is sent

    void setRoot(Container* r) { root = r; }
    // One frame of touch input (screen pixels). Emits pointerdown / pointermove / pointerup /
    // pointerupoutside / pointertap (+ tap, click) / pointerover / pointerout / pointerenter /
    // pointerleave / globalpointermove.
    void update(bool touching, float x, float y, double timeMs);
    // Deepest interactive container at (x, y), or null.
    Container* hitTest(float x, float y);
    // forget references to a container being deleted
    void forget(Container* c);

private:
    struct Hit {
        bool hit;
        Container* target;
    };
    Hit hitTestRecursive(Container* c, bool inheritedInteractive, float x, float y);
    void buildPath(Container* target, std::vector<Container*>& path);
    void dispatch(Container* target, uint32_t type, const char* name, bool bubbles);
    void dispatchOverOut(Container* newOver);
    void dispatchGlobalMove(Container* c);
    FederatedPointerEvent event_;
    std::vector<Container*> path_, overPath_, downPath_, scratch_;
    Container* over_ = nullptr;
    Container* down_ = nullptr;
    bool wasTouching_ = false;
    double now_ = 0;
    double lastTapTime_ = -1000;
    int tapCount_ = 0;
};

}  // namespace two

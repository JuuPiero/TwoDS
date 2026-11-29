// TwoDS - EventSystem.
#include "two/event_system.h"
#include <cmath>

namespace two {

static const uint32_t T_DOWN = eventType("pointerdown");
static const uint32_t T_UP = eventType("pointerup");
static const uint32_t T_UPOUTSIDE = eventType("pointerupoutside");
static const uint32_t T_MOVE = eventType("pointermove");
static const uint32_t T_GLOBALMOVE = eventType("globalpointermove");
static const uint32_t T_TAP = eventType("pointertap");
static const uint32_t T_TAP2 = eventType("tap");
static const uint32_t T_CLICK = eventType("click");
static const uint32_t T_OVER = eventType("pointerover");
static const uint32_t T_OUT = eventType("pointerout");
static const uint32_t T_ENTER = eventType("pointerenter");
static const uint32_t T_LEAVE = eventType("pointerleave");

EventSystem::Hit EventSystem::hitTestRecursive(Container* c, bool inherited, float x, float y) {
    if (!c->visible || !c->renderable || c->eventMode == EventMode::None || c->_isMaskObject()) return {false, nullptr};
    if (c->eventMode == EventMode::Passive && !c->interactiveChildren) return {false, nullptr};
    // prune by hit area / mask
    Point local{0, 0};
    bool haveLocal = false;
    if (c->hitArea()) {
        local = c->toLocal(Point(x, y));
        haveLocal = true;
        if (!c->hitArea()->contains(local.x, local.y)) return {false, nullptr};
    }
    if (Container* m = c->mask()) {
        Point ml = m->toLocal(Point(x, y));
        bool inside = m->hitArea() ? m->hitArea()->contains(ml.x, ml.y) : m->_containsOwn(ml.x, ml.y);
        if (!inside) {
            // masks with children: test them too
            bool any = false;
            for (Container* ch : m->children) {
                Point cl = ch->toLocal(Point(x, y));
                if (ch->_containsOwn(cl.x, cl.y)) { any = true; break; }
            }
            if (!any) return {false, nullptr};
        }
    }
    bool interactive = c->isInteractive();
    bool modeInteractive = inherited || interactive;
    if (c->interactiveChildren && !c->children.empty()) {
        for (int i = (int)c->children.size() - 1; i >= 0; i--) {
            Container* ch = c->children[i];
            Hit h = hitTestRecursive(ch, modeInteractive, x, y);
            if (h.hit) {
                if (h.target) return h;
                if (interactive) return {true, c};
                return h;  // hit a passive child of an interactive ancestor: the ancestor decides
            }
        }
    }
    if (modeInteractive) {
        if (!haveLocal) local = c->toLocal(Point(x, y));
        bool inside = c->hitArea() ? true : c->_containsOwn(local.x, local.y);
        if (inside) return {true, interactive ? c : nullptr};
    }
    return {false, nullptr};
}

Container* EventSystem::hitTest(float x, float y) {
    if (!root) return nullptr;
    Hit h = hitTestRecursive(root, false, x, y);
    return h.hit ? h.target : nullptr;
}

void EventSystem::buildPath(Container* target, std::vector<Container*>& path) {
    path.clear();
    for (Container* c = target; c; c = c->parent) path.push_back(c);
}

void EventSystem::dispatch(Container* target, uint32_t type, const char* name, bool bubbles) {
    if (!target) return;
    buildPath(target, scratch_);
    FederatedPointerEvent& e = event_;
    e.type = type;
    e.typeName = name;
    e.target = target;
    e.propagationStopped = e.propagationImmediatelyStopped = e.defaultPrevented = false;
    e.bubbles = bubbles;
    e.timeStamp = now_;
    e.global = pointer;
    e.screen = pointer;
    // the path is copied: listeners may reparent / delete containers
    std::vector<Container*> path = scratch_;
    for (size_t i = 0; i < path.size(); i++) {
        Container* c = path[i];
        e.currentTarget = c;
        e.eventPhase = i == 0 ? 2 : 3;
        c->emit(e);
        if (!bubbles || e.propagationStopped) break;
    }
}

void EventSystem::dispatchOverOut(Container* newOver) {
    if (newOver == over_) return;
    // out / leave on the old target chain (leave: every ancestor not shared with the new chain)
    buildPath(newOver, path_);
    if (over_) {
        dispatch(over_, T_OUT, "pointerout", true);
        for (Container* c : overPath_) {
            bool shared = false;
            for (Container* n : path_)
                if (n == c) { shared = true; break; }
            if (shared) break;
            FederatedPointerEvent& e = event_;
            e.type = T_LEAVE;
            e.typeName = "pointerleave";
            e.target = over_;
            e.currentTarget = c;
            e.bubbles = false;
            e.propagationStopped = e.propagationImmediatelyStopped = false;
            c->emit(e);
        }
    }
    if (newOver) {
        dispatch(newOver, T_OVER, "pointerover", true);
        for (Container* c : path_) {
            bool shared = false;
            for (Container* o : overPath_)
                if (o == c) { shared = true; break; }
            if (shared) break;
            FederatedPointerEvent& e = event_;
            e.type = T_ENTER;
            e.typeName = "pointerenter";
            e.target = newOver;
            e.currentTarget = c;
            e.bubbles = false;
            e.propagationStopped = e.propagationImmediatelyStopped = false;
            c->emit(e);
        }
    }
    over_ = newOver;
    overPath_ = path_;
}

void EventSystem::dispatchGlobalMove(Container* c) {
    if (!c->visible || c->eventMode == EventMode::None) return;
    if (c->isInteractive() && c->hasListener(T_GLOBALMOVE)) {
        FederatedPointerEvent& e = event_;
        e.type = T_GLOBALMOVE;
        e.typeName = "globalpointermove";
        e.target = c;
        e.currentTarget = c;
        e.bubbles = false;
        e.propagationStopped = e.propagationImmediatelyStopped = false;
        c->emit(e);
    }
    if (c->interactiveChildren)
        for (size_t i = 0; i < c->children.size(); i++) dispatchGlobalMove(c->children[i]);
}

void EventSystem::update(bool touching, float x, float y, double timeMs) {
    now_ = timeMs;
    if (!enabled || !root) {
        wasTouching_ = touching;
        return;
    }
    Point prev = pointer;
    if (touching) pointer = Point(x, y);
    event_.movement = Point(pointer.x - prev.x, pointer.y - prev.y);
    event_.pointerType = "touch";
    event_.pointerId = 1;
    if (touching && !wasTouching_) {
        // press
        pointerDown = true;
        event_.buttons = 1;
        event_.button = 0;
        event_.pressure = 0.5f;
        Container* t = hitTest(pointer.x, pointer.y);
        dispatchOverOut(t);
        dispatch(t, T_DOWN, "pointerdown", true);
        down_ = t;
        buildPath(t, downPath_);
    } else if (touching && wasTouching_) {
        if (std::fabs(event_.movement.x) >= moveThreshold || std::fabs(event_.movement.y) >= moveThreshold) {
            Container* t = hitTest(pointer.x, pointer.y);
            dispatchOverOut(t);
            dispatch(t, T_MOVE, "pointermove", true);
            dispatchGlobalMove(root);
        }
    } else if (!touching && wasTouching_) {
        // release at the last touched position
        pointerDown = false;
        event_.buttons = 0;
        event_.pressure = 0;
        Container* t = hitTest(pointer.x, pointer.y);
        dispatch(t, T_UP, "pointerup", true);
        // tap: released over the pressed target or one of its descendants' ancestors (pixi.js:
        // the click goes to the deepest common ancestor of the down and up targets)
        Container* clickTarget = nullptr;
        if (down_ && t) {
            buildPath(t, path_);
            for (Container* d : downPath_) {
                for (Container* u : path_)
                    if (u == d) { clickTarget = d; break; }
                if (clickTarget) break;
            }
        }
        if (clickTarget) {
            if (timeMs - lastTapTime_ < 400) tapCount_++;
            else tapCount_ = 1;
            lastTapTime_ = timeMs;
            event_.detail = tapCount_;
            dispatch(clickTarget, T_TAP, "pointertap", true);
            dispatch(clickTarget, T_TAP2, "tap", true);
            dispatch(clickTarget, T_CLICK, "click", true);
        }
        if (down_ && (!clickTarget || clickTarget != down_)) {
            // released outside the pressed target
            bool inside = false;
            for (Container* u : path_)
                if (u == down_) inside = true;
            if (!inside) dispatch(down_, T_UPOUTSIDE, "pointerupoutside", true);
        }
        down_ = nullptr;
        downPath_.clear();
        // a finger leaving the screen leaves every target
        dispatchOverOut(nullptr);
    }
    wasTouching_ = touching;
}

void EventSystem::forget(Container* c) {
    if (over_ == c) over_ = nullptr;
    if (down_ == c) down_ = nullptr;
    for (auto* v : {&overPath_, &downPath_, &path_})
        for (size_t i = 0; i < v->size(); i++)
            if ((*v)[i] == c) {
                v->resize(i);
                break;
            }
}

}  // namespace two

// TwoDS - events: EventEmitter (Container base), federated events (pixi.js v8 events).
#pragma once
#include <cstdint>
#include <functional>
#include <type_traits>
#include <vector>
#include "math.h"

namespace two {

class Container;

// Interned event type: FNV-1a of the name.
constexpr uint32_t eventType(const char* s, uint32_t h = 2166136261u) {
    return *s ? eventType(s + 1, (h ^ (uint8_t)*s) * 16777619u) : h;
}

// pixi.js eventMode
enum class EventMode : uint8_t {
    None,     // ignores events, children too
    Passive,  // not a target itself, children may be (default)
    Auto,     // hit-tested only when the parent is interactive
    Static,   // emits events, hit-tested
    Dynamic,  // static + receives synthetic moves from the ticker (pointer kept still)
};

class Event {
public:
    uint32_t type = 0;
    const char* typeName = "";
    Container* target = nullptr;
    Container* currentTarget = nullptr;
    double timeStamp = 0;
    bool propagationStopped = false;
    bool propagationImmediatelyStopped = false;
    bool defaultPrevented = false;
    bool bubbles = true;
    int eventPhase = 0;  // 1 capture, 2 at target, 3 bubbling
    virtual ~Event() {}
    void stopPropagation() { propagationStopped = true; }
    void stopImmediatePropagation() { propagationStopped = propagationImmediatelyStopped = true; }
    void preventDefault() { defaultPrevented = true; }
};

class FederatedPointerEvent : public Event {
public:
    Point global{0, 0};   // position on the (bottom) screen, pixels
    Point screen{0, 0};
    Point movement{0, 0};
    int pointerId = 1;
    const char* pointerType = "touch";
    int button = 0;
    int buttons = 0;
    float pressure = 0;
    int detail = 0;       // click / tap count
    bool isPrimary = true;
    float x() const { return global.x; }
    float y() const { return global.y; }
    // position in the local space of c
    Point getLocalPosition(Container* c) const;
};

using EventCallback = std::function<void(Event&)>;

class EventEmitter {
public:
    EventEmitter() = default;
    virtual ~EventEmitter();
    EventEmitter(const EventEmitter&) = delete;
    EventEmitter& operator=(const EventEmitter&) = delete;

    // Returns a listener id usable with off(id). The callback takes Event& or, for pointer
    // events, FederatedPointerEvent& (or nothing).
    template <class F>
    uint32_t on(const char* type, F&& f) { return addListener(type, wrap(static_cast<F&&>(f)), false); }
    template <class F>
    uint32_t once(const char* type, F&& f) { return addListener(type, wrap(static_cast<F&&>(f)), true); }
    uint32_t addListener(const char* type, EventCallback fn, bool once);
    void off(uint32_t listenerId);
    void off(const char* type);  // every listener of that type
    void removeAllListeners();
    bool hasListener(uint32_t type) const;
    size_t listenerCount(uint32_t type) const;
    // Calls the listeners of e.type with e.currentTarget already set. Returns true if any ran.
    bool emit(Event& e);
    bool emit(const char* type);  // a plain Event (lifecycle notifications)
    virtual Container* _asContainer() { return nullptr; }

private:
    template <class F>
    static EventCallback wrap(F&& f) {
        if constexpr (std::is_invocable_v<F&, Event&>) {
            return EventCallback(static_cast<F&&>(f));
        } else if constexpr (std::is_invocable_v<F&, FederatedPointerEvent&>) {
            return [g = static_cast<F&&>(f)](Event& e) mutable { g(static_cast<FederatedPointerEvent&>(e)); };
        } else {
            return [g = static_cast<F&&>(f)](Event&) mutable { g(); };
        }
    }
    struct Listener {
        uint32_t type;
        uint32_t id;
        bool once;
        EventCallback fn;
    };
    std::vector<Listener>* listeners_ = nullptr;
    uint32_t emitting_ = 0;
};

}  // namespace two

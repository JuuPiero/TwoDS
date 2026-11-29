// TwoDS - EventEmitter.
#include "two/events.h"
#include "two/container.h"

namespace two {

static uint32_t g_listenerIds = 1;

EventEmitter::~EventEmitter() { delete listeners_; }

uint32_t EventEmitter::addListener(const char* type, EventCallback fn, bool once) {
    if (!listeners_) listeners_ = new std::vector<Listener>();
    uint32_t id = g_listenerIds++;
    listeners_->push_back(Listener{eventType(type), id, once, static_cast<EventCallback&&>(fn)});
    return id;
}

void EventEmitter::off(uint32_t listenerId) {
    if (!listeners_) return;
    for (auto& l : *listeners_)
        if (l.id == listenerId) l.type = 0;  // compacted after emit / below
    if (!emitting_) {
        auto& v = *listeners_;
        size_t w = 0;
        for (size_t i = 0; i < v.size(); i++)
            if (v[i].type) {
                if (w != i) v[w] = static_cast<Listener&&>(v[i]);
                w++;
            }
        v.resize(w);
    }
}

void EventEmitter::off(const char* type) {
    if (!listeners_) return;
    uint32_t t = eventType(type);
    for (auto& l : *listeners_)
        if (l.type == t) off(l.id);
}

void EventEmitter::removeAllListeners() {
    if (!listeners_) return;
    if (emitting_) {
        for (auto& l : *listeners_) l.type = 0;
    } else {
        listeners_->clear();
    }
}

bool EventEmitter::hasListener(uint32_t type) const {
    if (!listeners_) return false;
    for (auto& l : *listeners_)
        if (l.type == type) return true;
    return false;
}

size_t EventEmitter::listenerCount(uint32_t type) const {
    size_t n = 0;
    if (listeners_)
        for (auto& l : *listeners_) n += l.type == type;
    return n;
}

bool EventEmitter::emit(Event& e) {
    if (!listeners_) return false;
    bool any = false;
    emitting_++;
    // listeners added during the emit are not called (index bound taken first)
    size_t n = listeners_->size();
    for (size_t i = 0; i < n && i < listeners_->size(); i++) {
        Listener& l = (*listeners_)[i];
        if (l.type != e.type) continue;
        any = true;
        uint32_t id = l.id;
        bool once = l.once;
        EventCallback fn = l.fn;  // the vector may grow while it runs
        if (once) (*listeners_)[i].type = 0;
        fn(e);
        (void)id;
        if (e.propagationImmediatelyStopped) break;
    }
    emitting_--;
    if (!emitting_) {
        auto& v = *listeners_;
        size_t w = 0;
        for (size_t i = 0; i < v.size(); i++)
            if (v[i].type) {
                if (w != i) v[w] = static_cast<Listener&&>(v[i]);
                w++;
            }
        v.resize(w);
    }
    return any;
}

bool EventEmitter::emit(const char* type) {
    Event e;
    e.type = eventType(type);
    e.typeName = type;
    e.target = e.currentTarget = _asContainer();
    return emit(e);
}

Point FederatedPointerEvent::getLocalPosition(Container* c) const { return c ? c->toLocal(global) : global; }

}  // namespace two

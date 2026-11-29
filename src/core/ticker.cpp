// TwoDS - Ticker.
#include "two/ticker.h"
#include <algorithm>
#include "two/platform.h"

namespace two {

uint32_t Ticker::add(Callback fn, int priority) {
    Entry e{nextId_++, priority, false, false, static_cast<Callback&&>(fn)};
    if (updating_) {
        // no insertion while callbacks run (the vector must not move under them)
        pending_.push_back(static_cast<Entry&&>(e));
        return nextId_ - 1;
    }
    // keep entries sorted by priority (descending), stable for equal priorities
    auto it = entries_.begin();
    while (it != entries_.end() && it->priority >= priority) ++it;
    entries_.insert(it, static_cast<Entry&&>(e));
    return nextId_ - 1;
}

uint32_t Ticker::addOnce(Callback fn, int priority) {
    uint32_t id = add(static_cast<Callback&&>(fn), priority);
    for (auto& e : entries_)
        if (e.id == id) e.once = true;
    for (auto& e : pending_)
        if (e.id == id) e.once = true;
    return id;
}

void Ticker::remove(uint32_t id) {
    for (size_t i = 0; i < pending_.size(); i++)
        if (pending_[i].id == id) {
            pending_.erase(pending_.begin() + (long)i);
            return;
        }
    for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].id == id) {
            if (updating_) {
                entries_[i].removed = true;
                dirty_ = true;
            } else {
                entries_.erase(entries_.begin() + (long)i);
            }
            return;
        }
}

void Ticker::removeAll() {
    if (updating_) {
        for (auto& e : entries_) e.removed = true;
        dirty_ = true;
    } else {
        entries_.clear();
    }
}

int Ticker::count() const {
    int n = 0;
    for (auto& e : entries_) n += !e.removed;
    return n;
}

void Ticker::setMinFPS(float fps) {
    minFPS_ = fps;
    maxElapsedMS_ = fps > 0 ? 1000.0f / fps : 1e9f;
}

void Ticker::setMaxFPS(float fps) {
    maxFPS_ = fps;
    minElapsedMS_ = fps > 0 ? 1000.0f / fps : 0;
}

void Ticker::update(double t) {
    if (!started) return;
    if (t < 0) t = now();
    if (lastTime < 0) {
        lastTime = t - 1000.0 / 60.0;
        lastFrame_ = lastTime;
    }
    if (minElapsedMS_ > 0) {
        double sinceFrame = t - lastFrame_;
        if (sinceFrame < minElapsedMS_ - 0.5) return;
        lastFrame_ = t;
    }
    elapsedMS = (float)(t - lastTime);
    if (elapsedMS < 0) elapsedMS = 0;
    float ms = elapsedMS > maxElapsedMS_ ? maxElapsedMS_ : elapsedMS;
    deltaMS = ms * speed;
    deltaTime = deltaMS * 60.0f / 1000.0f;
    lastTime = t;
    frame++;
    updating_ = true;
    // entries added during the update run from the next frame (count taken first)
    for (size_t i = 0; i < entries_.size(); i++) {
        Entry& e = entries_[i];
        if (e.removed) continue;
        if (e.once) {
            e.removed = true;
            dirty_ = true;
        }
        e.fn(*this);
    }
    updating_ = false;
    if (!pending_.empty()) {
        std::vector<Entry> p;
        p.swap(pending_);
        for (auto& e : p) {
            bool once = e.once;
            uint32_t id = add(static_cast<Callback&&>(e.fn), e.priority);
            for (auto& x : entries_)
                if (x.id == id) { x.id = e.id; x.once = once; }
        }
    }
    if (dirty_) {
        entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [](const Entry& e) { return e.removed; }),
                       entries_.end());
        dirty_ = false;
    }
}

Ticker& Ticker::shared() {
    static Ticker t;
    return t;
}

double Ticker::now() { return nowMs(); }

}  // namespace two

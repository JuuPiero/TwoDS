// TwoDS - Ticker (pixi.js Ticker): per-frame callbacks ordered by priority.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

namespace two {

namespace UPDATE_PRIORITY {
constexpr int INTERACTION = 50;
constexpr int HIGH = 25;
constexpr int NORMAL = 0;
constexpr int LOW = -25;
constexpr int UTILITY = -50;
}  // namespace UPDATE_PRIORITY

class Ticker {
public:
    using Callback = std::function<void(Ticker&)>;

    float deltaTime = 1;            // scaled frames since the last update (1 at 60 FPS) x speed
    float deltaMS = 1000.0f / 60;   // scaled, clamped milliseconds
    float elapsedMS = 1000.0f / 60; // raw milliseconds since the last update
    double lastTime = -1;           // ms timestamp of the last update
    float speed = 1;
    bool started = false;
    bool autoStart = false;
    uint64_t frame = 0;             // updates so far

    Ticker() = default;
    Ticker(const Ticker&) = delete;
    Ticker& operator=(const Ticker&) = delete;

    // returns an id for remove()
    uint32_t add(Callback fn, int priority = UPDATE_PRIORITY::NORMAL);
    uint32_t addOnce(Callback fn, int priority = UPDATE_PRIORITY::NORMAL);
    void remove(uint32_t id);
    void removeAll();
    int count() const;
    void start() { started = true; }
    void stop() { started = false; lastTime = -1; }
    // Runs the callbacks once (time in ms, default now()). Does nothing while stopped.
    void update(double currentTimeMs = -1);

    float FPS() const { return elapsedMS > 0 ? 1000.0f / elapsedMS : 0; }
    float minFPS() const { return minFPS_; }
    float maxFPS() const { return maxFPS_; }
    void setMinFPS(float fps);   // caps deltaMS (default 10 FPS -> 100 ms)
    void setMaxFPS(float fps);   // skips updates that come too early (0 = no cap)

    // The shared ticker (AnimatedSprite autoUpdate). Application drives it.
    static Ticker& shared();
    // monotonic milliseconds (3DS system tick; steady clock on the host)
    static double now();

private:
    struct Entry {
        uint32_t id;
        int priority;
        bool once;
        bool removed;
        Callback fn;
    };
    std::vector<Entry> entries_;
    std::vector<Entry> pending_;
    uint32_t nextId_ = 1;
    bool updating_ = false;
    bool dirty_ = false;
    float minFPS_ = 10, maxFPS_ = 0;
    float maxElapsedMS_ = 100, minElapsedMS_ = 0;
    double lastFrame_ = -1;
};

}  // namespace two

// TwoDS - Input: 3DS buttons, circle pad and touch for the current frame (polled by Application).
#pragma once
#include <cstdint>
#include "math.h"

namespace two {

// Same bits as libctru's KEY_* (usable without 3ds.h).
namespace Key {
constexpr uint32_t A = 1u << 0, B = 1u << 1, Select = 1u << 2, Start = 1u << 3;
constexpr uint32_t DRight = 1u << 4, DLeft = 1u << 5, DUp = 1u << 6, DDown = 1u << 7;
constexpr uint32_t R = 1u << 8, L = 1u << 9, X = 1u << 10, Y = 1u << 11;
constexpr uint32_t ZL = 1u << 14, ZR = 1u << 15, Touch = 1u << 20;
constexpr uint32_t CStickRight = 1u << 24, CStickLeft = 1u << 25, CStickUp = 1u << 26, CStickDown = 1u << 27;
constexpr uint32_t CPadRight = 1u << 28, CPadLeft = 1u << 29, CPadUp = 1u << 30, CPadDown = 1u << 31;
constexpr uint32_t Up = DUp | CPadUp, Down = DDown | CPadDown, Left = DLeft | CPadLeft, Right = DRight | CPadRight;
}  // namespace Key

class Input {
public:
    uint32_t held = 0, pressed = 0, released = 0;
    Point circlePad{0, 0};  // -1..1 (y up)
    bool touching = false;
    Point touch{0, 0};      // bottom screen pixels

    bool isDown(uint32_t keys) const { return (held & keys) != 0; }
    bool justPressed(uint32_t keys) const { return (pressed & keys) != 0; }
    bool justReleased(uint32_t keys) const { return (released & keys) != 0; }
    // direction from the D-pad / circle pad, -1..1 per axis (y down, screen convention)
    Point axis() const;
    // reads the hardware state (hidScanInput must have been called); host: no-op
    void poll();
    // feed a state by hand (tests, replays)
    void set(uint32_t heldKeys, bool touchDown, float tx, float ty, Point pad = {0, 0});
};

}  // namespace two

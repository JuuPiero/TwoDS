// TwoDS - platform helpers + Input (3DS: libctru; host: stubs for tests).
#include "two/platform.h"
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include "two/input.h"
#ifdef __3DS__
#include <3ds.h>
#else
#include <chrono>
#endif

namespace two {

void log(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof(buf)) n = sizeof(buf) - 1;
#ifdef __3DS__
    svcOutputDebugString(buf, n);
#else
    fwrite(buf, 1, (size_t)n, stdout);
#endif
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return false;
    }
    out.resize((size_t)size);
    size_t got = size ? fread(out.data(), 1, (size_t)size, f) : 0;
    fclose(f);
    return got == (size_t)size;
}

bool readTextFile(const std::string& path, std::string& out) {
    std::vector<uint8_t> d;
    if (!readFile(path, d)) return false;
    size_t skip = d.size() >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF ? 3 : 0;  // UTF-8 BOM
    out.assign((const char*)d.data() + skip, d.size() - skip);
    return true;
}

std::string dirName(const std::string& p) {
    size_t s = p.find_last_of('/');
    if (s == std::string::npos) {
        size_t c = p.find(':');
        return c == std::string::npos ? std::string() : p.substr(0, c + 1);
    }
    return p.substr(0, s + 1);
}

std::string baseName(const std::string& p) {
    size_t s = p.find_last_of("/:");
    std::string f = s == std::string::npos ? p : p.substr(s + 1);
    size_t d = f.find_last_of('.');
    return d == std::string::npos ? f : f.substr(0, d);
}

std::string extension(const std::string& p) {
    size_t d = p.find_last_of('.');
    size_t s = p.find_last_of("/:");
    if (d == std::string::npos || (s != std::string::npos && d < s)) return std::string();
    std::string e = p.substr(d);
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

std::string joinPath(const std::string& dir, const std::string& file) {
    if (file.find(':') != std::string::npos || (!file.empty() && file[0] == '/') || dir.empty()) return file;
    char last = dir.back();
    return (last == '/' || last == ':') ? dir + file : dir + "/" + file;
}

double nowMs() {
#ifdef __3DS__
    return (double)svcGetSystemTick() / (double)(SYSCLOCK_ARM11 / 1000.0);
#else
    using namespace std::chrono;
    static const auto t0 = steady_clock::now();
    return duration<double, std::milli>(steady_clock::now() - t0).count();
#endif
}

// ---------------------------------------------------------------------------------------------

Point Input::axis() const {
    Point p{0, 0};
    if (held & Key::DLeft) p.x -= 1;
    if (held & Key::DRight) p.x += 1;
    if (held & Key::DUp) p.y -= 1;
    if (held & Key::DDown) p.y += 1;
    if (p.x == 0 && p.y == 0) p = Point(circlePad.x, -circlePad.y);
    return p;
}

void Input::set(uint32_t h, bool t, float tx, float ty, Point pad) {
    pressed = h & ~held;
    released = held & ~h;
    held = h;
    touching = t;
    if (t) touch = Point(tx, ty);
    circlePad = pad;
}

void Input::poll() {
#ifdef __3DS__
    uint32_t h = hidKeysHeld();
    touchPosition tp;
    bool t = (h & KEY_TOUCH) != 0;
    if (t) hidTouchRead(&tp);
    circlePosition cp;
    hidCircleRead(&cp);
    Point pad((float)cp.dx / 156.0f, (float)cp.dy / 156.0f);
    if (pad.x > 1) pad.x = 1;
    if (pad.x < -1) pad.x = -1;
    if (pad.y > 1) pad.y = 1;
    if (pad.y < -1) pad.y = -1;
    set(h, t, t ? (float)tp.px : touch.x, t ? (float)tp.py : touch.y, pad);
#endif
}

}  // namespace two

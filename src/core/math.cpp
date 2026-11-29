// TwoDS - maths: shape hit tests, color parsing.
#include "two/math.h"
#include <cstdlib>
#include <cstring>

namespace two {

const Matrix Matrix::IDENTITY = Matrix();
const Rectangle Rectangle::EMPTY = Rectangle();

bool RoundedRectangle::contains(float px, float py) const {
    if (width <= 0 || height <= 0) return false;
    if (px < x || px > x + width || py < y || py > y + height) return false;
    float r = std::fmax(0.0f, std::fmin(radius, std::fmin(width, height) / 2));
    if ((py >= y + r && py <= y + height - r) || (px >= x + r && px <= x + width - r)) return true;
    float dx = px - (x + r), dy = py - (y + r);
    float r2 = r * r;
    if (dx * dx + dy * dy <= r2) return true;
    dx = px - (x + width - r);
    if (dx * dx + dy * dy <= r2) return true;
    dy = py - (y + height - r);
    if (dx * dx + dy * dy <= r2) return true;
    dx = px - (x + r);
    return dx * dx + dy * dy <= r2;
}

bool Polygon::contains(float px, float py) const {
    bool inside = false;
    size_t n = points.size() / 2;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        float xi = points[i * 2], yi = points[i * 2 + 1];
        float xj = points[j * 2], yj = points[j * 2 + 1];
        bool intersect = ((yi > py) != (yj > py)) && (px < (xj - xi) * ((py - yi) / (yj - yi)) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

bool Triangle::contains(float px, float py) const {
    float d1 = (px - x2) * (y - y2) - (x - x2) * (py - y2);
    float d2 = (px - x3) * (y2 - y3) - (x2 - x3) * (py - y3);
    float d3 = (px - x) * (y3 - y) - (x3 - x) * (py - y);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0;
    bool pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

uint32_t Color::toNumber() const {
    auto c = [](float v) { int i = (int)(v * 255.0f + 0.5f); return (uint32_t)(i < 0 ? 0 : i > 255 ? 255 : i); };
    return (c(r) << 16) | (c(g) << 8) | c(b);
}

static int hexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

bool Color::parse(const char* s, Color& out) {
    if (!s) return false;
    const char* h = nullptr;
    if (s[0] == '#') h = s + 1;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) h = s + 2;
    if (h) {
        size_t n = std::strlen(h);
        for (size_t i = 0; i < n; i++)
            if (hexDigit(h[i]) < 0) return false;
        if (n == 3 || n == 4) {
            out.r = hexDigit(h[0]) * 17 / 255.0f;
            out.g = hexDigit(h[1]) * 17 / 255.0f;
            out.b = hexDigit(h[2]) * 17 / 255.0f;
            out.a = n == 4 ? hexDigit(h[3]) * 17 / 255.0f : 1.0f;
            return true;
        }
        if (n == 6 || n == 8) {
            auto byte = [&](int i) { return (hexDigit(h[i]) * 16 + hexDigit(h[i + 1])) / 255.0f; };
            out.r = byte(0);
            out.g = byte(2);
            out.b = byte(4);
            out.a = n == 8 ? byte(6) : 1.0f;
            return true;
        }
        return false;
    }
    static const struct { const char* name; uint32_t rgb; } names[] = {
        {"black", 0x000000}, {"silver", 0xc0c0c0}, {"gray", 0x808080}, {"grey", 0x808080}, {"white", 0xffffff},
        {"maroon", 0x800000}, {"red", 0xff0000}, {"purple", 0x800080}, {"fuchsia", 0xff00ff}, {"green", 0x008000},
        {"lime", 0x00ff00}, {"olive", 0x808000}, {"yellow", 0xffff00}, {"navy", 0x000080}, {"blue", 0x0000ff},
        {"teal", 0x008080}, {"aqua", 0x00ffff}, {"orange", 0xffa500},
    };
    for (auto& n : names)
        if (std::strcmp(n.name, s) == 0) {
            out = Color(n.rgb);
            return true;
        }
    return false;
}

}  // namespace two

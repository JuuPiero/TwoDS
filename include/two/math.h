// TwoDS - maths: Point, Matrix, Rectangle, shapes (hit areas), Bounds. Mirrors pixi.js "maths".
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

// Hot per-object paths (renderer traversal, batcher) are forced inline: GCC's -O2 heuristics keep
// them out of line, and on the ARM11 the call overhead is a large part of a sprite's cost.
#if defined(__GNUC__)
#define TWO_ALWAYS_INLINE inline __attribute__((always_inline))
#define TWO_NOINLINE __attribute__((noinline))
#else
#define TWO_ALWAYS_INLINE inline
#define TWO_NOINLINE
#endif

namespace two {

constexpr float PI = 3.14159265358979323846f;
constexpr float PI_2 = PI * 2.0f;
constexpr float RAD_TO_DEG = 180.0f / PI;
constexpr float DEG_TO_RAD = PI / 180.0f;

// Trivial on purpose (usable inside unions): `Point p;` is uninitialized, `Point p{}` is zero.
struct Point {
    float x, y;
    Point() = default;
    constexpr Point(float x_, float y_) : x(x_), y(y_) {}
    Point& set(float x_, float y_) { x = x_; y = y_; return *this; }
    Point& set(float v) { x = y = v; return *this; }
    bool equals(const Point& p) const { return x == p.x && y == p.y; }
    Point operator+(const Point& p) const { return {x + p.x, y + p.y}; }
    Point operator-(const Point& p) const { return {x - p.x, y - p.y}; }
    Point operator*(float s) const { return {x * s, y * s}; }
    float dot(const Point& p) const { return x * p.x + y * p.y; }
    float cross(const Point& p) const { return x * p.y - y * p.x; }
    float magnitude() const { return std::sqrt(x * x + y * y); }
    float magnitudeSquared() const { return x * x + y * y; }
    Point normalize() const { float m = magnitude(); return m > 0 ? Point{x / m, y / m} : Point{0, 0}; }
};

// 2D affine matrix (pixi.js layout): | a c tx |
//                                     | b d ty |
struct Matrix {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;

    Matrix() = default;
    constexpr Matrix(float a_, float b_, float c_, float d_, float tx_, float ty_)
        : a(a_), b(b_), c(c_), d(d_), tx(tx_), ty(ty_) {}
    static const Matrix IDENTITY;

    Matrix& set(float a_, float b_, float c_, float d_, float tx_, float ty_) {
        a = a_; b = b_; c = c_; d = d_; tx = tx_; ty = ty_;
        return *this;
    }
    Matrix& identity() { return set(1, 0, 0, 1, 0, 0); }
    bool isIdentity() const { return a == 1 && b == 0 && c == 0 && d == 1 && tx == 0 && ty == 0; }

    Point apply(const Point& p) const { return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty}; }
    Point applyInverse(const Point& p) const {
        float id = 1.0f / (a * d - c * b);
        float x = p.x - tx, y = p.y - ty;
        return {(d * x - c * y) * id, (a * y - b * x) * id};
    }
    Matrix& translate(float x, float y) { tx += x; ty += y; return *this; }
    Matrix& scale(float x, float y) { a *= x; d *= y; c *= x; b *= y; tx *= x; ty *= y; return *this; }
    Matrix& rotate(float angle) {
        float cs = std::cos(angle), sn = std::sin(angle);
        float a1 = a, c1 = c, tx1 = tx;
        a = a1 * cs - b * sn; b = a1 * sn + b * cs;
        c = c1 * cs - d * sn; d = c1 * sn + d * cs;
        tx = tx1 * cs - ty * sn; ty = tx1 * sn + ty * cs;
        return *this;
    }
    // this = this * m (m applied first)
    Matrix& append(const Matrix& m) {
        float a1 = a, b1 = b, c1 = c, d1 = d;
        a = m.a * a1 + m.b * c1; b = m.a * b1 + m.b * d1;
        c = m.c * a1 + m.d * c1; d = m.c * b1 + m.d * d1;
        tx = m.tx * a1 + m.ty * c1 + tx; ty = m.tx * b1 + m.ty * d1 + ty;
        return *this;
    }
    // this = m * this (m applied last)
    Matrix& prepend(const Matrix& m) {
        float tx1 = tx;
        if (m.a != 1 || m.b != 0 || m.c != 0 || m.d != 1) {
            float a1 = a, c1 = c;
            a = a1 * m.a + b * m.c; b = a1 * m.b + b * m.d;
            c = c1 * m.a + d * m.c; d = c1 * m.b + d * m.d;
        }
        tx = tx1 * m.a + ty * m.c + m.tx;
        ty = tx1 * m.b + ty * m.d + m.ty;
        return *this;
    }
    // out = parent * local (world transform composition, no aliasing allowed)
    static void multiply(const Matrix& parent, const Matrix& local, Matrix& out) {
        out.a = local.a * parent.a + local.b * parent.c;
        out.b = local.a * parent.b + local.b * parent.d;
        out.c = local.c * parent.a + local.d * parent.c;
        out.d = local.c * parent.b + local.d * parent.d;
        out.tx = local.tx * parent.a + local.ty * parent.c + parent.tx;
        out.ty = local.tx * parent.b + local.ty * parent.d + parent.ty;
    }
    Matrix& invert() {
        float a1 = a, b1 = b, c1 = c, d1 = d, tx1 = tx, n = a1 * d1 - b1 * c1;
        a = d1 / n; b = -b1 / n; c = -c1 / n; d = a1 / n;
        tx = (c1 * ty - d1 * tx1) / n;
        ty = -(a1 * ty - b1 * tx1) / n;
        return *this;
    }
    // pixi.js setTransform: position, pivot, scale, rotation, skew
    Matrix& setTransform(float x, float y, float pivotX, float pivotY, float scaleX, float scaleY, float rotation,
                         float skewX, float skewY) {
        a = std::cos(rotation + skewY) * scaleX;
        b = std::sin(rotation + skewY) * scaleX;
        c = -std::sin(rotation - skewX) * scaleY;
        d = std::cos(rotation - skewX) * scaleY;
        tx = x - (pivotX * a + pivotY * c);
        ty = y - (pivotX * b + pivotY * d);
        return *this;
    }
    // true when the matrix only scales / translates (axis aligned, scissor-friendly)
    bool isAxisAligned() const { return b == 0 && c == 0; }
};

struct Rectangle {
    float x = 0, y = 0, width = 0, height = 0;
    Rectangle() = default;
    constexpr Rectangle(float x_, float y_, float w_, float h_) : x(x_), y(y_), width(w_), height(h_) {}
    static const Rectangle EMPTY;

    float left() const { return x; }
    float right() const { return x + width; }
    float top() const { return y; }
    float bottom() const { return y + height; }
    bool isEmpty() const { return width <= 0 || height <= 0; }
    Rectangle& set(float x_, float y_, float w_, float h_) { x = x_; y = y_; width = w_; height = h_; return *this; }
    bool contains(float px, float py) const {
        if (width <= 0 || height <= 0) return false;
        return px >= x && px < x + width && py >= y && py < y + height;
    }
    bool intersects(const Rectangle& o) const {
        return x < o.x + o.width && o.x < x + width && y < o.y + o.height && o.y < y + height;
    }
    Rectangle& pad(float px, float py) { x -= px; y -= py; width += px * 2; height += py * 2; return *this; }
    // intersection with o (pixi.js fit)
    Rectangle& fit(const Rectangle& o) {
        float x1 = std::fmax(x, o.x), y1 = std::fmax(y, o.y);
        float x2 = std::fmin(x + width, o.x + o.width), y2 = std::fmin(y + height, o.y + o.height);
        x = x1; y = y1;
        width = std::fmax(x2 - x1, 0.0f);
        height = std::fmax(y2 - y1, 0.0f);
        return *this;
    }
    Rectangle& enlarge(const Rectangle& o) {
        float x1 = std::fmin(x, o.x), y1 = std::fmin(y, o.y);
        float x2 = std::fmax(x + width, o.x + o.width), y2 = std::fmax(y + height, o.y + o.height);
        x = x1; y = y1; width = x2 - x1; height = y2 - y1;
        return *this;
    }
    bool equals(const Rectangle& o) const { return x == o.x && y == o.y && width == o.width && height == o.height; }
};

// Shapes usable as hitArea (pixi.js IHitArea) and by Graphics.
class Shape {
public:
    virtual ~Shape() {}
    virtual bool contains(float x, float y) const = 0;
};

class RectangleShape : public Shape {
public:
    Rectangle rect;
    RectangleShape() = default;
    RectangleShape(float x, float y, float w, float h) : rect(x, y, w, h) {}
    bool contains(float x, float y) const override { return rect.contains(x, y); }
};

class Circle : public Shape {
public:
    float x = 0, y = 0, radius = 0;
    Circle() = default;
    Circle(float x_, float y_, float r) : x(x_), y(y_), radius(r) {}
    bool contains(float px, float py) const override {
        if (radius <= 0) return false;
        float dx = px - x, dy = py - y;
        return dx * dx + dy * dy <= radius * radius;
    }
    Rectangle getBounds() const { return {x - radius, y - radius, radius * 2, radius * 2}; }
};

class Ellipse : public Shape {
public:
    float x = 0, y = 0, halfWidth = 0, halfHeight = 0;
    Ellipse() = default;
    Ellipse(float x_, float y_, float hw, float hh) : x(x_), y(y_), halfWidth(hw), halfHeight(hh) {}
    bool contains(float px, float py) const override {
        if (halfWidth <= 0 || halfHeight <= 0) return false;
        float nx = (px - x) / halfWidth, ny = (py - y) / halfHeight;
        return nx * nx + ny * ny <= 1.0f;
    }
};

class RoundedRectangle : public Shape {
public:
    float x = 0, y = 0, width = 0, height = 0, radius = 20;
    RoundedRectangle() = default;
    RoundedRectangle(float x_, float y_, float w, float h, float r) : x(x_), y(y_), width(w), height(h), radius(r) {}
    bool contains(float px, float py) const override;
};

class Polygon : public Shape {
public:
    std::vector<float> points;  // x0, y0, x1, y1, ...
    bool closePath = true;
    Polygon() = default;
    explicit Polygon(std::vector<float> pts) : points(static_cast<std::vector<float>&&>(pts)) {}
    Polygon(std::initializer_list<float> pts) : points(pts) {}
    bool contains(float x, float y) const override;  // even-odd rule
};

class Triangle : public Shape {
public:
    float x = 0, y = 0, x2 = 0, y2 = 0, x3 = 0, y3 = 0;
    Triangle() = default;
    Triangle(float ax, float ay, float bx, float by, float cx, float cy) : x(ax), y(ay), x2(bx), y2(by), x3(cx), y3(cy) {}
    bool contains(float px, float py) const override;
};

// Axis-aligned bounds accumulator (pixi.js Bounds).
struct Bounds {
    float minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;

    void clear() { minX = minY = INFINITY; maxX = maxY = -INFINITY; }
    bool isEmpty() const { return minX > maxX || minY > maxY; }
    bool isValid() const { return minX + minY != INFINITY; }
    void addPoint(float x, float y) {
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
    }
    // local rect (x0, y0)-(x1, y1) transformed by m
    void addFrame(float x0, float y0, float x1, float y1, const Matrix& m) {
        addPoint(m.a * x0 + m.c * y0 + m.tx, m.b * x0 + m.d * y0 + m.ty);
        addPoint(m.a * x1 + m.c * y0 + m.tx, m.b * x1 + m.d * y0 + m.ty);
        addPoint(m.a * x1 + m.c * y1 + m.tx, m.b * x1 + m.d * y1 + m.ty);
        addPoint(m.a * x0 + m.c * y1 + m.tx, m.b * x0 + m.d * y1 + m.ty);
    }
    void addBounds(const Bounds& o) {
        if (o.isEmpty()) return;
        if (o.minX < minX) minX = o.minX;
        if (o.minY < minY) minY = o.minY;
        if (o.maxX > maxX) maxX = o.maxX;
        if (o.maxY > maxY) maxY = o.maxY;
    }
    float width() const { return isEmpty() ? 0 : maxX - minX; }
    float height() const { return isEmpty() ? 0 : maxY - minY; }
    Rectangle rectangle() const { return isEmpty() ? Rectangle() : Rectangle(minX, minY, maxX - minX, maxY - minY); }
};

// Colors: TwoDS uses 0xRRGGBB integers for tints / fills (pixi.js ColorSource numbers) and a
// separate alpha. Helpers for parsing and packing.
struct Color {
    float r = 1, g = 1, b = 1, a = 1;
    Color() = default;
    Color(float r_, float g_, float b_, float a_ = 1) : r(r_), g(g_), b(b_), a(a_) {}
    explicit Color(uint32_t rgb, float alpha = 1)
        : r(((rgb >> 16) & 255) / 255.0f), g(((rgb >> 8) & 255) / 255.0f), b((rgb & 255) / 255.0f), a(alpha) {}
    uint32_t toNumber() const;
    // "#rgb", "#rrggbb", "#rrggbbaa", "0xrrggbb" and the 16 basic CSS names; false if unknown
    static bool parse(const char* s, Color& out);
};

// Multiplies two 0xRRGGBB colors channel by channel.
inline uint32_t multiplyColors(uint32_t x, uint32_t y) {
    if (x == 0xFFFFFF) return y;
    if (y == 0xFFFFFF) return x;
    uint32_t r = (((x >> 16) & 255) * ((y >> 16) & 255) + 127) / 255;
    uint32_t g = (((x >> 8) & 255) * ((y >> 8) & 255) + 127) / 255;
    uint32_t b = ((x & 255) * (y & 255) + 127) / 255;
    return (r << 16) | (g << 8) | b;
}

// Packs 0xRRGGBB + alpha into the vertex color layout (bytes R, G, B, A in memory).
inline uint32_t packVertexColor(uint32_t rgb, float alpha) {
    int a = (int)(alpha * 255.0f + 0.5f);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return ((rgb >> 16) & 255) | (rgb & 0xFF00) | ((rgb & 255) << 16) | ((uint32_t)a << 24);
}

inline uint32_t nextPow2(uint32_t v) {
    if (v <= 8) return 8;
    v--;
    v |= v >> 1; v |= v >> 2; v |= v >> 4; v |= v >> 8; v |= v >> 16;
    return v + 1;
}

}  // namespace two

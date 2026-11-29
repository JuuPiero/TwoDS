// TwoDS - Graphics (pixi.js v8 Graphics / GraphicsContext): vector shapes triangulated on the CPU
// when fill() / stroke() is called, cached as local-space triangles, transformed into the batch
// every frame. Texture fills use the texture's frame; plain fills use Texture::WHITE (they batch
// with each other, not with sprites of another texture).
#pragma once
#include <vector>
#include "container.h"
#include "texture.h"

namespace two {

enum class LineCap : uint8_t { Butt, Round, Square };
enum class LineJoin : uint8_t { Miter, Round, Bevel };

struct FillStyle {
    uint32_t color = 0xFFFFFF;
    float alpha = 1;
    Texture* texture = nullptr;  // null = plain color
    Matrix matrix;               // texture space: uv = matrix^-1 * local / texture size
    FillStyle() = default;
    FillStyle(uint32_t c, float a = 1) : color(c), alpha(a) {}
};

struct StrokeStyle {
    float width = 1;
    uint32_t color = 0xFFFFFF;
    float alpha = 1;
    float alignment = 0.5f;  // 0.5 centered, 1 inside, 0 outside (closed shapes, clockwise in y-down)
    LineCap cap = LineCap::Butt;
    LineJoin join = LineJoin::Miter;
    float miterLimit = 10;
    Texture* texture = nullptr;
    StrokeStyle() = default;
    StrokeStyle(float w, uint32_t c, float a = 1) : width(w), color(c), alpha(a) {}
};

// Pure geometry helpers (host-tested).
namespace geom {
// Ear clipping triangulation of a simple polygon (+ holes bridged in). Indices refer to the
// flattened point list outer + holes (in that order). Returns false if it had to give up.
bool triangulate(const std::vector<float>& outer, const std::vector<std::vector<float>>& holes,
                 std::vector<uint16_t>& outIndices, uint16_t baseIndex);
// Polyline -> triangle list (positions appended to outXY, indices to outIdx, relative to base).
void buildLine(const float* pts, int count, bool closed, const StrokeStyle& s, std::vector<float>& outXY,
               std::vector<uint16_t>& outIdx, uint16_t base);
float signedArea(const float* pts, int count);
int arcSegments(float radius, float sweep);
}  // namespace geom

class GraphicsContext {
public:
    struct Chunk {
        Texture* texture;
        uint32_t color;   // 0xRRGGBB
        float alpha;
        uint32_t vstart, vcount, istart, icount;
    };

    GraphicsContext();
    virtual ~GraphicsContext() {}

    // ---- paths
    GraphicsContext& beginPath();
    GraphicsContext& moveTo(float x, float y);
    GraphicsContext& lineTo(float x, float y);
    GraphicsContext& quadraticCurveTo(float cpx, float cpy, float x, float y);
    GraphicsContext& bezierCurveTo(float cp1x, float cp1y, float cp2x, float cp2y, float x, float y);
    GraphicsContext& arc(float cx, float cy, float radius, float startAngle, float endAngle, bool anticlockwise = false);
    GraphicsContext& arcTo(float x1, float y1, float x2, float y2, float radius);
    GraphicsContext& closePath();
    // ---- shapes (each adds a closed sub-path)
    GraphicsContext& rect(float x, float y, float w, float h);
    GraphicsContext& roundRect(float x, float y, float w, float h, float radius = 5);
    GraphicsContext& circle(float x, float y, float radius);
    GraphicsContext& ellipse(float x, float y, float radiusX, float radiusY);
    GraphicsContext& poly(const std::vector<float>& points, bool close = true);
    GraphicsContext& regularPoly(float x, float y, float radius, int sides, float rotation = 0);
    GraphicsContext& star(float x, float y, int points, float radius, float innerRadius = -1, float rotation = 0);
    // ---- painting the current path
    GraphicsContext& fill(const FillStyle& style);
    GraphicsContext& fill(uint32_t color, float alpha = 1) { return fill(FillStyle(color, alpha)); }
    GraphicsContext& fill() { return fill(fillStyle_); }
    GraphicsContext& stroke(const StrokeStyle& style);
    GraphicsContext& stroke() { return stroke(strokeStyle_); }
    // the current path becomes holes of the last fill
    GraphicsContext& cut();
    GraphicsContext& setFillStyle(const FillStyle& s) { fillStyle_ = s; return *this; }
    GraphicsContext& setStrokeStyle(const StrokeStyle& s) { strokeStyle_ = s; return *this; }
    // draws a texture frame as a rectangle (dw / dh < 0 = texture size)
    GraphicsContext& texture(Texture* t, uint32_t tint = 0xFFFFFF, float dx = 0, float dy = 0, float dw = -1, float dh = -1);
    // ---- transform applied to points added afterwards
    GraphicsContext& setTransform(const Matrix& m) { transform_ = m; return *this; }
    GraphicsContext& translateTransform(float x, float y);
    GraphicsContext& rotateTransform(float angle);
    GraphicsContext& scaleTransform(float x, float y);
    GraphicsContext& save();
    GraphicsContext& restore();
    GraphicsContext& clear();

    // ---- built geometry
    std::vector<float> positions;   // x, y (local)
    std::vector<float> uvs;         // u, v
    std::vector<uint16_t> indices;
    std::vector<Chunk> chunks;
    Bounds bounds;                  // local bounds of everything painted
    uint32_t version = 1;
    // true when the geometry is exactly one axis-aligned rectangle fill (scissor masks)
    bool isSingleRect(Rectangle& out) const;
    // hit test against the painted triangles
    bool containsPoint(float x, float y) const;

private:
    struct SubPath {
        std::vector<float> pts;
        bool closed = false;
        bool convex = false;  // filled with a fan
        bool rect = false;
    };
    SubPath& current();
    void addPoint(float x, float y);
    void addShape(std::vector<float>&& pts, bool convex, bool rect);
    void fillPath(const std::vector<SubPath>& subs, const FillStyle& style, const std::vector<SubPath>* holes);
    void strokePath(const std::vector<SubPath>& subs, const StrokeStyle& style);
    void addChunk(Texture* tex, uint32_t color, float alpha, size_t v0, size_t i0);
    void computeUvs(size_t v0, Texture* tex, const Matrix& m);
    void finishPaint();

    std::vector<SubPath> path_;      // active path
    std::vector<SubPath> lastPath_;  // path of the last fill / stroke (pixi.js: fill().stroke() share it)
    int tick_ = 0;                   // path commands since the last fill / stroke
    bool lastWasFill_ = false;
    FillStyle lastFill_;
    size_t lastFillV_ = 0, lastFillI_ = 0, lastFillChunk_ = 0;
    std::vector<SubPath> lastFillPath_;
    FillStyle fillStyle_;
    StrokeStyle strokeStyle_;
    Matrix transform_;
    std::vector<Matrix> transformStack_;
    Point last_{0, 0};
    bool singleRect_ = false;
    Rectangle singleRectArea_;
};

class Graphics : public Container, public GraphicsContext {
public:
    bool roundPixels = false;
    Graphics() = default;
    // draws a shared context instead of its own (pixi.js new Graphics(context))
    explicit Graphics(GraphicsContext* shared) : shared_(shared) {}
    GraphicsContext& context() { return shared_ ? *shared_ : static_cast<GraphicsContext&>(*this); }
    const GraphicsContext& context() const { return shared_ ? *shared_ : static_cast<const GraphicsContext&>(*this); }

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override { return context().containsPoint(lx, ly); }
    GraphicsContext* _asGraphics() override { return &context(); }
    bool _hasContent() const override { return true; }

private:
    GraphicsContext* shared_ = nullptr;
};

}  // namespace two

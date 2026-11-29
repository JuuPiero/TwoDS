// TwoDS - GraphicsContext / Graphics.
#include "two/graphics.h"
#include <cmath>
#include "two/renderer.h"
#include "two/sprite.h"

namespace two {

GraphicsContext::GraphicsContext() {}

GraphicsContext::SubPath& GraphicsContext::current() {
    if (path_.empty() || path_.back().closed) {
        path_.emplace_back();
        Point p = transform_.apply(last_);
        path_.back().pts.push_back(p.x);
        path_.back().pts.push_back(p.y);
    }
    return path_.back();
}

void GraphicsContext::addPoint(float x, float y) {
    Point p = transform_.apply(Point(x, y));
    SubPath& s = current();
    size_t n = s.pts.size();
    if (n >= 2 && s.pts[n - 2] == p.x && s.pts[n - 1] == p.y) return;
    s.pts.push_back(p.x);
    s.pts.push_back(p.y);
    last_ = Point(x, y);
}

void GraphicsContext::addShape(std::vector<float>&& pts, bool convex, bool rect) {
    SubPath s;
    for (size_t i = 0; i + 1 < pts.size(); i += 2) {
        Point p = transform_.apply(Point(pts[i], pts[i + 1]));
        s.pts.push_back(p.x);
        s.pts.push_back(p.y);
    }
    s.closed = true;
    s.convex = convex;
    s.rect = rect && transform_.isAxisAligned();
    if (!pts.empty()) last_ = Point(pts[0], pts[1]);
    path_.push_back(static_cast<SubPath&&>(s));
    tick_++;
}

GraphicsContext& GraphicsContext::beginPath() {
    path_.clear();
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::moveTo(float x, float y) {
    path_.emplace_back();
    Point p = transform_.apply(Point(x, y));
    path_.back().pts.push_back(p.x);
    path_.back().pts.push_back(p.y);
    last_ = Point(x, y);
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::lineTo(float x, float y) {
    addPoint(x, y);
    tick_++;
    return *this;
}

static int curveSegments(float len) {
    int n = (int)std::ceil(len / 6.0f);
    return n < 4 ? 4 : n > 48 ? 48 : n;
}

GraphicsContext& GraphicsContext::quadraticCurveTo(float cpx, float cpy, float x, float y) {
    Point p0 = last_;
    current();
    float len = std::hypot(cpx - p0.x, cpy - p0.y) + std::hypot(x - cpx, y - cpy);
    int n = curveSegments(len);
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1 - t;
        addPoint(u * u * p0.x + 2 * u * t * cpx + t * t * x, u * u * p0.y + 2 * u * t * cpy + t * t * y);
    }
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::bezierCurveTo(float c1x, float c1y, float c2x, float c2y, float x, float y) {
    Point p0 = last_;
    current();
    float len = std::hypot(c1x - p0.x, c1y - p0.y) + std::hypot(c2x - c1x, c2y - c1y) + std::hypot(x - c2x, y - c2y);
    int n = curveSegments(len);
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1 - t;
        float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        addPoint(a * p0.x + b * c1x + c * c2x + d * x, a * p0.y + b * c1y + c * c2y + d * y);
    }
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::arc(float cx, float cy, float r, float start, float end, bool anticlockwise) {
    float sweep;
    if (!anticlockwise) {
        sweep = end - start;
        if (sweep < 0) sweep = std::fmod(sweep, PI_2) + PI_2;
        if (end - start >= PI_2) sweep = PI_2;
    } else {
        sweep = end - start;
        if (sweep > 0) sweep = std::fmod(sweep, PI_2) - PI_2;
        if (start - end >= PI_2) sweep = -PI_2;
    }
    int n = geom::arcSegments(r, sweep);
    float sx = cx + std::cos(start) * r, sy = cy + std::sin(start) * r;
    if (path_.empty() || path_.back().closed) moveTo(sx, sy);
    else addPoint(sx, sy);
    for (int i = 1; i <= n; i++) {
        float a = start + sweep * i / n;
        addPoint(cx + std::cos(a) * r, cy + std::sin(a) * r);
    }
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::arcTo(float x1, float y1, float x2, float y2, float r) {
    Point p0 = last_;
    current();
    float a1 = p0.y - y1, b1 = p0.x - x1, a2 = y2 - y1, b2 = x2 - x1;
    float mm = std::fabs(a1 * b2 - b1 * a2);
    if (mm < 1.0e-8f || r == 0) {
        addPoint(x1, y1);
        tick_++;
        return *this;
    }
    float dd = a1 * a1 + b1 * b1, cc = a2 * a2 + b2 * b2, tt = a1 * a2 + b1 * b2;
    float k1 = r * std::sqrt(dd) / mm, k2 = r * std::sqrt(cc) / mm;
    float j1 = k1 * tt / dd, j2 = k2 * tt / cc;
    float cx = k1 * b2 + k2 * b1, cy = k1 * a2 + k2 * a1;
    float px = b1 * (k2 + j1), py = a1 * (k2 + j1), qx = b2 * (k1 + j2), qy = a2 * (k1 + j2);
    float startAngle = std::atan2(py - cy, px - cx), endAngle = std::atan2(qy - cy, qx - cx);
    return arc(cx + x1, cy + y1, r, startAngle, endAngle, b1 * a2 > b2 * a1);
}

GraphicsContext& GraphicsContext::closePath() {
    if (!path_.empty() && !path_.back().closed) {
        path_.back().closed = true;
        last_ = transform_.applyInverse(Point(path_.back().pts[0], path_.back().pts[1]));
    }
    tick_++;
    return *this;
}

GraphicsContext& GraphicsContext::rect(float x, float y, float w, float h) {
    addShape({x, y, x + w, y, x + w, y + h, x, y + h}, true, true);
    return *this;
}

GraphicsContext& GraphicsContext::roundRect(float x, float y, float w, float h, float r) {
    float mr = std::fmin(std::fabs(w), std::fabs(h)) / 2;
    if (r > mr) r = mr;
    if (r <= 0) return rect(x, y, w, h);
    std::vector<float> pts;
    int n = geom::arcSegments(r, PI / 2);
    auto corner = [&](float cx, float cy, float a0) {
        for (int i = 0; i <= n; i++) {
            float a = a0 + (PI / 2) * i / n;
            pts.push_back(cx + std::cos(a) * r);
            pts.push_back(cy + std::sin(a) * r);
        }
    };
    corner(x + w - r, y + r, -PI / 2);
    corner(x + w - r, y + h - r, 0);
    corner(x + r, y + h - r, PI / 2);
    corner(x + r, y + r, PI);
    addShape(static_cast<std::vector<float>&&>(pts), true, false);
    return *this;
}

GraphicsContext& GraphicsContext::ellipse(float x, float y, float rx, float ry) {
    int n = geom::arcSegments(std::fmax(rx, ry), PI_2);
    if (n < 8) n = 8;
    std::vector<float> pts;
    pts.reserve(n * 2);
    for (int i = 0; i < n; i++) {
        float a = PI_2 * i / n;
        pts.push_back(x + std::cos(a) * rx);
        pts.push_back(y + std::sin(a) * ry);
    }
    addShape(static_cast<std::vector<float>&&>(pts), true, false);
    return *this;
}

GraphicsContext& GraphicsContext::circle(float x, float y, float r) { return ellipse(x, y, r, r); }

GraphicsContext& GraphicsContext::poly(const std::vector<float>& points, bool close) {
    if (points.size() < 4) return *this;
    if (close) {
        std::vector<float> p = points;
        addShape(static_cast<std::vector<float>&&>(p), false, false);
    } else {
        moveTo(points[0], points[1]);
        for (size_t i = 2; i + 1 < points.size(); i += 2) addPoint(points[i], points[i + 1]);
    }
    return *this;
}

GraphicsContext& GraphicsContext::regularPoly(float x, float y, float r, int sides, float rotation) {
    if (sides < 3) sides = 3;
    std::vector<float> pts;
    float start = -PI / 2 + rotation;
    for (int i = 0; i < sides; i++) {
        float a = start + PI_2 * i / sides;
        pts.push_back(x + std::cos(a) * r);
        pts.push_back(y + std::sin(a) * r);
    }
    addShape(static_cast<std::vector<float>&&>(pts), true, false);
    return *this;
}

GraphicsContext& GraphicsContext::star(float x, float y, int points, float radius, float inner, float rotation) {
    if (points < 2) points = 2;
    if (inner < 0) inner = radius / 2;
    std::vector<float> pts;
    float start = -PI / 2 + rotation;
    int n = points * 2;
    for (int i = 0; i < n; i++) {
        float r = (i & 1) ? inner : radius;
        float a = start + PI * i / points;
        pts.push_back(x + std::cos(a) * r);
        pts.push_back(y + std::sin(a) * r);
    }
    addShape(static_cast<std::vector<float>&&>(pts), false, false);
    return *this;
}

// ---------------------------------------------------------------------------------------------

void GraphicsContext::addChunk(Texture* tex, uint32_t color, float alpha, size_t v0, size_t i0) {
    size_t v1 = positions.size() / 2, i1 = indices.size();
    if (v1 == v0 || i1 == i0) return;
    for (size_t k = v0; k < v1; k++) bounds.addPoint(positions[k * 2], positions[k * 2 + 1]);
    chunks.push_back(Chunk{tex, color, alpha, (uint32_t)v0, (uint32_t)(v1 - v0), (uint32_t)i0, (uint32_t)(i1 - i0)});
    version++;
}

void GraphicsContext::computeUvs(size_t v0, Texture* tex, const Matrix& m) {
    size_t v1 = positions.size() / 2;
    uvs.resize(v1 * 2);
    if (!tex) {
        for (size_t k = v0; k < v1; k++) { uvs[k * 2] = 0.5f; uvs[k * 2 + 1] = 0.5f; }
        return;
    }
    Matrix inv = m;
    inv.invert();
    float tw = tex->orig.width > 0 ? tex->orig.width : 1, th = tex->orig.height > 0 ? tex->orig.height : 1;
    if (tex->source && tex->source->repeatable() && tex->frame.width == (float)tex->source->width && !tex->rotate)
        tex->source->setStyle(tex->source->scaleMode, AddressMode::Repeat);
    for (size_t k = v0; k < v1; k++) {
        Point p = inv.apply(Point(positions[k * 2], positions[k * 2 + 1]));
        frameUv(tex->uvs, p.x / tw, p.y / th, uvs[k * 2], uvs[k * 2 + 1]);
    }
}

void GraphicsContext::fillPath(const std::vector<SubPath>& subs, const FillStyle& style, const std::vector<SubPath>* holes) {
    for (const SubPath& s : subs) {
        int n = (int)s.pts.size() / 2;
        if (n < 3) continue;
        size_t v0 = positions.size() / 2, i0 = indices.size();
        positions.insert(positions.end(), s.pts.begin(), s.pts.end());
        bool useHoles = holes && !holes->empty();
        if (s.convex && !useHoles) {
            for (int i = 1; i + 1 < n; i++) {
                indices.push_back((uint16_t)v0);
                indices.push_back((uint16_t)(v0 + i));
                indices.push_back((uint16_t)(v0 + i + 1));
            }
        } else {
            std::vector<std::vector<float>> hp;
            if (useHoles) {
                Polygon outer(s.pts);
                for (const SubPath& h : *holes)
                    if (h.pts.size() >= 6 && outer.contains(h.pts[0], h.pts[1])) {
                        hp.push_back(h.pts);
                        positions.insert(positions.end(), h.pts.begin(), h.pts.end());
                    }
            }
            geom::triangulate(s.pts, hp, indices, (uint16_t)v0);
        }
        computeUvs(v0, style.texture, style.matrix);
        addChunk(style.texture ? style.texture : Texture::WHITE(), style.color, style.alpha, v0, i0);
    }
}

void GraphicsContext::strokePath(const std::vector<SubPath>& subs, const StrokeStyle& style) {
    for (const SubPath& s : subs) {
        int n = (int)s.pts.size() / 2;
        if (n < 2) continue;
        size_t v0 = positions.size() / 2, i0 = indices.size();
        geom::buildLine(s.pts.data(), n, s.closed, style, positions, indices, (uint16_t)v0);
        computeUvs(v0, style.texture, Matrix());
        addChunk(style.texture ? style.texture : Texture::WHITE(), style.color, style.alpha, v0, i0);
    }
}

void GraphicsContext::finishPaint() {
    if (tick_ != 0) {
        lastPath_ = static_cast<std::vector<SubPath>&&>(path_);
        path_.clear();
        tick_ = 0;
    }
}

GraphicsContext& GraphicsContext::fill(const FillStyle& style) {
    bool first = chunks.empty();
    finishPaint();
    lastFillV_ = positions.size() / 2;
    lastFillI_ = indices.size();
    lastFillChunk_ = chunks.size();
    lastFill_ = style;
    lastFillPath_ = lastPath_;
    lastWasFill_ = true;
    fillPath(lastPath_, style, nullptr);
    singleRect_ = first && lastPath_.size() == 1 && lastPath_[0].rect && chunks.size() == 1;
    if (singleRect_) singleRectArea_ = bounds.rectangle();
    return *this;
}

GraphicsContext& GraphicsContext::stroke(const StrokeStyle& style) {
    finishPaint();
    lastWasFill_ = false;
    strokePath(lastPath_, style);
    singleRect_ = false;
    return *this;
}

GraphicsContext& GraphicsContext::cut() {
    if (!lastWasFill_ || path_.empty()) {
        path_.clear();
        tick_ = 0;
        return *this;
    }
    positions.resize(lastFillV_ * 2);
    uvs.resize(lastFillV_ * 2);
    indices.resize(lastFillI_);
    chunks.resize(lastFillChunk_);
    bounds.clear();
    for (size_t k = 0; k < positions.size() / 2; k++) bounds.addPoint(positions[k * 2], positions[k * 2 + 1]);
    std::vector<SubPath> holes = static_cast<std::vector<SubPath>&&>(path_);
    path_.clear();
    tick_ = 0;
    fillPath(lastFillPath_, lastFill_, &holes);
    singleRect_ = false;
    version++;
    return *this;
}

GraphicsContext& GraphicsContext::texture(Texture* t, uint32_t tint, float dx, float dy, float dw, float dh) {
    if (!t) return *this;
    if (dw < 0) dw = t->orig.width;
    if (dh < 0) dh = t->orig.height;
    size_t v0 = positions.size() / 2, i0 = indices.size();
    float pts[8] = {dx, dy, dx + dw, dy, dx + dw, dy + dh, dx, dy + dh};
    for (int i = 0; i < 4; i++) {
        Point p = transform_.apply(Point(pts[i * 2], pts[i * 2 + 1]));
        positions.push_back(p.x);
        positions.push_back(p.y);
    }
    uvs.resize(v0 * 2);
    const TextureUvs& u = t->uvs;
    float uv[8] = {u.x0, u.y0, u.x1, u.y1, u.x2, u.y2, u.x3, u.y3};
    uvs.insert(uvs.end(), uv, uv + 8);
    uint16_t b = (uint16_t)v0;
    uint16_t q[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
    indices.insert(indices.end(), q, q + 6);
    addChunk(t, tint, 1, v0, i0);
    singleRect_ = false;
    return *this;
}

GraphicsContext& GraphicsContext::translateTransform(float x, float y) {
    Matrix m(1, 0, 0, 1, x, y);
    transform_.append(m);
    return *this;
}

GraphicsContext& GraphicsContext::rotateTransform(float angle) {
    Matrix m(std::cos(angle), std::sin(angle), -std::sin(angle), std::cos(angle), 0, 0);
    transform_.append(m);
    return *this;
}

GraphicsContext& GraphicsContext::scaleTransform(float x, float y) {
    Matrix m(x, 0, 0, y, 0, 0);
    transform_.append(m);
    return *this;
}

GraphicsContext& GraphicsContext::save() {
    transformStack_.push_back(transform_);
    return *this;
}

GraphicsContext& GraphicsContext::restore() {
    if (!transformStack_.empty()) {
        transform_ = transformStack_.back();
        transformStack_.pop_back();
    }
    return *this;
}

GraphicsContext& GraphicsContext::clear() {
    positions.clear();
    uvs.clear();
    indices.clear();
    chunks.clear();
    bounds.clear();
    path_.clear();
    lastPath_.clear();
    lastFillPath_.clear();
    tick_ = 0;
    lastWasFill_ = false;
    singleRect_ = false;
    transform_.identity();
    transformStack_.clear();
    last_ = Point(0, 0);
    version++;
    return *this;
}

bool GraphicsContext::isSingleRect(Rectangle& out) const {
    if (!singleRect_ || chunks.size() != 1) return false;
    out = singleRectArea_;
    return true;
}

bool GraphicsContext::containsPoint(float x, float y) const {
    if (bounds.isEmpty() || x < bounds.minX || x > bounds.maxX || y < bounds.minY || y > bounds.maxY) return false;
    for (const Chunk& c : chunks) {
        for (uint32_t i = 0; i + 2 < c.icount; i += 3) {
            const uint16_t* t = &indices[c.istart + i];
            Triangle tri(positions[t[0] * 2], positions[t[0] * 2 + 1], positions[t[1] * 2], positions[t[1] * 2 + 1],
                         positions[t[2] * 2], positions[t[2] * 2 + 1]);
            if (tri.contains(x, y)) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------

void Graphics::_render(RenderContext& ctx) {
    const GraphicsContext& g = context();
    if (g.chunks.empty()) return;
    const Matrix& m = worldTransform;
    const float* pos = g.positions.data();
    const float* uv = g.uvs.data();
    const uint16_t* gi = g.indices.data();
    for (const Chunk& c : g.chunks) {
        if (!c.texture || !c.texture->source) continue;
        uint32_t color = packVertexColor(multiplyColors(c.color, worldTint), c.alpha * worldAlpha);
        uint16_t* idx;
        uint16_t base;
        Vertex* v = ctx.batcher.reserve(ctx.state(c.texture->source, worldBlend), c.vcount, c.icount, &idx, &base);
        const float* p = pos + c.vstart * 2;
        const float* t = uv + c.vstart * 2;
        if (roundPixels) {
            for (uint32_t k = 0; k < c.vcount; k++) {
                float lx = p[k * 2], ly = p[k * 2 + 1];
                v[k].x = std::floor(m.a * lx + m.c * ly + m.tx + 0.5f);
                v[k].y = std::floor(m.b * lx + m.d * ly + m.ty + 0.5f);
                v[k].u = t[k * 2];
                v[k].v = t[k * 2 + 1];
                v[k].color = color;
            }
        } else {
            for (uint32_t k = 0; k < c.vcount; k++) {
                float lx = p[k * 2], ly = p[k * 2 + 1];
                v[k].x = m.a * lx + m.c * ly + m.tx;
                v[k].y = m.b * lx + m.d * ly + m.ty;
                v[k].u = t[k * 2];
                v[k].v = t[k * 2 + 1];
                v[k].color = color;
            }
        }
        const uint16_t* src = gi + c.istart;
        int delta = (int)base - (int)c.vstart;
        for (uint32_t k = 0; k < c.icount; k++) idx[k] = (uint16_t)(src[k] + delta);
    }
}

void Graphics::_addOwnBounds(Bounds& b, const Matrix& m) {
    const GraphicsContext& g = context();
    if (g.bounds.isEmpty()) return;
    b.addFrame(g.bounds.minX, g.bounds.minY, g.bounds.maxX, g.bounds.maxY, m);
}

}  // namespace two

// TwoDS - Mesh, MeshSimple, MeshPlane, MeshRope.
#include "two/mesh.h"
#include <cmath>
#include "two/renderer.h"
#include "two/sprite.h"

namespace two {

Bounds MeshGeometry::getLocalBounds() const {
    Bounds b;
    for (size_t i = 0; i + 1 < positions.size(); i += 2) b.addPoint(positions[i], positions[i + 1]);
    return b;
}

Mesh::Mesh(MeshGeometry* g, Texture* t, bool owns)
    : geometry_(g ? g : new MeshGeometry()), texture_(t ? t : Texture::WHITE()), ownsGeometry_(g ? owns : true) {}

Mesh::~Mesh() {
    if (ownsGeometry_) delete geometry_;
}

void Mesh::_render(RenderContext& ctx) {
    beforeRender();
    MeshGeometry& g = *geometry_;
    TextureSource* src = texture_->source;
    uint32_t nv = (uint32_t)(g.positions.size() / 2);
    if (!src || nv < 3) return;
    uint32_t ni = g.indices.empty() ? nv - nv % 3 : (uint32_t)g.indices.size();
    if (nv > 65535 || ni == 0) return;
    const Matrix& m = worldTransform;
    uint32_t base = packVertexColor(worldTint, worldAlpha);
    bool colors = g.colors.size() >= nv;
    bool alphas = g.alphas.size() >= nv;
    bool hasUv = g.uvs.size() >= nv * 2;
    const TextureUvs& tu = texture_->uvs;
    // frame mapping: u, v in [0, 1] -> texture uvs (axis aligned fast path when not rotated)
    bool simple = texture_->rotate == 0;
    float u0 = tu.x0, v0 = tu.y0, du = tu.x1 - tu.x0, dv = tu.y3 - tu.y0;
    uint16_t* idx;
    uint16_t b;
    Vertex* v = ctx.batcher.reserve(ctx.state(src, worldBlend, shader), nv, ni, &idx, &b);
    const float* p = g.positions.data();
    for (uint32_t k = 0; k < nv; k++) {
        float lx = p[k * 2], ly = p[k * 2 + 1];
        float wx = m.a * lx + m.c * ly + m.tx, wy = m.b * lx + m.d * ly + m.ty;
        if (roundPixels) { wx = std::floor(wx + 0.5f); wy = std::floor(wy + 0.5f); }
        v[k].x = wx;
        v[k].y = wy;
        float s = hasUv ? g.uvs[k * 2] : 0, t = hasUv ? g.uvs[k * 2 + 1] : 0;
        if (simple) {
            v[k].u = u0 + s * du;
            v[k].v = v0 + t * dv;
        } else {
            frameUv(tu, s, t, v[k].u, v[k].v);
        }
        if (alphas)
            v[k].color = packVertexColor(colors ? multiplyColors(g.colors[k] & 0xFFFFFF, worldTint) : worldTint, worldAlpha * g.alphas[k]);
        else
            v[k].color = colors ? packVertexColor(multiplyColors(g.colors[k] & 0xFFFFFF, worldTint), worldAlpha) : base;
    }
    if (g.indices.empty()) {
        for (uint32_t k = 0; k < ni; k++) idx[k] = (uint16_t)(b + k);
    } else {
        const uint16_t* src16 = g.indices.data();
        for (uint32_t k = 0; k < ni; k++) idx[k] = (uint16_t)(b + src16[k]);
    }
}

void Mesh::_addOwnBounds(Bounds& b, const Matrix& m) {
    const auto& p = geometry_->positions;
    for (size_t i = 0; i + 1 < p.size(); i += 2) b.addPoint(m.a * p[i] + m.c * p[i + 1] + m.tx, m.b * p[i] + m.d * p[i + 1] + m.ty);
}

bool Mesh::_containsOwn(float x, float y) {
    const auto& p = geometry_->positions;
    const auto& ix = geometry_->indices;
    size_t n = ix.empty() ? p.size() / 2 : ix.size();
    for (size_t i = 0; i + 2 < n; i += 3) {
        size_t a = ix.empty() ? i : ix[i], b = ix.empty() ? i + 1 : ix[i + 1], c = ix.empty() ? i + 2 : ix[i + 2];
        Triangle t(p[a * 2], p[a * 2 + 1], p[b * 2], p[b * 2 + 1], p[c * 2], p[c * 2 + 1]);
        if (t.contains(x, y)) return true;
    }
    return false;
}

MeshSimple::MeshSimple(Texture* t, std::vector<float> vertices, std::vector<float> uvs, std::vector<uint16_t> indices)
    : Mesh(new MeshGeometry(), t, true) {
    geometry_->positions = static_cast<std::vector<float>&&>(vertices);
    geometry_->uvs = static_cast<std::vector<float>&&>(uvs);
    geometry_->indices = static_cast<std::vector<uint16_t>&&>(indices);
}

MeshPlane::MeshPlane(Texture* t, int vx, int vy) : Mesh(new MeshGeometry(), t, true), vx_(vx < 2 ? 2 : vx), vy_(vy < 2 ? 2 : vy) {
    float w = texture_->orig.width, h = texture_->orig.height;
    auto& g = *geometry_;
    for (int j = 0; j < vy_; j++)
        for (int i = 0; i < vx_; i++) {
            float s = (float)i / (vx_ - 1), tt = (float)j / (vy_ - 1);
            g.positions.push_back(s * w);
            g.positions.push_back(tt * h);
            g.uvs.push_back(s);
            g.uvs.push_back(tt);
        }
    for (int j = 0; j < vy_ - 1; j++)
        for (int i = 0; i < vx_ - 1; i++) {
            uint16_t a = (uint16_t)(j * vx_ + i), b = (uint16_t)(a + 1), c = (uint16_t)(a + vx_), d = (uint16_t)(c + 1);
            uint16_t q[6] = {a, b, d, a, d, c};
            g.indices.insert(g.indices.end(), q, q + 6);
        }
}

MeshRope::MeshRope(Texture* t, std::vector<Point> pts, float textureScale_)
    : Mesh(new MeshGeometry(), t, true), points(static_cast<std::vector<Point>&&>(pts)), textureScale(textureScale_) {
    width = texture_->orig.height;
    beforeRender();
}

void MeshRope::beforeRender() {
    auto& g = *geometry_;
    size_t n = points.size();
    if (n < 2) { g.positions.clear(); g.indices.clear(); return; }
    g.positions.resize(n * 4);
    g.uvs.resize(n * 4);
    if (g.indices.size() != (n - 1) * 6) {
        g.indices.resize((n - 1) * 6);
        for (size_t i = 0; i + 1 < n; i++) {
            uint16_t a = (uint16_t)(i * 2);
            uint16_t q[6] = {a, (uint16_t)(a + 1), (uint16_t)(a + 2), (uint16_t)(a + 1), (uint16_t)(a + 3), (uint16_t)(a + 2)};
            for (int k = 0; k < 6; k++) g.indices[i * 6 + k] = q[k];
        }
    }
    float total = 0;
    float texW = texture_->orig.width > 0 ? texture_->orig.width : 1;
    for (size_t i = 0; i < n; i++) {
        if (i > 0) total += std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y);
        const Point& prev = points[i > 0 ? i - 1 : 0];
        const Point& next = points[i + 1 < n ? i + 1 : n - 1];
        float dx = next.x - prev.x, dy = next.y - prev.y, l = std::sqrt(dx * dx + dy * dy);
        float px = l > 0 ? -dy / l : 0, py = l > 0 ? dx / l : 1;
        float hw = width * 0.5f;
        g.positions[i * 4] = points[i].x + px * hw;
        g.positions[i * 4 + 1] = points[i].y + py * hw;
        g.positions[i * 4 + 2] = points[i].x - px * hw;
        g.positions[i * 4 + 3] = points[i].y - py * hw;
        float u = textureScale > 0 ? total / (texW * textureScale) : (float)i / (n - 1);
        g.uvs[i * 4] = u;
        g.uvs[i * 4 + 1] = 0;
        g.uvs[i * 4 + 2] = u;
        g.uvs[i * 4 + 3] = 1;
    }
    if (textureScale > 0 && texture_->source && texture_->source->repeatable())
        texture_->source->setStyle(texture_->source->scaleMode, AddressMode::Repeat);
    g.update();
}

}  // namespace two

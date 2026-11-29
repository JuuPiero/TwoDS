// TwoDS - ParticleContainer, Culler.
#include "two/particles.h"
#include <cmath>
#include "two/renderer.h"

namespace two {

ParticleContainer::ParticleContainer(Texture* t, size_t reserve) : texture(t ? t : Texture::WHITE()) {
    particles.reserve(reserve);
}

void ParticleContainer::_render(RenderContext& ctx) {
    size_t n = particles.size();
    if (!n || !texture || !texture->source) return;
    const Matrix& m = worldTransform;
    DrawState st = ctx.state(texture->source, worldBlend);
    const float ga = worldAlpha;
    const uint32_t gt = worldTint;
    const bool round = roundPixels;
    // in chunks: one reserve per chunk keeps the batcher call count low
    const size_t chunk = 1024;
    for (size_t first = 0; first < n; first += chunk) {
        size_t count = n - first < chunk ? n - first : chunk;
        uint16_t* idx;
        uint16_t base;
        Vertex* v = ctx.batcher.reserve(st, (uint32_t)count * 4, (uint32_t)count * 6, &idx, &base);
        for (size_t i = 0; i < count; i++) {
            const Particle& p = particles[first + i];
            const Texture* t = p.texture ? p.texture : texture;
            float w = t->orig.width * p.scaleX, h = t->orig.height * p.scaleY;
            float x0 = -p.anchorX * w, y0 = -p.anchorY * h, x1 = x0 + w, y1 = y0 + h;
            // local particle transform (rotation about its position) then the container's
            float a, b, c, d;
            if (p.rotation != 0) {
                float cs = std::cos(p.rotation), sn = std::sin(p.rotation);
                a = m.a * cs + m.c * sn;
                b = m.b * cs + m.d * sn;
                c = -m.a * sn + m.c * cs;
                d = -m.b * sn + m.d * cs;
            } else {
                a = m.a; b = m.b; c = m.c; d = m.d;
            }
            float tx = m.a * p.x + m.c * p.y + m.tx, ty = m.b * p.x + m.d * p.y + m.ty;
            float ax0 = a * x0, ax1 = a * x1, bx0 = b * x0, bx1 = b * x1;
            float cy0 = c * y0 + tx, cy1 = c * y1 + tx, dy0 = d * y0 + ty, dy1 = d * y1 + ty;
            Vertex* q = v + i * 4;
            q[0].x = ax0 + cy0; q[0].y = bx0 + dy0;
            q[1].x = ax1 + cy0; q[1].y = bx1 + dy0;
            q[2].x = ax1 + cy1; q[2].y = bx1 + dy1;
            q[3].x = ax0 + cy1; q[3].y = bx0 + dy1;
            if (round)
                for (int k = 0; k < 4; k++) { q[k].x = std::floor(q[k].x + 0.5f); q[k].y = std::floor(q[k].y + 0.5f); }
            const TextureUvs& u = t->uvs;
            q[0].u = u.x0; q[0].v = u.y0;
            q[1].u = u.x1; q[1].v = u.y1;
            q[2].u = u.x2; q[2].v = u.y2;
            q[3].u = u.x3; q[3].v = u.y3;
            uint32_t col = packVertexColor(gt == 0xFFFFFF ? p.tint : multiplyColors(p.tint, gt), p.alpha * ga);
            q[0].color = q[1].color = q[2].color = q[3].color = col;
            Batcher::writeQuadIndices(idx + i * 6, (uint16_t)(base + i * 4));
        }
        ctx.stats.quads += (uint32_t)count;
    }
}

void ParticleContainer::_addOwnBounds(Bounds& b, const Matrix& m) {
    if (hasBoundsArea) {
        b.addFrame(boundsArea.x, boundsArea.y, boundsArea.x + boundsArea.width, boundsArea.y + boundsArea.height, m);
        return;
    }
    for (const Particle& p : particles) {
        const Texture* t = p.texture ? p.texture : texture;
        float w = t->orig.width * std::fabs(p.scaleX), h = t->orig.height * std::fabs(p.scaleY);
        float r = (p.rotation != 0) ? std::sqrt(w * w + h * h) : 0;
        if (r > 0) b.addFrame(p.x - r, p.y - r, p.x + r, p.y + r, m);
        else b.addFrame(p.x - p.anchorX * w, p.y - p.anchorY * h, p.x + (1 - p.anchorX) * w, p.y + (1 - p.anchorY) * h, m);
    }
}

// ---------------------------------------------------------------------------------------------

Culler& Culler::shared() {
    static Culler c;
    return c;
}

static void cullRecursive(Container* c, const Rectangle& view) {
    if (!c->visible) return;
    if (c->cullable) {
        Rectangle b = c->getBounds();
        c->culled = !(b.width > 0 && b.height > 0 && b.intersects(view));
        if (c->culled) return;
    } else {
        c->culled = false;
    }
    if (c->cullableChildren)
        for (Container* ch : c->children) cullRecursive(ch, view);
}

void Culler::cull(Container* container, const Rectangle& view, bool skipUpdateTransform) {
    if (!skipUpdateTransform) container->updateTransform();
    cullRecursive(container, view);
}

}  // namespace two

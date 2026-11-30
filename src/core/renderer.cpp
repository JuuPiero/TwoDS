// TwoDS - Renderer.
#include "two/renderer.h"
#include <cmath>
#include <cstring>
#include "two/graphics.h"
#include "two/platform.h"
#include "two/sprite.h"

namespace two {

Renderer::Renderer() { ctx.renderer = this; }

Renderer::~Renderer() { releaseResources(); }

void Renderer::releaseResources() {
    for (RenderTexture* rt : filterPool_) rt->destroy(true);
    filterPool_.clear();
}

void Renderer::init(Device* d, const RendererOptions& o) {
    device = d;
    setCurrentDevice(d);
    roundPixels = o.roundPixels;
}

void Renderer::beginFrame() {
    if (inFrame_) return;
    ctx.stats.reset();
    device->beginFrame();
    ctx.batcher.begin(device, &ctx.stats);
    inFrame_ = true;
}

void Renderer::endFrame() {
    if (!inFrame_) return;
    ctx.batcher.flush();
    device->endFrame();
    lastFrame = ctx.stats;
    inFrame_ = false;
    device->present();
}

void Renderer::bindTarget(const RenderTargetDesc& t) {
    ctx.batcher.flush();
    target_ = t;
    device->beginTarget(t);
    ctx.view = t.view;
    targetHasStencil_ = true;
    if (t.texture) {
        // render textures created without stencil fall back to scissor masks
        targetHasStencil_ = t.texture->rtStencil;
    }
    ctx.stats.passes++;
}

void Renderer::render(Container* container, const RenderOptions& o) {
    if (!container) return;
    if (!inFrame_) beginFrame();
    RenderTargetDesc t;
    if (o.target) {
        TextureSource* s = o.target->source;
        t.texture = s;
        t.width = (int)s->width;
        t.height = (int)s->height;
    } else {
        t.screen = o.screen;
        t.eye = o.eye;
        t.width = o.screen == 1 ? 320 : 400;
        t.height = 240;
    }
    t.view = Rectangle(0, 0, (float)t.width, (float)t.height);
    bindTarget(t);
    currentEye = o.eye;
    hasScissor_ = false;
    stencilLevel_ = 0;
    stencilRef_ = 0;
    masks_.clear();
    viewOffset_ = 0;
    device->setScissor(nullptr);
    device->setStencil(StencilMode::Off, 0);
    device->setViewOffset(0);
    if (o.clear) device->clear(true, o.clearColor, o.clearAlpha, true);

    // root parent transform: id 1 = identity (same as Container::updateTransform for roots)
    uint32_t rootId = 1;
    Matrix m;
    if (o.transform && !o.transform->isIdentity()) {
        m = *o.transform;
        if (rootWorldId_ == 0 || std::memcmp(&m, &rootMatrix_, sizeof(Matrix)) != 0) {
            rootMatrix_ = m;
            rootWorldId_ = Container::nextWorldId();
        }
        rootId = rootWorldId_;
    }
    renderRoot_ = container;
    renderRootMatrix_ = m;
    renderRootId_ = rootId;
    renderNode(container, m, rootId, 1.0f, 0xFFFFFF, BlendMode::Normal);
    ctx.batcher.flush();
    renderRoot_ = nullptr;
}

void Renderer::updateUnderRoot(Container* c) {
    if (c->parent) {
        updateUnderRoot(c->parent);
        c->_updateWorld(c->parent->worldTransform, c->parent->_worldId());
    } else if (c == renderRoot_) {
        c->_updateWorld(renderRootMatrix_, renderRootId_);
    } else {
        c->updateTransform();
    }
}

void Renderer::renderNode(Container* c, const Matrix& pw, uint32_t pwid, float palpha, uint32_t ptint, BlendMode pblend) {
    if (!c->visible || c->maskUsers_ > 0) return;  // masks are drawn by the containers using them
    c->_updateWorld(pw, pwid);
    if (!c->renderable) return;
    float a = palpha * c->alpha;
    if (a <= 0.0f) return;
    c->worldAlpha = a;
    c->worldTint = c->tint == 0xFFFFFF ? ptint : multiplyColors(ptint, c->tint);
    c->worldBlend = c->blendMode == BlendMode::Inherit ? pblend : c->blendMode;
    if (c->onRender) c->onRender();

    if (c->cullable) {
        Bounds b;
        if (c->hasCullArea) {
            const Rectangle& r = c->cullArea;
            b.addFrame(r.x, r.y, r.x + r.width, r.y + r.height, c->worldTransform);
        } else {
            c->addBoundsRecursive(b, c->worldTransform, false);
        }
        const Rectangle& v = ctx.view;
        float off = viewOffset_;
        c->culled = b.isEmpty() || b.maxX + off < v.x || b.minX + off > v.x + v.width || b.maxY < v.y ||
                    b.minY > v.y + v.height;
    }
    if (c->culled) {
        ctx.stats.culled++;
        return;
    }

    float depthShift = 0;
    if (c->depth3D != 0 && stereoSlider > 0) {
        ctx.batcher.flush();
        depthShift = (currentEye == 0 ? 1.0f : -1.0f) * c->depth3D * stereoSlider;
        viewOffset_ += depthShift;
        device->setViewOffset(viewOffset_);
    }

    bool filtered = false;
    for (Filter* f : c->filters) filtered |= f && f->enabled;
    if (filtered) {
        renderFiltered(c);
    } else {
        Container* m = c->mask_;
        if (m) pushMask(m, c->maskInverse_);
        renderContent(c);
        if (m) popMask(m);
    }

    if (depthShift != 0) {
        ctx.batcher.flush();
        viewOffset_ -= depthShift;
        device->setViewOffset(viewOffset_);
    }
}

// A plain leaf Sprite (see Container::fastSprite_): the same result as renderNode + Sprite::_render
// without virtual calls, the filter / mask / culling / stereo branches or the per-sprite vertex
// cache (recomputing 4 corners is cheaper than validating and copying the cache, and keeps the
// sprite's tail cache lines untouched).
TWO_ALWAYS_INLINE void Renderer::renderSpriteFast(Sprite* s, const Matrix& pw, uint32_t pwid, bool pwIdentity, float palpha,
                                       uint32_t ptint, BlendMode pblend) {
    if (!s->visible) return;
    s->_updateWorld(pw, pwid, pwIdentity);
    if (!s->renderable) return;
    float a = palpha * s->alpha;
    if (a <= 0.0f) return;
    s->worldAlpha = a;
    uint32_t tint = s->tint == 0xFFFFFF ? ptint : multiplyColors(ptint, s->tint);
    s->worldTint = tint;
    BlendMode blend = s->blendMode == BlendMode::Inherit ? pblend : s->blendMode;
    s->worldBlend = blend;
    if (s->culled) {  // set by a Culler
        ctx.stats.culled++;
        return;
    }
    Texture* t = s->texture_;
    ctx.stats.objects++;
    if (!t->source) return;
    if (s->roundPixels || roundPixels) {  // rare: the cached path rounds
        s->Sprite::_render(ctx);
        return;
    }
    float x0, y0, x1, y1;
    s->localQuad(x0, y0, x1, y1);
    const Matrix& m = s->worldTransform;
    float xy[8];
    if (m.b == 0.0f && m.c == 0.0f) {  // axis-aligned (no rotation / skew): half the multiplies
        float l = m.a * x0 + m.tx, r = m.a * x1 + m.tx, tp = m.d * y0 + m.ty, bt = m.d * y1 + m.ty;
        xy[0] = l; xy[1] = tp; xy[2] = r; xy[3] = tp;
        xy[4] = r; xy[5] = bt; xy[6] = l; xy[7] = bt;
    } else {
        float ax0 = m.a * x0, ax1 = m.a * x1, by0 = m.b * x0, by1 = m.b * x1;
        float cy0 = m.c * y0 + m.tx, cy1 = m.c * y1 + m.tx, dy0 = m.d * y0 + m.ty, dy1 = m.d * y1 + m.ty;
        xy[0] = ax0 + cy0; xy[1] = by0 + dy0;
        xy[2] = ax1 + cy0; xy[3] = by1 + dy0;
        xy[4] = ax1 + cy1; xy[5] = by1 + dy1;
        xy[6] = ax0 + cy1; xy[7] = by0 + dy1;
    }
    ctx.batcher.quad(ctx.state(t->source, blend, s->shader), xy, t->uvs, packVertexColor(tint, a));
}

void Renderer::renderContent(Container* c) {
    if (c->_hasContent()) {
        c->_render(ctx);
        ctx.stats.objects++;
    }
    if (c->children.empty()) return;
    c->_sortIfNeeded();
    const Matrix& wt = c->worldTransform;
    uint32_t wid = c->worldId_;
    float a = c->worldAlpha;
    uint32_t tint = c->worldTint;
    BlendMode blend = c->worldBlend;
    const bool identity = wt.a == 1.0f && wt.b == 0.0f && wt.c == 0.0f && wt.d == 1.0f && wt.tx == 0.0f && wt.ty == 0.0f;
    // index loop: children may not change during rendering, but stay safe if they grow
    for (size_t i = 0; i < c->children.size(); i++) {
        Container* ch = c->children[i];
        if (ch->fastSprite_ && !ch->cullable && ch->mask_ == nullptr && ch->maskUsers_ == 0 && ch->depth3D == 0.0f &&
            ch->children.empty() && ch->filters.empty() && !ch->onRender)
            renderSpriteFast(static_cast<Sprite*>(ch), wt, wid, identity, a, tint, blend);
        else
            renderNode(ch, wt, wid, a, tint, blend);
    }
}

// ---------------------------------------------------------------------------------------------
// Masks

bool Renderer::scissorRectOf(Container* m, Rectangle& out) {
    // only Graphics masks with one rectangle and no children can be a scissor
    if (!m->children.empty()) return false;
    GraphicsContext* g = m->_asGraphics();
    if (!g) return false;
    Rectangle local;
    if (!g->isSingleRect(local)) return false;
    updateUnderRoot(m);
    const Matrix& w = m->worldTransform;
    if (!w.isAxisAligned()) return false;
    Bounds b;
    b.addFrame(local.x, local.y, local.x + local.width, local.y + local.height, w);
    out = b.rectangle();
    return true;
}

Rectangle Renderer::worldToTarget(const Rectangle& r) const {
    const Rectangle& v = target_.view;
    float sx = target_.width / v.width, sy = target_.height / v.height;
    return Rectangle((r.x - v.x + viewOffset_) * sx, (r.y - v.y) * sy, r.width * sx, r.height * sy);
}

void Renderer::applyStencilTest() {
    device->setStencil(stencilLevel_ ? StencilMode::Test : StencilMode::Off, (uint8_t)stencilRef_);
}

void Renderer::pushMask(Container* m, bool inverse) {
    ctx.batcher.flush();
    MaskEntry e{false, hasScissor_, scissor_, stencilRef_};
    Rectangle r;
    bool scissor = !inverse && scissorRectOf(m, r);
    if (!scissor && !targetHasStencil_) {
        // no stencil buffer: clip to the mask's bounds (an inverse mask is then ignored)
        r = m->getBounds();
        scissor = !inverse;
        static bool warned = false;
        if (!warned) {
            warned = true;
            log("TwoDS: stencil mask on a target without stencil, using its bounds as a scissor\n");
        }
        if (inverse) {
            e.scissor = true;  // nothing to undo but the entry
            masks_.push_back(e);
            return;
        }
    }
    if (scissor) {
        Rectangle t = worldToTarget(r);
        // whole pixels (scissor boxes are integer)
        float x0 = std::floor(t.x + 0.5f), y0 = std::floor(t.y + 0.5f);
        float x1 = std::floor(t.x + t.width + 0.5f), y1 = std::floor(t.y + t.height + 0.5f);
        t = Rectangle(x0, y0, x1 - x0, y1 - y0);
        if (hasScissor_) t.fit(scissor_);
        scissor_ = t;
        hasScissor_ = true;
        device->setScissor(&scissor_);
        e.scissor = true;
    } else {
        // the mask's shape: visible pixels (== ref) become ref + 1
        device->setStencil(StencilMode::WriteIncr, (uint8_t)stencilRef_);
        drawMaskGeometry(m);
        stencilLevel_++;
        // inside: draw on ref + 1; inverse: on the pixels the shape did not cover (still == ref)
        if (!inverse) stencilRef_ = e.prevStencilRef + 1;
        applyStencilTest();
    }
    masks_.push_back(e);
}

void Renderer::popMask(Container* m) {
    ctx.batcher.flush();
    if (masks_.empty()) return;
    MaskEntry e = masks_.back();
    masks_.pop_back();
    if (e.scissor) {
        hasScissor_ = e.hadScissor;
        scissor_ = e.prevScissor;
        device->setScissor(hasScissor_ ? &scissor_ : nullptr);
    } else {
        // undo the shape's increment (its pixels are prevRef + 1)
        device->setStencil(StencilMode::WriteDecr, (uint8_t)(e.prevStencilRef + 1));
        drawMaskGeometry(m);
        stencilLevel_--;
        stencilRef_ = e.prevStencilRef;
        applyStencilTest();
    }
}

void Renderer::drawMaskGeometry(Container* m) {
    if (m->parent) updateUnderRoot(m->parent);
    ctx.maskWriting = true;
    ctx.maskAlphaRef = m->maskAlphaCutoff;
    const Matrix& pw = m->parent ? m->parent->worldTransform : Matrix::IDENTITY;
    uint32_t pid = m->parent ? m->parent->worldId_ : 1;
    renderMaskNode(m, pw, pid);
    ctx.batcher.flush();
    ctx.maskWriting = false;
}

void Renderer::renderMaskNode(Container* c, const Matrix& pw, uint32_t pwid) {
    c->_updateWorld(pw, pwid);
    c->worldAlpha = 1;
    c->worldTint = 0xFFFFFF;
    c->worldBlend = BlendMode::Normal;
    if (c->_hasContent()) c->_render(ctx);
    for (Container* ch : c->children)
        if (ch->visible) renderMaskNode(ch, c->worldTransform, c->worldId_);
}

// ---------------------------------------------------------------------------------------------
// Filters

RenderTexture* Renderer::acquireFilterTexture(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 1024) w = 1024;
    if (h > 1024) h = 1024;
    uint32_t aw = nextPow2((uint32_t)w), ah = nextPow2((uint32_t)h);
    int best = -1;
    for (size_t i = 0; i < filterPool_.size(); i++) {
        TextureSource* s = filterPool_[i]->source;
        if (s->allocWidth == aw && s->allocHeight == ah) { best = (int)i; break; }
    }
    RenderTexture* rt;
    if (best >= 0) {
        rt = filterPool_[best];
        filterPool_.erase(filterPool_.begin() + best);
    } else {
        RenderTextureOptions o;
        o.width = w;
        o.height = h;
        o.label = "filter";
        rt = RenderTexture::create(o);
    }
    rt->source->width = (uint32_t)w;
    rt->source->height = (uint32_t)h;
    rt->frame = Rectangle(0, 0, (float)w, (float)h);
    rt->orig = rt->frame;
    rt->updateUvs();
    return rt;
}

void Renderer::releaseFilterTexture(RenderTexture* rt) {
    if (rt) filterPool_.push_back(rt);
}

void Renderer::drawTexturedQuad(TextureSource* src, const TextureUvs& uvs, const Rectangle& dst,
                                const CombinerProgram* prog, BlendMode blend, uint32_t tint, float alpha,
                                uint8_t colorMask) {
    DrawState s;
    s.texture = src;
    s.program = prog;
    s.blend = blend;
    s.colorMask = colorMask;
    float x1 = dst.x + dst.width, y1 = dst.y + dst.height;
    float xy[8] = {dst.x, dst.y, x1, dst.y, x1, y1, dst.x, y1};
    ctx.batcher.quad(s, xy, uvs, packVertexColor(tint, alpha));
}

void Renderer::renderFiltered(Container* c) {
    ctx.batcher.flush();
    Bounds b;
    c->addBoundsRecursive(b, c->worldTransform, false);
    if (b.isEmpty()) return;
    float pad = 0;
    for (Filter* f : c->filters)
        if (f && f->enabled && f->padding > pad) pad = f->padding;
    Rectangle area(std::floor(b.minX - pad), std::floor(b.minY - pad), 0, 0);
    area.width = std::ceil(b.maxX + pad) - area.x;
    area.height = std::ceil(b.maxY + pad) - area.y;
    Rectangle view = target_.view;
    view.x -= viewOffset_;
    view.pad(pad, pad);
    area.fit(view);
    if (area.width < 1 || area.height < 1) return;
    if (area.width > 1024) area.width = 1024;
    if (area.height > 1024) area.height = 1024;
    int w = (int)area.width, h = (int)area.height;

    // 1. content -> render texture covering `area`
    TargetState saved{target_, hasScissor_, scissor_, stencilLevel_, stencilRef_, viewOffset_};
    auto masksSaved = masks_.size();
    RenderTexture* input = acquireFilterTexture(w, h);
    RenderTargetDesc d;
    d.texture = input->source;
    d.width = w;
    d.height = h;
    d.view = area;
    auto enter = [&](const RenderTargetDesc& t) {
        bindTarget(t);
        hasScissor_ = false;
        stencilLevel_ = 0;
        stencilRef_ = 0;
        viewOffset_ = 0;
        device->setScissor(nullptr);
        device->setStencil(StencilMode::Off, 0);
        device->setViewOffset(0);
        device->clear(true, 0, 0, true);
    };
    auto leave = [&]() {
        bindTarget(saved.target);
        hasScissor_ = saved.hasScissor;
        scissor_ = saved.scissor;
        stencilLevel_ = saved.stencilLevel;
        stencilRef_ = saved.stencilRef;
        viewOffset_ = saved.viewOffset;
        device->setScissor(hasScissor_ ? &scissor_ : nullptr);
        applyStencilTest();
        device->setViewOffset(viewOffset_);
    };
    // content is drawn at its world position (viewOffset handled by the final quad)
    enter(d);
    Container* m = c->mask_;
    if (m) pushMask(m, c->maskInverse_);
    renderContent(c);
    if (m) popMask(m);
    ctx.batcher.flush();
    masks_.resize(masksSaved);

    // 2. filter chain
    int lastIndex = -1;
    for (size_t i = 0; i < c->filters.size(); i++)
        if (c->filters[i] && c->filters[i]->enabled) lastIndex = (int)i;
    for (int i = 0; i <= lastIndex; i++) {
        Filter* f = c->filters[i];
        if (!f || !f->enabled) continue;
        if (i == lastIndex) {
            leave();
            f->apply(*this, input, area, true);
            ctx.batcher.flush();
        } else {
            RenderTexture* out = acquireFilterTexture(w, h);
            RenderTargetDesc od = d;
            od.texture = out->source;
            enter(od);
            f->apply(*this, input, area, false);
            ctx.batcher.flush();
            releaseFilterTexture(input);
            input = out;
        }
    }
    releaseFilterTexture(input);
}

RenderTexture* Renderer::generateTexture(Container* c, const GenerateTextureOptions& o) {
    c->updateTransform();
    Rectangle region = o.hasRegion ? o.region : c->getLocalBounds();
    int w = (int)std::ceil(region.width), h = (int)std::ceil(region.height);
    RenderTextureOptions ro;
    ro.width = w;
    ro.height = h;
    ro.scaleMode = o.scaleMode;
    RenderTexture* rt = RenderTexture::create(ro);
    Matrix inv = c->localTransform;
    inv.invert();
    Matrix m(1, 0, 0, 1, -region.x, -region.y);
    m.append(inv);
    RenderOptions opt;
    opt.target = rt;
    opt.clear = true;
    opt.clearColor = o.clearColor;
    opt.clearAlpha = o.clearAlpha;
    opt.transform = &m;
    // keep the current target (generateTexture may be called while rendering a screen)
    RenderTargetDesc prev = target_;
    bool inPass = inFrame_;
    render(c, opt);
    if (inPass) bindTarget(prev);
    return rt;
}

}  // namespace two

namespace two {
void Renderer::rebindTarget(const RenderTargetDesc& t) {
    bindTarget(t);
    device->setScissor(hasScissor_ ? &scissor_ : nullptr);
    applyStencilTest();
    device->setViewOffset(viewOffset_);
}
}  // namespace two

// TwoDS - Sprite, AnimatedSprite, TilingSprite, NineSliceSprite.
#include "two/sprite.h"
#include <cmath>
#include "two/assets.h"
#include "two/renderer.h"
#include "two/ticker.h"

namespace two {

static inline float roundf_(float v) { return std::floor(v + 0.5f); }

// ---------------------------------------------------------------------------------------------
// Sprite

Sprite::Sprite() : Sprite(Texture::EMPTY()) {}

Sprite::Sprite(Texture* t) {
    texture_ = t ? t : Texture::EMPTY();
    anchor = texture_->defaultAnchor;
}

Sprite* Sprite::from(const std::string& path) { return new Sprite(Texture::from(path)); }

void Sprite::setTexture(Texture* t) {
    if (!t) t = Texture::EMPTY();
    texture_ = t;
}

void Sprite::localQuad(float& x0, float& y0, float& x1, float& y1) const {
    const Texture* t = texture_;
    float ow = t->orig.width, oh = t->orig.height;
    if (t->hasTrim) {
        x0 = t->trim.x - anchor.x * ow;
        y0 = t->trim.y - anchor.y * oh;
        x1 = x0 + t->trim.width;
        y1 = y0 + t->trim.height;
    } else {
        x0 = -anchor.x * ow;
        y0 = -anchor.y * oh;
        x1 = x0 + ow;
        y1 = y0 + oh;
    }
}

const float* Sprite::_worldVertices() {
    if (vertWorldId_ != _worldId() || vertTex_ != texture_ || vertTexId_ != texture_->updateId ||
        vertAnchorX_ != anchor.x || vertAnchorY_ != anchor.y) {
        float x0, y0, x1, y1;
        localQuad(x0, y0, x1, y1);
        const Matrix& m = worldTransform;
        float ax0 = m.a * x0, ax1 = m.a * x1, by0 = m.b * x0, by1 = m.b * x1;
        float cy0 = m.c * y0 + m.tx, cy1 = m.c * y1 + m.tx, dy0 = m.d * y0 + m.ty, dy1 = m.d * y1 + m.ty;
        verts_[0] = ax0 + cy0; verts_[1] = by0 + dy0;
        verts_[2] = ax1 + cy0; verts_[3] = by1 + dy0;
        verts_[4] = ax1 + cy1; verts_[5] = by1 + dy1;
        verts_[6] = ax0 + cy1; verts_[7] = by0 + dy1;
        if (roundPixels || roundAll_)
            for (int i = 0; i < 8; i++) verts_[i] = roundf_(verts_[i]);
        vertWorldId_ = _worldId();
        vertTex_ = texture_;
        vertTexId_ = texture_->updateId;
        vertAnchorX_ = anchor.x;
        vertAnchorY_ = anchor.y;
    }
    return verts_;
}

void Sprite::_render(RenderContext& ctx) {
    Texture* t = texture_;
    if (!t->source) return;
    if (ctx.renderer->roundPixels != roundAll_) {
        roundAll_ = ctx.renderer->roundPixels;
        vertWorldId_ = 0;
    }
    const float* v = _worldVertices();
    ctx.batcher.quad(ctx.state(t->source, worldBlend), v, t->uvs, packVertexColor(worldTint, worldAlpha));
}

void Sprite::_addOwnBounds(Bounds& b, const Matrix& m) {
    float x0, y0, x1, y1;
    localQuad(x0, y0, x1, y1);
    b.addFrame(x0, y0, x1, y1, m);
}

bool Sprite::_containsOwn(float lx, float ly) {
    float w = texture_->orig.width, h = texture_->orig.height;
    float x0 = -w * anchor.x, y0 = -h * anchor.y;
    return lx >= x0 && lx < x0 + w && ly >= y0 && ly < y0 + h;
}

void Sprite::_destroyContent(const DestroyOptions& o) {
    if ((o.texture || o.textureSource) && texture_ && texture_ != Texture::EMPTY() && texture_ != Texture::WHITE()) {
        texture_->destroy(o.textureSource);
        texture_ = Texture::EMPTY();
    }
}

float Sprite::width() { return std::fabs(scale.x) * texture_->orig.width; }
float Sprite::height() { return std::fabs(scale.y) * texture_->orig.height; }
void Sprite::setWidth(float w) {
    float s = texture_->orig.width > 0 ? w / texture_->orig.width : 1;
    scale.x = scale.x < 0 ? -s : s;
}
void Sprite::setHeight(float h) {
    float s = texture_->orig.height > 0 ? h / texture_->orig.height : 1;
    scale.y = scale.y < 0 ? -s : s;
}

// ---------------------------------------------------------------------------------------------
// AnimatedSprite

AnimatedSprite::AnimatedSprite(const std::vector<Texture*>& textures, bool autoUpdate)
    : Sprite(textures.empty() ? Texture::EMPTY() : textures[0]), textures_(textures) {
    setAutoUpdate(autoUpdate);
}

AnimatedSprite::AnimatedSprite(const std::vector<AnimatedFrame>& frames, bool autoUpdate)
    : Sprite(frames.empty() ? Texture::EMPTY() : frames[0].texture) {
    for (auto& f : frames) {
        textures_.push_back(f.texture);
        durations_.push_back(f.time > 0 ? f.time : 1);
    }
    setAutoUpdate(autoUpdate);
}

AnimatedSprite::~AnimatedSprite() { setAutoUpdate(false); }

void AnimatedSprite::setAutoUpdate(bool on) {
    if (on && !tickerId_) {
        tickerId_ = Ticker::shared().add([this](Ticker& t) { update(t.deltaTime); }, UPDATE_PRIORITY::HIGH);
    } else if (!on && tickerId_) {
        Ticker::shared().remove(tickerId_);
        tickerId_ = 0;
    }
}

void AnimatedSprite::setTextures(const std::vector<Texture*>& textures) {
    textures_ = textures;
    durations_.clear();
    previousFrame_ = -1;
    gotoAndStop(0);
    updateTexture();
}

int AnimatedSprite::currentFrame() const {
    int n = (int)textures_.size();
    if (!n) return 0;
    int f = (int)std::floor(currentTime_) % n;
    if (f < 0) f += n;
    return f;
}

void AnimatedSprite::play() { playing_ = true; }
void AnimatedSprite::stop() { playing_ = false; }

void AnimatedSprite::gotoAndStop(int frame) {
    stop();
    currentTime_ = (float)frame;
    previousFrame_ = currentFrame();
    updateTexture();
}

void AnimatedSprite::gotoAndPlay(int frame) {
    currentTime_ = (float)frame;
    previousFrame_ = currentFrame();
    updateTexture();
    play();
}

void AnimatedSprite::update(float deltaTime) {
    if (!playing_ || textures_.empty()) return;
    float elapsed = animationSpeed * deltaTime;
    int previous = currentFrame();
    if (!durations_.empty()) {
        float lag = std::fmod(currentTime_, 1.0f) * durations_[currentFrame()];
        lag += elapsed / 60.0f * 1000.0f;
        while (lag < 0) {
            currentTime_ -= 1;
            lag += durations_[currentFrame()];
        }
        float sign = (animationSpeed * deltaTime) < 0 ? -1.0f : 1.0f;
        currentTime_ = std::floor(currentTime_);
        int guard = 0;
        while (lag >= durations_[currentFrame()] && guard++ < 1000) {
            lag -= durations_[currentFrame()] * sign;
            currentTime_ += sign;
        }
        currentTime_ += lag / durations_[currentFrame()];
    } else {
        currentTime_ += elapsed;
    }
    int n = (int)textures_.size();
    if (currentTime_ < 0 && !loop) {
        gotoAndStop(0);
        if (onComplete) onComplete();
    } else if (currentTime_ >= n && !loop) {
        gotoAndStop(n - 1);
        if (onComplete) onComplete();
    } else if (previous != currentFrame()) {
        if (loop && onLoop) {
            int cur = currentFrame();
            if ((animationSpeed > 0 && cur < previous) || (animationSpeed < 0 && cur > previous)) onLoop();
        }
        updateTexture();
    }
}

void AnimatedSprite::updateTexture() {
    if (textures_.empty()) return;
    int f = currentFrame();
    if (f == previousFrame_ && texture_ == textures_[f]) return;
    previousFrame_ = f;
    setTexture(textures_[f]);
    if (updateAnchor) anchor = texture_->defaultAnchor;
    if (onFrameChange) onFrameChange(f);
}

// ---------------------------------------------------------------------------------------------
// TilingSprite

TilingSprite::TilingSprite(Texture* t, float w, float h) : texture_(t ? t : Texture::EMPTY()), width_(w), height_(h) {}

TilingSprite* TilingSprite::from(const std::string& path, float w, float h) {
    return new TilingSprite(Texture::from(path), w, h);
}

bool TilingSprite::usesHardwareRepeat() const {
    const Texture* t = texture_;
    const TextureSource* s = t->source;
    return s && s->repeatable() && t->rotate == 0 && t->frame.x == 0 && t->frame.y == 0 &&
           t->frame.width == (float)s->width && t->frame.height == (float)s->height && !s->isRenderTarget;
}

void TilingSprite::_render(RenderContext& ctx) {
    Texture* t = texture_;
    TextureSource* src = t->source;
    if (!src || width_ <= 0 || height_ <= 0) return;
    const Matrix& m = worldTransform;
    float x0 = -anchor.x * width_, y0 = -anchor.y * height_;
    uint32_t color = packVertexColor(worldTint, worldAlpha);
    DrawState st = ctx.state(src, worldBlend);
    bool round = roundPixels;
    auto toWorld = [&](float lx, float ly, float* out) {
        out[0] = m.a * lx + m.c * ly + m.tx;
        out[1] = m.b * lx + m.d * ly + m.ty;
        if (round) { out[0] = roundf_(out[0]); out[1] = roundf_(out[1]); }
    };
    float tw = t->orig.width * std::fabs(tileScale.x), th = t->orig.height * std::fabs(tileScale.y);
    if (tw <= 0 || th <= 0) return;

    if (usesHardwareRepeat()) {
        src->setStyle(src->scaleMode, AddressMode::Repeat);
        // uv(q) = inverse(T(tilePosition) R S(tileScale)) q / textureSize, q relative to the area corner
        Matrix tile;
        tile.setTransform(tilePosition.x, tilePosition.y, 0, 0, tileScale.x, tileScale.y, tileRotation, 0, 0);
        tile.invert();
        float W = (float)src->allocWidth, H = (float)src->allocHeight;
        float corners[8] = {0, 0, width_, 0, width_, height_, 0, height_};
        float xy[8];
        TextureUvs uv;
        float* uvp = &uv.x0;
        for (int i = 0; i < 4; i++) {
            Point q = tile.apply(Point(corners[i * 2], corners[i * 2 + 1]));
            uvp[i * 2] = q.x / W;
            uvp[i * 2 + 1] = src->flipV ? 1.0f - q.y / H : q.y / H;
            toWorld(x0 + corners[i * 2], y0 + corners[i * 2 + 1], &xy[i * 2]);
        }
        ctx.batcher.quad(st, xy, uv, color);
        return;
    }

    // CPU tiling: one quad per visible tile, clipped to the area
    float ox = std::fmod(tilePosition.x, tw), oy = std::fmod(tilePosition.y, th);
    if (ox > 0) ox -= tw;
    if (oy > 0) oy -= th;
    int quads = 0;
    for (float ty = oy; ty < height_ && quads < 4096; ty += th) {
        float cy0 = std::fmax(ty, 0.0f), cy1 = std::fmin(ty + th, height_);
        if (cy1 <= cy0) continue;
        float t0 = (cy0 - ty) / th, t1 = (cy1 - ty) / th;
        for (float tx = ox; tx < width_ && quads < 4096; tx += tw) {
            float cx0 = std::fmax(tx, 0.0f), cx1 = std::fmin(tx + tw, width_);
            if (cx1 <= cx0) continue;
            float s0 = (cx0 - tx) / tw, s1 = (cx1 - tx) / tw;
            float xy[8];
            toWorld(x0 + cx0, y0 + cy0, &xy[0]);
            toWorld(x0 + cx1, y0 + cy0, &xy[2]);
            toWorld(x0 + cx1, y0 + cy1, &xy[4]);
            toWorld(x0 + cx0, y0 + cy1, &xy[6]);
            TextureUvs uv;
            frameUv(t->uvs, s0, t0, uv.x0, uv.y0);
            frameUv(t->uvs, s1, t0, uv.x1, uv.y1);
            frameUv(t->uvs, s1, t1, uv.x2, uv.y2);
            frameUv(t->uvs, s0, t1, uv.x3, uv.y3);
            ctx.batcher.quad(st, xy, uv, color);
            quads++;
        }
    }
}

void TilingSprite::_addOwnBounds(Bounds& b, const Matrix& m) {
    float x0 = -anchor.x * width_, y0 = -anchor.y * height_;
    b.addFrame(x0, y0, x0 + width_, y0 + height_, m);
}

bool TilingSprite::_containsOwn(float lx, float ly) {
    float x0 = -anchor.x * width_, y0 = -anchor.y * height_;
    return lx >= x0 && lx < x0 + width_ && ly >= y0 && ly < y0 + height_;
}

// ---------------------------------------------------------------------------------------------
// NineSliceSprite

NineSliceSprite::NineSliceSprite(Texture* t)
    : NineSliceSprite(t, t && t->borderLeft > 0 ? t->borderLeft : 10, t && t->borderTop > 0 ? t->borderTop : 10,
                      t && t->borderRight > 0 ? t->borderRight : 10, t && t->borderBottom > 0 ? t->borderBottom : 10) {}

NineSliceSprite::NineSliceSprite(Texture* t, float l, float tp, float r, float b)
    : leftWidth(l), topHeight(tp), rightWidth(r), bottomHeight(b), texture_(t ? t : Texture::EMPTY()) {
    width_ = texture_->orig.width;
    height_ = texture_->orig.height;
}

void NineSliceSprite::buildGrid(float* xy, float* uv) const {
    float tw = texture_->orig.width, th = texture_->orig.height;
    float w = width_, h = height_;
    float s = 1;
    if (leftWidth + rightWidth > 0 && w < leftWidth + rightWidth) s = std::fmin(s, w / (leftWidth + rightWidth));
    if (topHeight + bottomHeight > 0 && h < topHeight + bottomHeight) s = std::fmin(s, h / (topHeight + bottomHeight));
    float ax = -anchor.x * w, ay = -anchor.y * h;
    float xs[4] = {0, leftWidth * s, w - rightWidth * s, w};
    float ys[4] = {0, topHeight * s, h - bottomHeight * s, h};
    float us[4] = {0, tw > 0 ? leftWidth / tw : 0, tw > 0 ? 1 - rightWidth / tw : 1, 1};
    float vs[4] = {0, th > 0 ? topHeight / th : 0, th > 0 ? 1 - bottomHeight / th : 1, 1};
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            int k = (j * 4 + i) * 2;
            xy[k] = ax + xs[i];
            xy[k + 1] = ay + ys[j];
            frameUv(texture_->uvs, us[i], vs[j], uv[k], uv[k + 1]);
        }
}

void NineSliceSprite::_render(RenderContext& ctx) {
    TextureSource* src = texture_->source;
    if (!src || width_ <= 0 || height_ <= 0) return;
    float xy[32], uv[32];
    buildGrid(xy, uv);
    const Matrix& m = worldTransform;
    uint32_t color = packVertexColor(worldTint, worldAlpha);
    uint16_t* idx;
    uint16_t base;
    Vertex* v = ctx.batcher.reserve(ctx.state(src, worldBlend), 16, 54, &idx, &base);
    for (int k = 0; k < 16; k++) {
        float lx = xy[k * 2], ly = xy[k * 2 + 1];
        float wx = m.a * lx + m.c * ly + m.tx, wy = m.b * lx + m.d * ly + m.ty;
        if (roundPixels) { wx = roundf_(wx); wy = roundf_(wy); }
        v[k].x = wx;
        v[k].y = wy;
        v[k].u = uv[k * 2];
        v[k].v = uv[k * 2 + 1];
        v[k].color = color;
    }
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            uint16_t a = (uint16_t)(base + j * 4 + i);
            idx[0] = a; idx[1] = (uint16_t)(a + 1); idx[2] = (uint16_t)(a + 5);
            idx[3] = a; idx[4] = (uint16_t)(a + 5); idx[5] = (uint16_t)(a + 4);
            idx += 6;
        }
    ctx.stats.quads += 9;
}

void NineSliceSprite::_addOwnBounds(Bounds& b, const Matrix& m) {
    float x0 = -anchor.x * width_, y0 = -anchor.y * height_;
    b.addFrame(x0, y0, x0 + width_, y0 + height_, m);
}

bool NineSliceSprite::_containsOwn(float lx, float ly) {
    float x0 = -anchor.x * width_, y0 = -anchor.y * height_;
    return lx >= x0 && lx < x0 + width_ && ly >= y0 && ly < y0 + height_;
}

}  // namespace two

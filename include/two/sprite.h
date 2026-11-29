// TwoDS - Sprite, AnimatedSprite, TilingSprite, NineSliceSprite (pixi.js v8 scene/sprite*).
#pragma once
#include <functional>
#include <vector>
#include "container.h"
#include "texture.h"

namespace two {

class Ticker;

class Sprite : public Container {
public:
    Point anchor{0, 0};
    bool roundPixels = false;

    Sprite();
    explicit Sprite(Texture* texture);
    static Sprite* from(Texture* texture) { return new Sprite(texture); }
    static Sprite* from(const std::string& path);

    Texture* texture() const { return texture_; }
    void setTexture(Texture* t);

    // width / height = |scale| x texture size (setters change scale)
    float width();
    float height();
    void setWidth(float w);
    void setHeight(float h);
    void setSize(float w, float h) { setWidth(w); setHeight(h); }

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }
    void _destroyContent(const DestroyOptions& o) override;
    // world-space corners (top-left, top-right, bottom-right, bottom-left) of the current frame
    const float* _worldVertices();

protected:
    inline void localQuad(float& x0, float& y0, float& x1, float& y1) const {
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
    friend class Renderer;
    Texture* texture_ = nullptr;
    float verts_[8];
    uint32_t vertWorldId_ = 0, vertTexId_ = 0;
    const Texture* vertTex_ = nullptr;
    float vertAnchorX_ = -1, vertAnchorY_ = -1;
    bool roundAll_ = false;  // renderer.roundPixels seen at the last render
};

// pixi.js FrameObject
struct AnimatedFrame {
    Texture* texture;
    float time;  // ms
};

class AnimatedSprite : public Sprite {
public:
    float animationSpeed = 1;   // frames per ticker frame (x 60 = FPS)
    bool loop = true;
    bool updateAnchor = false;  // take each frame's defaultAnchor
    std::function<void()> onComplete;
    std::function<void()> onLoop;
    std::function<void(int)> onFrameChange;

    explicit AnimatedSprite(const std::vector<Texture*>& textures, bool autoUpdate = true);
    explicit AnimatedSprite(const std::vector<AnimatedFrame>& frames, bool autoUpdate = true);
    ~AnimatedSprite() override;

    void play();
    void stop();
    void gotoAndStop(int frame);
    void gotoAndPlay(int frame);
    bool playing() const { return playing_; }
    int currentFrame() const;
    int totalFrames() const { return (int)textures_.size(); }
    void setTextures(const std::vector<Texture*>& textures);
    void setAutoUpdate(bool on);
    bool autoUpdate() const { return tickerId_ != 0; }
    // advance by deltaTime frames (called by the shared ticker when autoUpdate)
    void update(float deltaTime);

private:
    void updateTexture();
    std::vector<Texture*> textures_;
    std::vector<float> durations_;  // ms per frame, empty = animationSpeed driven
    float currentTime_ = 0;
    int previousFrame_ = -1;
    bool playing_ = false;
    uint32_t tickerId_ = 0;
};

// A texture repeated over an area. Fast path (one quad, hardware repeat): the texture is a whole
// power-of-two source. Otherwise (atlas frames, NPOT images padded to POT) the tiles are cut on the
// CPU (one quad per visible tile; tileRotation is not supported there).
class TilingSprite : public Container {
public:
    Point tilePosition{0, 0};
    Point tileScale{1, 1};
    float tileRotation = 0;
    Point anchor{0, 0};
    bool roundPixels = false;

    TilingSprite(Texture* texture, float width = 256, float height = 256);
    static TilingSprite* from(const std::string& path, float width, float height);
    Texture* texture() const { return texture_; }
    void setTexture(Texture* t) { texture_ = t; }
    float width() { return width_; }
    float height() { return height_; }
    void setWidth(float w) { width_ = w; }
    void setHeight(float h) { height_ = h; }
    void setSize(float w, float h) { width_ = w; height_ = h; }
    bool usesHardwareRepeat() const;

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }

private:
    Texture* texture_;
    float width_, height_;
};

// A texture split in 9 parts: corners keep their size, edges / center stretch.
class NineSliceSprite : public Container {
public:
    float leftWidth, topHeight, rightWidth, bottomHeight;
    Point anchor{0, 0};
    bool roundPixels = false;

    // borders default to the texture's spritesheet borders, else 10
    explicit NineSliceSprite(Texture* texture);
    NineSliceSprite(Texture* texture, float leftWidth, float topHeight, float rightWidth, float bottomHeight);
    Texture* texture() const { return texture_; }
    void setTexture(Texture* t) { texture_ = t; }
    float width() { return width_; }
    float height() { return height_; }
    void setWidth(float w) { width_ = w; }
    void setHeight(float h) { height_ = h; }
    void setSize(float w, float h) { width_ = w; height_ = h; }
    // 16 local vertices (4 x 4 grid, rows top to bottom) + their uvs; exposed for tests
    void buildGrid(float* xy32, float* uv32) const;

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }

private:
    Texture* texture_;
    float width_, height_;
};

// uv at (s, t) in [0, 1]^2 of a texture frame (bilinear over the 4 corner uvs: handles rotation)
inline void frameUv(const TextureUvs& u, float s, float t, float& ou, float& ov) {
    float topU = u.x0 + (u.x1 - u.x0) * s, topV = u.y0 + (u.y1 - u.y0) * s;
    float botU = u.x3 + (u.x2 - u.x3) * s, botV = u.y3 + (u.y2 - u.y3) * s;
    ou = topU + (botU - topU) * t;
    ov = topV + (botV - topV) * t;
}

}  // namespace two

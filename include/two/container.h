// TwoDS - Container: the scene graph node (pixi.js v8 Container).
//
// Ownership: a parent owns its children (deleting a container deletes its subtree);
// removeChild() hands the child back to the caller. Textures, filters and masks are not owned.
//
// Transforms are plain fields (`sprite->x = 10; sprite->rotation += 0.1f; sprite->scale.set(2)`):
// every frame the renderer compares them with the values of the last frame and recomposes the
// local matrix only when they changed; world matrices are recomputed only when the local matrix
// or the parent's world matrix changed (ids, no flags to set by hand).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "device.h"
#include "events.h"
#include "math.h"

namespace two {

class Container;
// called by ~Container (the EventSystem drops references to deleted targets)
extern void (*g_onContainerDestroyed)(Container*);

class RenderContext;
class Filter;
class GraphicsContext;

struct DestroyOptions {
    bool children = true;       // delete the subtree (always true for owned children)
    bool texture = false;       // Sprite & co: destroy their texture
    bool textureSource = false; // ... and its source
};

class Container : public EventEmitter {
public:
    Container();
    virtual ~Container();
    Container* _asContainer() override { return this; }

    // ------------------------------------------------------------------ transform (kept contiguous)
    union {
        Point position;
        struct { float x, y; };
    };
    Point scale;
    Point pivot;
    Point skew;
    float rotation = 0;  // radians

    // Data members are ordered for cache locality: what the render traversal touches for every
    // object comes first (the ARM11 has 32-byte lines), rarely used fields last.

    // ------------------------------------------------------------------ display
    float alpha = 1;
    uint32_t tint = 0xFFFFFF;          // multiplied into children (pixi.js v8 group tint)
    BlendMode blendMode = BlendMode::Inherit;
    bool visible = true;
    bool renderable = true;
    bool cullable = false;             // skipped when its bounds are outside the view
    bool culled = false;               // set by Culler / the renderer's culling
    bool sortableChildren = false;     // children sorted by zIndex (stable) before rendering
    bool interactiveChildren = true;
    EventMode eventMode = EventMode::Passive;
    int32_t zIndex = 0;                // integer key: Pia sorting = layer * 65536 + order
    // stereo 3D: horizontal offset per eye in pixels at slider = 1 (added to the parent's)
    float depth3D = 0;

    // ------------------------------------------------------------------ computed
    Matrix worldTransform;
    float worldAlpha = 1;
    uint32_t worldTint = 0xFFFFFF;
    BlendMode worldBlend = BlendMode::Normal;

protected:
    // Set by Sprite: the renderer draws it inline (no virtual calls, no vertex cache) when it is a
    // plain leaf (no children, filters, mask, culling, onRender, depth3D). A Sprite subclass that
    // overrides _render() must set it to false.
    bool fastSprite_ = false;

private:
    uint16_t maskUsers_ = 0;
    uint32_t tcache_[9];
    uint32_t worldId_ = 0, parentWorldId_ = 0;
    Container* mask_ = nullptr;

public:
    std::vector<Container*> children;
    std::vector<Filter*> filters;      // not owned
    // a GPU program for this object's own geometry (Sprite / Mesh: pixi.js Mesh shader); not owned
    const ShaderBinding* shader = nullptr;
    std::function<void()> onRender;    // called before the container renders (pixi.js onRender)
    Matrix localTransform;

private:
    // composeLocal() inputs: kept next to the transform cache (touched whenever an object moves)
    float cx_ = 1, sx_ = 0, cy_ = 0, sy_ = 1;
    float rotCache_ = 0, skewXCache_ = 0, skewYCache_ = 0;

public:
    Container* parent = nullptr;

    // ------------------------------------------------------------------ rarely used
    std::string label;
    Rectangle cullArea;                // local-space area used for culling when hasCullArea
    bool hasCullArea = false;
    bool cullableChildren = true;
    bool maskInverse_ = false;         // see setMask
    // when this container is used as a stencil mask: texels with alpha >= this are inside
    // (quantized to 1/32; Unity's SpriteMask.alphaCutoff)
    float maskAlphaCutoff = 0.5f;

    // ------------------------------------------------------------------ children
    template <class T>
    T* addChild(T* child) { addChildAt(child, (int)children.size()); return child; }
    template <class T, class... More>
    void addChild(T* first, More*... more) { addChild(first); addChild(more...); }
    Container* addChildAt(Container* child, int index);
    Container* removeChild(Container* child);   // ownership goes back to the caller
    Container* removeChildAt(int index);
    // removes [begin, end) (end < 0 = all) and returns them (the caller owns them)
    std::vector<Container*> removeChildren(int begin = 0, int end = -1);
    // deletes every child
    void destroyChildren();
    Container* removeFromParent() { return parent ? parent->removeChild(this) : this; }
    Container* getChildAt(int index) const { return index >= 0 && index < (int)children.size() ? children[index] : nullptr; }
    int getChildIndex(const Container* child) const;
    void setChildIndex(Container* child, int index);
    void swapChildren(Container* a, Container* b);
    Container* getChildByLabel(const std::string& label, bool deep = false) const;
    void sortChildren();  // stable sort by zIndex (insertion sort: no allocation)
    void destroy(const DestroyOptions& o = {});  // removes from the parent and deletes this

    // ------------------------------------------------------------------ helpers
    void setPosition(float px, float py) { x = px; y = py; }
    float angle() const { return rotation * RAD_TO_DEG; }
    void setAngle(float degrees) { rotation = degrees * DEG_TO_RAD; }
    bool isInteractive() const { return eventMode == EventMode::Static || eventMode == EventMode::Dynamic; }
    // mask: a Graphics / Sprite (or any container) whose shape clips this one. A Graphics made
    // of one axis-aligned rectangle becomes a scissor rect, anything else a stencil mask
    // (sprites: alpha >= maskAlphaCutoff cut-out). The mask object is not drawn normally.
    // inverse (pixi.js setMask({ mask, inverse: true })): draw only OUTSIDE the mask's shape
    // (always a stencil mask; inverse masks do not nest inside other stencil masks).
    void setMask(Container* m, bool inverse = false);
    Container* mask() const { return mask_; }
    bool maskInverse() const { return maskInverse_; }
    // hit area in local space (owned: replaced / deleted with the container)
    void setHitArea(Shape* s);
    Shape* hitArea() const { return hitArea_; }

    // world-space bounds of the subtree (updates transforms first)
    Rectangle getBounds();
    // bounds in this container's local space
    Rectangle getLocalBounds();
    // width / height = local bounds x scale (setters change scale, like pixi.js)
    virtual float width();
    virtual float height();
    virtual void setWidth(float w);
    virtual void setHeight(float h);
    void setSize(float w, float h) { setWidth(w); setHeight(h); }
    Point toGlobal(Point p);
    Point getGlobalPosition() { return toGlobal(Point(0, 0)); }
    Point toLocal(Point p, Container* from = nullptr);
    // makes worldTransform valid (walks up the parents)
    void updateTransform();
    // the root of the tree this container belongs to
    Container* root();

    // ------------------------------------------------------------------ subclass interface
    // Draw own content (world transform / worldAlpha / worldTint / worldBlend are valid).
    virtual void _render(RenderContext& ctx) {}
    // Add own content's bounds (not children) transformed by m.
    virtual void _addOwnBounds(Bounds& b, const Matrix& m) {}
    // Hit test of own content, p in local space (used when there is no hitArea).
    virtual bool _containsOwn(float lx, float ly) { return false; }
    virtual bool _hasContent() const { return false; }
    virtual GraphicsContext* _asGraphics() { return nullptr; }
    // Ticker-free per-frame update hook for containers that animate themselves (AnimatedSprite).
    virtual void _destroyContent(const DestroyOptions&) {}

    // ------------------------------------------------------------------ internals (renderer)
    // Recomputes local / world matrices from the parent's world matrix if anything changed.
    // parentIsIdentity: the caller knows parentWorld is the identity (world = local, no multiply).
    TWO_ALWAYS_INLINE void _updateWorld(const Matrix& parentWorld, uint32_t parentWorldId, bool parentIsIdentity = false) {
        // bit compare of position, scale, pivot, skew, rotation against the cache (branch-free)
        const uint32_t* cur = reinterpret_cast<const uint32_t*>(&position);
        uint32_t posDiff = (cur[0] ^ tcache_[0]) | (cur[1] ^ tcache_[1]);
        uint32_t restDiff = (cur[2] ^ tcache_[2]) | (cur[3] ^ tcache_[3]) | (cur[4] ^ tcache_[4]) |
                            (cur[5] ^ tcache_[5]) | (cur[6] ^ tcache_[6]) | (cur[7] ^ tcache_[7]) |
                            (cur[8] ^ tcache_[8]);
        if (restDiff) {
            composeLocal();
        } else if (posDiff) {  // only moved (the common case): the linear part stays
            tcache_[0] = cur[0];
            tcache_[1] = cur[1];
            Matrix& lt = localTransform;
            lt.tx = position.x - (pivot.x * lt.a + pivot.y * lt.c);
            lt.ty = position.y - (pivot.x * lt.b + pivot.y * lt.d);
        }
        if ((posDiff | restDiff) || parentWorldId != parentWorldId_) {
            if (parentIsIdentity)
                worldTransform = localTransform;
            else
                Matrix::multiply(parentWorld, localTransform, worldTransform);
            parentWorldId_ = parentWorldId;
            worldId_ = nextWorldId();
        }
    }
    uint32_t _worldId() const { return worldId_; }
    void _invalidateParentWorld() { parentWorldId_ = 0; }
    bool _isMaskObject() const { return maskUsers_ > 0; }
    static uint32_t nextWorldId() { return ++worldCounter_; }
    // 1 when this subtree contains nothing that sorts (cached per frame by the renderer)
    void _sortIfNeeded() {
        if (!sortableChildren) return;
        size_t n = children.size();
        for (size_t i = 1; i < n; i++)
            if (children[i]->zIndex < children[i - 1]->zIndex) { sortChildren(); return; }
    }

protected:
    void composeLocal();
    virtual void onChildrenChange() {}

private:
    void addBoundsRecursive(Bounds& b, const Matrix& m, bool includeSelfMask);
    Shape* hitArea_ = nullptr;
    static uint32_t worldCounter_;
    friend class Renderer;
};

}  // namespace two

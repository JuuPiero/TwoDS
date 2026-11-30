// TwoDS - Renderer: walks the scene graph, updates transforms, batches geometry, handles masks,
// filters, render textures and stereo depth layers. Pure code on top of a Device.
#pragma once
#include <vector>
#include "batcher.h"
#include "container.h"
#include "texture.h"

namespace two {

class Renderer;
class Filter;

// What display objects see while rendering.
class RenderContext {
public:
    Batcher batcher;
    RenderStats stats;
    Renderer* renderer = nullptr;
    Rectangle view;          // world region of the current target (culling)
    bool maskWriting = false;  // drawing mask geometry into the stencil buffer
    float maskAlphaRef = 0.5f; // alpha test of the mask being written (Container::maskAlphaCutoff)

    // The draw state for a texture + blend mode (overridden while writing masks).
    inline DrawState state(TextureSource* tex, BlendMode blend) const {
        DrawState s;
        s.texture = tex;
        if (maskWriting) {
            s.program = maskProgram(tex, maskAlphaRef);
            s.blend = BlendMode::None;
            s.colorMask = 0;
        } else {
            s.blend = blend;
        }
        return s;
    }
    // ... drawn with an object's GPU program (Container::shader), except while writing masks
    inline DrawState state(TextureSource* tex, BlendMode blend, const ShaderBinding* shader) const {
        DrawState s = state(tex, blend);
        if (!maskWriting) s.shader = shader;
        return s;
    }
    static const CombinerProgram* maskProgram(TextureSource* tex, float alphaRef = 0.5f);
};

struct RendererOptions {
    uint32_t maxVertices = 65536;   // per stream buffer (x2, double-buffered); 20 bytes each
    uint32_t maxIndices = 98304;    // per stream buffer (x2); 2 bytes each
    bool roundPixels = false;       // round sprite vertices to whole pixels (also per object: roundPixels)
};

struct RenderOptions {
    RenderTexture* target = nullptr;  // null = a screen
    int screen = 0;                   // 0 top, 1 bottom
    int eye = 0;
    bool clear = true;
    uint32_t clearColor = 0x000000;
    float clearAlpha = 1;             // render textures: 0 = transparent
    const Matrix* transform = nullptr;  // extra transform applied to the root
};

struct GenerateTextureOptions {
    Rectangle region;          // local region to capture (empty = local bounds)
    bool hasRegion = false;
    uint32_t clearColor = 0;
    float clearAlpha = 0;
    ScaleMode scaleMode = ScaleMode::Linear;
};

class Renderer {
public:
    RenderContext ctx;
    RenderStats frameStats;  // accumulated over the current frame
    RenderStats lastFrame;   // the previous complete frame
    Device* device = nullptr;
    bool roundPixels = false;
    float stereoSlider = 0;  // 3D slider while rendering the top screen in stereo
    int currentEye = 0;

    Renderer();
    ~Renderer();
    void init(Device* d, const RendererOptions& o = {});
    // frees pooled render textures (before the device goes away)
    void releaseResources();
    void beginFrame();
    void endFrame();  // flushes, presents (device), rotates stats

    void render(Container* container, const RenderOptions& o = {});
    // A RenderTexture with the container's content (its local bounds unless a region is given).
    RenderTexture* generateTexture(Container* container, const GenerateTextureOptions& o = {});

    // ---- used by filters
    void drawTexturedQuad(TextureSource* src, const TextureUvs& uvs, const Rectangle& dst, const CombinerProgram* prog,
                          BlendMode blend, uint32_t tint, float alpha, uint8_t colorMask = 0xF);
    const RenderTargetDesc& currentTarget() const { return target_; }
    void bindTarget(const RenderTargetDesc& t);
    // binds t again and re-applies the current scissor / stencil / view offset (after side passes)
    void rebindTarget(const RenderTargetDesc& t);
    RenderTexture* acquireFilterTexture(int w, int h);
    void releaseFilterTexture(RenderTexture* rt);

    // ---- internals
    void renderNode(Container* c, const Matrix& pw, uint32_t pwid, float palpha, uint32_t ptint, BlendMode pblend);
    bool scissorRectOf(Container* mask, Rectangle& out);
    // makes c->worldTransform valid like Container::updateTransform, but the root being rendered
    // gets the render's RenderOptions::transform (masks under a transformed root)
    void updateUnderRoot(Container* c);

private:
    void renderContent(Container* c);
    TWO_ALWAYS_INLINE void renderSpriteFast(class Sprite* s, const Matrix& pw, uint32_t pwid, bool pwIdentity, float palpha, uint32_t ptint,
                                 BlendMode pblend);
    void renderFiltered(Container* c);
    void pushMask(Container* m, bool inverse = false);
    void popMask(Container* m);
    void drawMaskGeometry(Container* m);
    void renderMaskNode(Container* c, const Matrix& pw, uint32_t pwid);
    Rectangle worldToTarget(const Rectangle& r) const;

    struct MaskEntry {
        bool scissor;
        bool hadScissor;
        Rectangle prevScissor;
        int prevStencilRef;
    };
    struct TargetState {
        RenderTargetDesc target;
        bool hasScissor;
        Rectangle scissor;
        int stencilLevel;
        int stencilRef;
        float viewOffset;
    };
    std::vector<MaskEntry> masks_;
    std::vector<TargetState> targets_;
    std::vector<RenderTexture*> filterPool_;
    RenderTargetDesc target_;
    bool hasScissor_ = false;
    Rectangle scissor_;
    int stencilLevel_ = 0;
    int stencilRef_ = 0;   // stencil value drawn on (stencilLevel_, or one less inside an inverse mask)
    void applyStencilTest();
    bool targetHasStencil_ = true;
    float viewOffset_ = 0;
    bool inFrame_ = false;
    uint32_t rootWorldId_ = 0;
    Matrix rootMatrix_;
    Container* renderRoot_ = nullptr;  // container of the current render() and its parent transform
    Matrix renderRootMatrix_;
    uint32_t renderRootId_ = 1;
};

// ---------------------------------------------------------------------------------------------
// Filters (pixi.js Filter): the container is rendered into a render texture covering its
// bounds (+ padding), then each filter draws its input into the next texture, the last one into
// the parent target. PICA has no fragment shaders: filters are combiner programs, blending and
// resampling tricks (see filters.h for the built-in ones).
class Filter {
public:
    float padding = 0;
    bool enabled = true;
    BlendMode blendMode = BlendMode::Normal;
    virtual ~Filter() {}
    // Draw `input` (covering `area`, world units of the current target) into the bound target.
    // `last` = the bound target is the parent (blend with blendMode); otherwise a cleared texture.
    virtual void apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) = 0;
};

}  // namespace two

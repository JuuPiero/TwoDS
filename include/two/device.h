// TwoDS - the GPU abstraction under the Renderer: vertex format, draw state (batch key),
// combiner programs, and the Device interface (GLDevice on the 3DS = Opengl3DS calls; tests use a
// recording device). Everything here is plain data except Device.
#pragma once
#include <cstdint>
#include <cstring>
#include "math.h"

namespace two {

class TextureSource;

// pixi.js blend modes the PICA blender can do. Inherit = take the parent's (pixi.js v8 default).
enum class BlendMode : uint8_t {
    Inherit = 0,
    Normal,
    Add,
    Multiply,
    Screen,
    Erase,
    None,      // no blending (opaque copy)
    Min,       // pixi.js 'min' (darken per channel)
    Max,       // pixi.js 'max' (lighten per channel)
    Subtract,  // dst - src
    Count
};

// Interleaved vertex (20 bytes): position in target pixels, uv, color bytes R, G, B, A.
struct Vertex {
    float x, y, u, v;
    uint32_t color;
};
static_assert(sizeof(Vertex) == 20, "vertex layout");

// ---------------------------------------------------------------------------------------------
// Texture combiner programs (PICA TEV stages), described independently of GL.
namespace tev {
enum Src : uint8_t { Primary, Texture0, Texture1, Texture2, Constant, Previous, PreviousBuffer };
enum Op : uint8_t { Color, OneMinusColor, Alpha, OneMinusAlpha, R, OneMinusR, G, OneMinusG, B, OneMinusB };
enum Func : uint8_t { Replace, Modulate, Add, AddSigned, Interpolate, Subtract, Dot3Rgb, Dot3Rgba, MultiplyAdd, AddMultiply };
}  // namespace tev

struct CombinerStage {
    uint8_t srcRgb[3] = {tev::Previous, tev::Previous, tev::Previous};
    uint8_t srcAlpha[3] = {tev::Previous, tev::Previous, tev::Previous};
    uint8_t opRgb[3] = {tev::Color, tev::Color, tev::Color};
    uint8_t opAlpha[3] = {tev::Alpha, tev::Alpha, tev::Alpha};
    uint8_t funcRgb = tev::Replace, funcAlpha = tev::Replace;
    uint8_t scaleRgb = 1, scaleAlpha = 1;
    float constant[4] = {0, 0, 0, 0};
    bool bufferWriteRgb = false, bufferWriteAlpha = false;
};

struct CombinerProgram {
    int stageCount = 1;
    CombinerStage stages[6];
    float bufferColor[4] = {0, 0, 0, 0};
    uint32_t version = 1;  // bump when stages change (devices cache by pointer + version)
    // alpha test (cut-out mask writes): pass when alpha >= alphaRef
    bool alphaTest = false;
    float alphaRef = 0.5f;
};

// Built-in programs: texture x vertex color, output premultiplied.
const CombinerProgram& programTintPremultiplied();  // texture already premultiplied
const CombinerProgram& programTintStraight();       // straight-alpha texture: rgb *= a in the combiner

// ---------------------------------------------------------------------------------------------
// A GPU program instead of a combiner program (pixi.js Shader on a Mesh / custom sprite shaders):
// GLSL baked by Opengl3DS's glsl2pica (vertex shader = PICA code, fragment = combiner stages it
// lowered). The vertex shader reads the batch vertices as attributes `pia_pos` (vec2, target
// pixels), `pia_texcoord` (vec2, texture coordinates), `pia_color` (vec4, the vertex color as
// written: tint, premultiplied by alpha) and gets `uniform mat4 pia_proj` (target pixels -> clip,
// the same projection the fixed path uses); the batch texture is unit 0. `apply` sets the
// program's own uniforms / extra textures (units 1, 2) right after it is bound for a draw.
struct ShaderBinding {
    uint32_t program = 0;  // GL program name (0 = draw with the default program instead)
    void (*apply)(const ShaderBinding& self, void* user) = nullptr;
    void* user = nullptr;
    // attribute / uniform locations (device-owned cache, -2 = not looked up yet)
    mutable int aPos = -2, aUv = -2, aColor = -2, uProj = -2;
};

// ---------------------------------------------------------------------------------------------
// Draw state = batch key: consecutive geometry with equal state goes into one draw call.
struct DrawState {
    TextureSource* texture = nullptr;
    const CombinerProgram* program = nullptr;  // null = programTint* chosen by texture premultiplication
    const ShaderBinding* shader = nullptr;     // a GPU program (overrides `program`)
    BlendMode blend = BlendMode::Normal;
    uint8_t colorMask = 0xF;  // bit 0 r, 1 g, 2 b, 3 a
    uint8_t pad0 = 0, pad1 = 0;
    bool operator==(const DrawState& o) const {
        return texture == o.texture && program == o.program && shader == o.shader && blend == o.blend && colorMask == o.colorMask;
    }
    bool operator!=(const DrawState& o) const { return !(*this == o); }
};

enum class StencilMode : uint8_t {
    Off,
    Test,       // draw where stencil == ref
    WriteIncr,  // where stencil == ref: stencil++ (color writes off) - mask push
    WriteDecr,  // where stencil == ref: stencil-- (color writes off) - mask pop
};

// Where a pass draws.
struct RenderTargetDesc {
    int screen = 0;                    // 0 top, 1 bottom (when texture == null)
    int eye = 0;                       // 0 left, 1 right (top screen stereo)
    TextureSource* texture = nullptr;  // render texture
    int width = 400, height = 240;     // viewport in target pixels (from the top-left corner)
    Rectangle view{0, 0, 400, 240};    // world region shown in the viewport (y down)
    bool operator==(const RenderTargetDesc& o) const {
        return screen == o.screen && eye == o.eye && texture == o.texture && width == o.width &&
               height == o.height && view.equals(o.view);
    }
};

struct RenderStats {
    unsigned drawCalls = 0;
    unsigned vertices = 0;
    unsigned indices = 0;
    unsigned quads = 0;            // sprite-like quads written
    unsigned objects = 0;          // display objects rendered
    unsigned culled = 0;           // display objects skipped by culling
    unsigned breaksTexture = 0;    // batch breaks caused by a texture change
    unsigned breaksBlend = 0;      // ... by a blend / program / mask change
    unsigned breaksFull = 0;       // ... because the batch / stream was full
    unsigned breaksOther = 0;      // ... by passes, masks, filters, render targets
    unsigned streamRestarts = 0;   // vertex stream exhausted mid-frame
    unsigned passes = 0;           // render target passes
    void reset() { *this = RenderStats(); }
    void add(const RenderStats& o) {
        drawCalls += o.drawCalls; vertices += o.vertices; indices += o.indices; quads += o.quads;
        objects += o.objects; culled += o.culled; breaksTexture += o.breaksTexture; breaksBlend += o.breaksBlend;
        breaksFull += o.breaksFull; breaksOther += o.breaksOther; streamRestarts += o.streamRestarts; passes += o.passes;
    }
};

// The GPU backend. The batcher writes vertices / indices straight into memory the device hands
// out (`acquireStream`), then asks it to draw ranges of it.
class Device {
public:
    virtual ~Device() {}
    // Fresh stream space for the rest of the frame (called at frame start and when full).
    virtual void acquireStream(Vertex** vertices, uint32_t* vertexCap, uint16_t** indices, uint32_t* indexCap) = 0;
    // Draws indices [firstIndex, firstIndex + indexCount) of the stream; index values are
    // relative to stream vertex `baseVertex`.
    virtual void draw(const DrawState& s, uint32_t baseVertex, uint32_t vertexCount, uint32_t firstIndex,
                      uint32_t indexCount) = 0;
    virtual void beginFrame() {}
    virtual void endFrame() {}
    virtual void beginTarget(const RenderTargetDesc& t) = 0;
    // horizontal shift of everything drawn next, in world units (stereo depth layers)
    virtual void setViewOffset(float dx) = 0;
    // color: 0xRRGGBB + alpha
    virtual void clear(bool color, uint32_t rgb, float alpha, bool stencil) = 0;
    // scissor in target pixels (top-left origin); null = off
    virtual void setScissor(const Rectangle* r) = 0;
    virtual void setStencil(StencilMode mode, uint8_t ref) = 0;
    // a source is going away / changed size
    virtual void releaseTexture(TextureSource* s) = 0;
    // Drops the GPU copy of every reloadable texture (TextureSource::sourcePath) not drawn since device
    // frame `since`; they reload from their file when drawn again. Returns the bytes freed.
    virtual size_t evictTextures(uint32_t since) { return 0; }
    // frame counter (bumped by beginFrame), the clock of TextureSource::lastUseFrame
    virtual uint32_t frameIndex() const { return 0; }
    // texture memory held by uploaded textures (bytes)
    virtual size_t textureBytes() const { return 0; }
    // binds a texture on unit 1 / 2 for a ShaderBinding program (call from ShaderBinding::apply)
    virtual void bindTextureUnit(int unit, TextureSource* s) {}
    virtual void present() {}
    // 3D slider (0 when stereo is off), for Application
    virtual float slider3D() const { return 0; }
    // time the CPU waited for the GPU / vblank during the last presented frame (ms)
    virtual float lastFrameWaitMs() const { return 0; }
};

// The device in use (set by Renderer): TextureSource destructors release their GPU objects
// through it.
Device* currentDevice();
void setCurrentDevice(Device* d);

}  // namespace two

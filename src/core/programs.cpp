// TwoDS - built-in combiner programs.
#include "two/device.h"
#include "two/renderer.h"
#include "two/texture.h"

namespace two {
using namespace tev;

static CombinerStage modulateTexturePrimary() {
    CombinerStage s;
    s.srcRgb[0] = Texture0; s.srcRgb[1] = Primary;
    s.srcAlpha[0] = Texture0; s.srcAlpha[1] = Primary;
    s.funcRgb = Modulate;
    s.funcAlpha = Modulate;
    return s;
}

static CombinerProgram makeTint(bool premultiplied) {
    CombinerProgram p;
    p.stageCount = 2;
    p.stages[0] = modulateTexturePrimary();
    // stage 1: rgb *= alpha (vertex alpha for premultiplied textures, texture x vertex alpha
    // otherwise) -> premultiplied output for every texture
    CombinerStage& s = p.stages[1];
    s.srcRgb[0] = Previous;
    s.srcRgb[1] = premultiplied ? Primary : Previous;
    s.opRgb[1] = Alpha;
    s.funcRgb = Modulate;
    s.srcAlpha[0] = Previous;
    s.funcAlpha = Replace;
    return p;
}

const CombinerProgram& programTintPremultiplied() {
    static const CombinerProgram p = makeTint(true);
    return p;
}

const CombinerProgram& programTintStraight() {
    static const CombinerProgram p = makeTint(false);
    return p;
}

// Mask writes: only the alpha test matters (colors are masked off): texture alpha x vertex
// alpha >= 0.5 passes (Graphics: alpha 1 everywhere; sprites: cut-out of their alpha).
const CombinerProgram* RenderContext::maskProgram(TextureSource*) {
    static CombinerProgram p = [] {
        CombinerProgram q;
        q.stageCount = 1;
        q.stages[0] = modulateTexturePrimary();
        q.alphaTest = true;
        q.alphaRef = 0.5f;
        return q;
    }();
    return &p;
}

}  // namespace two

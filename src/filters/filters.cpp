// TwoDS - AlphaFilter, ColorMatrixFilter, BlurFilter.
#include "two/filters.h"
#include <cmath>
#include <cstring>

namespace two {
using namespace tev;

static uint32_t nextProgramVersion() {
    static uint32_t v = 1000;
    return ++v;
}

// ---------------------------------------------------------------------------------------------
void AlphaFilter::apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) {
    r.drawTexturedQuad(input->source, input->uvs, area, nullptr, last ? blendMode : BlendMode::None, 0xFFFFFF,
                       last ? alpha : 1.0f);
    if (!last) return;
}

// ---------------------------------------------------------------------------------------------
// ColorMatrixFilter

static const float IDENTITY[20] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0};

ColorMatrixFilter::ColorMatrixFilter() {
    std::memcpy(matrix, IDENTITY, sizeof(matrix));
    std::memset(built_, 0xFF, sizeof(built_));
}

ColorMatrixFilter::~ColorMatrixFilter() {}

static void multiply5x4(float* out, const float* a, const float* b) {
    float o[20];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++)
            o[r * 5 + c] = a[r * 5] * b[c] + a[r * 5 + 1] * b[5 + c] + a[r * 5 + 2] * b[10 + c] + a[r * 5 + 3] * b[15 + c];
        o[r * 5 + 4] = a[r * 5] * b[4] + a[r * 5 + 1] * b[9] + a[r * 5 + 2] * b[14] + a[r * 5 + 3] * b[19] + a[r * 5 + 4];
    }
    std::memcpy(out, o, sizeof(o));
}

void ColorMatrixFilter::setMatrix(const float m[20], bool mul) {
    if (mul) multiply5x4(matrix, matrix, m);  // pixi.js: newMatrix = current x m
    else std::memcpy(matrix, m, sizeof(matrix));
}

void ColorMatrixFilter::reset() { setMatrix(IDENTITY, false); }

void ColorMatrixFilter::brightness(float b, bool mul) {
    const float m[20] = {b, 0, 0, 0, 0, 0, b, 0, 0, 0, 0, 0, b, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::tint(uint32_t color, bool mul) {
    two::Color c(color);
    const float m[20] = {c.r, 0, 0, 0, 0, 0, c.g, 0, 0, 0, 0, 0, c.b, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::greyscale(float s, bool mul) {
    const float m[20] = {s, s, s, 0, 0, s, s, s, 0, 0, s, s, s, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::blackAndWhite(bool mul) {
    const float m[20] = {0.3f, 0.6f, 0.1f, 0, 0, 0.3f, 0.6f, 0.1f, 0, 0, 0.3f, 0.6f, 0.1f, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::hue(float degrees, bool mul) {
    float rot = degrees / 180.0f * PI;
    float c = std::cos(rot), s = std::sin(rot), w = 1.0f / 3, sq = std::sqrt(w);
    float a00 = c + (1 - c) * w, a01 = w * (1 - c) - sq * s, a02 = w * (1 - c) + sq * s;
    float a10 = w * (1 - c) + sq * s, a11 = c + w * (1 - c), a12 = w * (1 - c) - sq * s;
    float a20 = w * (1 - c) - sq * s, a21 = w * (1 - c) + sq * s, a22 = c + w * (1 - c);
    const float m[20] = {a00, a01, a02, 0, 0, a10, a11, a12, 0, 0, a20, a21, a22, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::contrast(float amount, bool mul) {
    float v = amount + 1, o = -0.5f * (v - 1);
    const float m[20] = {v, 0, 0, 0, o, 0, v, 0, 0, o, 0, 0, v, 0, o, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::saturate(float amount, bool mul) {
    float x = amount * 2 / 3 + 1, y = (x - 1) * -0.5f;
    const float m[20] = {x, y, y, 0, 0, y, x, y, 0, 0, y, y, x, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::negative(bool mul) {
    const float m[20] = {-1, 0, 0, 1, 0, 0, -1, 0, 1, 0, 0, 0, -1, 1, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::sepia(bool mul) {
    const float m[20] = {0.393f, 0.7689999f, 0.18899999f, 0, 0, 0.349f, 0.6859999f, 0.16799999f, 0, 0,
                         0.272f, 0.5339999f, 0.13099999f, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::technicolor(bool mul) {
    const float m[20] = {1.9125277891456083f, -0.8545344976951645f, -0.09155508482755585f, 0, 0.046249425232852304f,
                         -0.3087833385928097f, 1.7658908555458428f, -0.10601743074722245f, 0, -0.2758903984886823f,
                         -0.231103377548616f, -0.7501899197440212f, 1.847597816108189f, 0, 0.12137623870388682f,
                         0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::polaroid(bool mul) {
    const float m[20] = {1.438f, -0.062f, -0.062f, 0, 0, -0.122f, 1.378f, -0.122f, 0, 0,
                         -0.016f, -0.016f, 1.483f, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::toBGR(bool mul) {
    const float m[20] = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::kodachrome(bool mul) {
    const float m[20] = {1.1285582396593525f, -0.3967382283601348f, -0.03992559172921793f, 0, 0.24991995145868634f,
                         -0.16404339962244616f, 1.0835251566291304f, -0.05498805115633132f, 0, 0.09698983488904393f,
                         -0.16786010706155763f, -0.5603416277695248f, 1.6014850761964943f, 0, 0.13972481597886063f,
                         0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::browni(bool mul) {
    const float m[20] = {0.5997023498159715f, 0.34553243048391263f, -0.2708298674538042f, 0, 0.1860075629647401f,
                         -0.037703249837783157f, 0.8609577587992641f, 0.15059552388459913f, 0, -0.14497417640467167f,
                         0.24113635128153335f, -0.07441037908422492f, 0.44972182064877153f, 0, -0.029655197167024642f,
                         0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::vintage(bool mul) {
    const float m[20] = {0.6279345635605994f, 0.3202183420819367f, -0.03965408211312453f, 0, 0.037848179746251466f,
                         0.02578397704808868f, 0.6441188644374771f, 0.03259127616149294f, 0, 0.029265996770472907f,
                         0.0466055556782719f, -0.0851232987247891f, 0.5241648018700465f, 0, 0.020232119953863904f,
                         0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::night(float i, bool mul) {
    const float m[20] = {i * -2, -i, 0, 0, 0, -i, 0, i, 0, 0, 0, i, i * 2, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::predator(float a, bool mul) {
    const float m[20] = {11.224130630493164f * a, -4.794486999511719f * a, -2.8746118545532227f * a, 0, 0.40342438220977783f * a,
                         -3.6330697536468506f * a, 9.193157196044922f * a, -2.951810836791992f * a, 0, -1.316135048866272f * a,
                         -3.2184197902679443f * a, -4.2375030517578125f * a, 7.476448059082031f * a, 0, 0.8044459223747253f * a,
                         0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

void ColorMatrixFilter::lsd(bool mul) {
    const float m[20] = {2, -0.4f, 0.5f, 0, 0, -0.5f, 2, -0.4f, 0, 0, -0.4f, -0.5f, 3, 0, 0, 0, 0, 0, 1, 0};
    setMatrix(m, mul);
}

// One channel (or identical rows) as a 6-stage program:
//  0: h = tex * 0.5 + 0.5                (buffer <- h)
//  1: N = dot3(h, kN) = sum(neg_i c_i) / s   (buffer <- N, visible from stage 3)
//  2: P = dot3(buffer = h, kP) = sum(pos_i c_i) / s
//  3: P += tex.a * posOffset / s
//  4: P -= buffer (N)
//  5: (P - negOffset / s) * s
// DOT3 computes 4 * sum((a - 0.5)(b - 0.5)) before clamping, so with a = c/2 + 1/2 and
// b = 0.5 + m / (2 s) each term is c m / s and negative terms never clamp early.
static void channelProgram(CombinerProgram& p, const float row[5]) {
    float pos[3], neg[3], sumP = 0, sumN = 0;
    for (int i = 0; i < 3; i++) {
        pos[i] = row[i] > 0 ? row[i] : 0;
        neg[i] = row[i] < 0 ? -row[i] : 0;
        sumP += pos[i];
        sumN += neg[i];
    }
    float posOff = (row[3] > 0 ? row[3] : 0) + (row[4] > 0 ? row[4] : 0);
    float negOff = (row[3] < 0 ? -row[3] : 0) + (row[4] < 0 ? -row[4] : 0);
    float need = std::fmax(sumP + posOff, sumN + negOff);
    for (int i = 0; i < 3; i++) need = std::fmax(need, std::fabs(row[i]));
    int s = need <= 1.001f ? 1 : need <= 2.001f ? 2 : 4;
    auto clamp01 = [](float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; };
    p = CombinerProgram();
    p.stageCount = 6;
    for (int k = 0; k < 6; k++) {
        CombinerStage& st = p.stages[k];
        st.srcAlpha[0] = Texture0;
        st.funcAlpha = Replace;
    }
    CombinerStage* st = p.stages;
    st[0].srcRgb[0] = Texture0; st[0].srcRgb[1] = Constant; st[0].srcRgb[2] = Constant;
    st[0].funcRgb = MultiplyAdd;
    st[0].constant[0] = st[0].constant[1] = st[0].constant[2] = 0.5f;
    st[0].bufferWriteRgb = true;
    st[1].srcRgb[0] = Previous; st[1].srcRgb[1] = Constant;
    st[1].funcRgb = Dot3Rgb;
    for (int i = 0; i < 3; i++) st[1].constant[i] = clamp01(0.5f + neg[i] / (2.0f * s));
    st[1].bufferWriteRgb = true;
    st[2].srcRgb[0] = PreviousBuffer; st[2].srcRgb[1] = Constant;
    st[2].funcRgb = Dot3Rgb;
    for (int i = 0; i < 3; i++) st[2].constant[i] = clamp01(0.5f + pos[i] / (2.0f * s));
    st[3].srcRgb[0] = Texture0; st[3].opRgb[0] = Alpha; st[3].srcRgb[1] = Constant; st[3].srcRgb[2] = Previous;
    st[3].funcRgb = MultiplyAdd;
    st[3].constant[0] = st[3].constant[1] = st[3].constant[2] = clamp01(posOff / s);
    st[4].srcRgb[0] = Previous; st[4].srcRgb[1] = PreviousBuffer;
    st[4].funcRgb = Subtract;
    st[5].srcRgb[0] = Previous; st[5].srcRgb[1] = Constant;
    st[5].funcRgb = Subtract;
    st[5].constant[0] = st[5].constant[1] = st[5].constant[2] = clamp01(negOff / s);
    st[5].scaleRgb = (uint8_t)s;
    p.version = nextProgramVersion();
}

// Diagonal matrices with non-negative scales: out = c * d + tex.a * off+ - off-
static void diagonalProgram(CombinerProgram& p, const float d[3], const float off[3]) {
    float need = 0;
    for (int i = 0; i < 3; i++) need = std::fmax(need, std::fmax(d[i] + std::fmax(off[i], 0.0f), std::fmax(-off[i], 0.0f)));
    int s = need <= 1.001f ? 1 : need <= 2.001f ? 2 : 4;
    auto clamp01 = [](float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; };
    p = CombinerProgram();
    p.stageCount = 3;
    for (int k = 0; k < 3; k++) {
        p.stages[k].srcAlpha[0] = Texture0;
        p.stages[k].funcAlpha = Replace;
    }
    CombinerStage* st = p.stages;
    st[0].srcRgb[0] = Texture0; st[0].srcRgb[1] = Constant;
    st[0].funcRgb = Modulate;
    for (int i = 0; i < 3; i++) st[0].constant[i] = clamp01(d[i] / s);
    st[1].srcRgb[0] = Texture0; st[1].opRgb[0] = Alpha; st[1].srcRgb[1] = Constant; st[1].srcRgb[2] = Previous;
    st[1].funcRgb = MultiplyAdd;
    for (int i = 0; i < 3; i++) st[1].constant[i] = clamp01(std::fmax(off[i], 0.0f) / s);
    st[2].srcRgb[0] = Previous; st[2].srcRgb[1] = Constant;
    st[2].funcRgb = Subtract;
    for (int i = 0; i < 3; i++) st[2].constant[i] = clamp01(std::fmax(-off[i], 0.0f) / s);
    st[2].scaleRgb = (uint8_t)s;
    p.version = nextProgramVersion();
}

int ColorMatrixFilter::buildPasses(Pass out[4], bool writeAlpha) const {
    // effective matrix: mix with identity by `alpha`
    float m[20];
    for (int i = 0; i < 20; i++) m[i] = alpha * matrix[i] + (1 - alpha) * IDENTITY[i];
    const uint8_t A = writeAlpha ? 8 : 0;
    bool rowsEqual = true;
    for (int i = 0; i < 5; i++)
        if (std::fabs(m[i] - m[5 + i]) > 1e-5f || std::fabs(m[i] - m[10 + i]) > 1e-5f) rowsEqual = false;
    if (rowsEqual) {
        channelProgram(out[0].program, m);
        out[0].colorMask = (uint8_t)(7 | A);
        return 1;
    }
    bool diagonal = m[1] == 0 && m[2] == 0 && m[5] == 0 && m[7] == 0 && m[10] == 0 && m[11] == 0 && m[3] == 0 &&
                    m[8] == 0 && m[13] == 0 && m[0] >= 0 && m[6] >= 0 && m[12] >= 0;
    if (diagonal) {
        float d[3] = {m[0], m[6], m[12]}, off[3] = {m[4], m[9], m[14]};
        diagonalProgram(out[0].program, d, off);
        out[0].colorMask = (uint8_t)(7 | A);
        return 1;
    }
    for (int c = 0; c < 3; c++) {
        channelProgram(out[c].program, &m[c * 5]);
        out[c].colorMask = (uint8_t)((1 << c) | (c == 0 ? A : 0));
    }
    return 3;
}

void ColorMatrixFilter::apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) {
    bool writeAlpha = true;
    float key[21];
    std::memcpy(key, matrix, sizeof(matrix));
    key[20] = alpha;
    if (std::memcmp(key, built_, sizeof(key)) != 0 || builtAlpha_ != writeAlpha) {
        passCount_ = buildPasses(passes_, writeAlpha);
        std::memcpy(built_, key, sizeof(key));
        builtAlpha_ = writeAlpha;
    }
    BlendMode blend = last ? blendMode : BlendMode::None;
    for (int i = 0; i < passCount_; i++)
        r.drawTexturedQuad(input->source, input->uvs, area, &passes_[i].program, blend, 0xFFFFFF, 1, passes_[i].colorMask);
}

// ---------------------------------------------------------------------------------------------
// BlurFilter

int BlurFilter::levels() const {
    float s = strength < 2 ? 2 : strength;
    int l = (int)std::floor(std::log2(s) + 0.5f);
    return l < 1 ? 1 : l > 5 ? 5 : l;
}

void BlurFilter::apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) {
    RenderTargetDesc dest = r.currentTarget();
    int L = levels();
    int w = (int)input->source->width, h = (int)input->source->height;
    RenderTexture* chain[6] = {input, nullptr, nullptr, nullptr, nullptr, nullptr};
    int built = 0;
    // down: each level half the size of the previous one (bilinear = 2x2 box)
    for (int l = 1; l <= L; l++) {
        int lw = w >> l, lh = h >> l;
        if (lw < 1 || lh < 1) break;
        RenderTexture* rt = r.acquireFilterTexture(lw, lh);
        RenderTargetDesc d;
        d.texture = rt->source;
        d.width = lw;
        d.height = lh;
        d.view = area;
        r.bindTarget(d);
        r.device->setScissor(nullptr);
        r.device->setStencil(StencilMode::Off, 0);
        r.device->setViewOffset(0);
        r.device->clear(true, 0, 0, false);
        r.drawTexturedQuad(chain[l - 1]->source, chain[l - 1]->uvs, area, nullptr, BlendMode::None, 0xFFFFFF, 1);
        r.ctx.batcher.flush();
        chain[l] = rt;
        built = l;
    }
    // up: back through the levels (tent filtering)
    for (int l = built; l > 1; l--) {
        RenderTexture* dst = chain[l - 1];
        RenderTargetDesc d;
        d.texture = dst->source;
        d.width = (int)dst->source->width;
        d.height = (int)dst->source->height;
        d.view = area;
        r.bindTarget(d);
        r.device->setScissor(nullptr);
        r.device->setStencil(StencilMode::Off, 0);
        r.device->setViewOffset(0);
        r.drawTexturedQuad(chain[l]->source, chain[l]->uvs, area, nullptr, BlendMode::None, 0xFFFFFF, 1);
        r.ctx.batcher.flush();
    }
    r.rebindTarget(dest);
    RenderTexture* src = built ? chain[1] : input;
    r.drawTexturedQuad(src->source, src->uvs, area, nullptr, last ? blendMode : BlendMode::None, 0xFFFFFF, 1);
    r.ctx.batcher.flush();
    for (int l = 1; l <= built; l++) r.releaseFilterTexture(chain[l]);
}

}  // namespace two

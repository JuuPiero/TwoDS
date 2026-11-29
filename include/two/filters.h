// TwoDS - built-in filters within PICA limits (no fragment shaders: combiners, blending and
// resampling). See README "Filters" for what cannot be done (displacement, arbitrary shaders).
#pragma once
#include "renderer.h"

namespace two {

// Multiplies the whole filtered group by alpha (pixi.js AlphaFilter: one alpha for overlapping
// children instead of each child's alpha).
class AlphaFilter : public Filter {
public:
    float alpha;
    explicit AlphaFilter(float a = 1) : alpha(a) {}
    void apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) override;
};

// pixi.js ColorMatrixFilter: 5x4 matrix (row-major, offsets in 0..1 units), presets.
// PICA implementation: texture combiners (DOT3 against encoded rows). Rows equal to each other
// (greyscale) or without cross terms (brightness / tint / contrast) take one pass; general
// matrices take one pass per color channel (color write masks). Limits: coefficients within
// [-4, 4] (8-bit encoded, ~0.03 steps at |m| > 2), negative offsets assume opaque pixels,
// the alpha row may only scale / offset alpha.
class ColorMatrixFilter : public Filter {
public:
    float matrix[20];
    float alpha = 1;  // mix between the original and the filtered color

    ColorMatrixFilter();
    ~ColorMatrixFilter() override;
    void setMatrix(const float m[20], bool multiply = false);
    void reset();
    void brightness(float b, bool multiply = false);
    void tint(uint32_t color, bool multiply = false);
    void greyscale(float scale, bool multiply = false);
    void grayscale(float scale, bool multiply = false) { greyscale(scale, multiply); }
    void blackAndWhite(bool multiply = false);
    void hue(float degrees, bool multiply = false);
    void contrast(float amount, bool multiply = false);
    void saturate(float amount = 0, bool multiply = false);
    void desaturate() { saturate(-1); }
    void negative(bool multiply = false);
    void sepia(bool multiply = false);
    void technicolor(bool multiply = false);
    void polaroid(bool multiply = false);
    void toBGR(bool multiply = false);
    void kodachrome(bool multiply = false);
    void browni(bool multiply = false);
    void vintage(bool multiply = false);
    void night(float intensity = 0.1f, bool multiply = false);
    void predator(float amount, bool multiply = false);
    void lsd(bool multiply = false);

    void apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) override;

    // The combiner passes for the current matrix (exposed for host tests).
    struct Pass {
        CombinerProgram program;
        uint8_t colorMask;
    };
    int buildPasses(Pass out[4], bool writeAlpha) const;

private:
    Pass passes_[4];
    int passCount_ = 0;
    float built_[21];
    bool builtAlpha_ = false;
};

// Blur by repeated half-size resampling with bilinear filtering (a box / tent pyramid), then
// bilinear upscaling: strength ~ 2^levels pixels. Cheap on the PICA (no per-pixel kernels).
class BlurFilter : public Filter {
public:
    float strength;  // blur radius in pixels (2..64)
    explicit BlurFilter(float strength = 8) : strength(strength) { padding = strength; }
    int levels() const;
    void apply(Renderer& r, RenderTexture* input, const Rectangle& area, bool last) override;
};

}  // namespace two

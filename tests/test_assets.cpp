// JSON, Spritesheet parsing, Assets helpers, ColorMatrixFilter combiner programs (TEV simulator).
#include <cmath>
#include "assets/json.h"
#include "recording_device.h"
#include "test.h"

using namespace two;

TEST(json_parse) {
    json::Value v;
    std::string err;
    CHECK(json::parse("{\"a\": [1, 2.5, -3e2], \"b\": {\"c\": \"x\\u00e9\\n\"}, \"t\": true, \"n\": null}", v, &err));
    CHECK(v.get("a")->arr.size() == 3);
    CHECK_NEAR(v.get("a")->arr[2].num, -300, 0);
    CHECK(v.get("b")->string("c") == "x\xC3\xA9\n");
    CHECK(v.boolean("t"));
    CHECK(v.get("n")->type == json::Value::Null);
    CHECK(!json::parse("{\"a\": }", v, &err));
    CHECK(!err.empty());
}

TEST(spritesheet_parse) {
    const char* sheetJson = R"({
      "frames": {
        "hero_0.png": {"frame": {"x":0,"y":0,"w":16,"h":24}, "rotated": false, "trimmed": true,
                        "spriteSourceSize": {"x":2,"y":4,"w":16,"h":24}, "sourceSize": {"w":20,"h":32},
                        "anchor": {"x":0.5,"y":1}},
        "hero_1.png": {"frame": {"x":16,"y":0,"w":24,"h":16}, "rotated": true, "trimmed": false,
                        "spriteSourceSize": {"x":0,"y":0,"w":16,"h":24}, "sourceSize": {"w":16,"h":24}},
        "panel.png":  {"frame": {"x":0,"y":32,"w":32,"h":32}, "borders": {"left":4,"top":5,"right":6,"bottom":7}}
      },
      "animations": {"hero": ["hero_0.png", "hero_1.png"]},
      "meta": {"image": "sheet.png", "size": {"w":64,"h":64}, "scale": "1"}
    })";
    TextureSource* img = makeSource(64, 64);
    Spritesheet* s = Spritesheet::parse(sheetJson, "", img);
    CHECK(s != nullptr);
    if (!s) return;
    CHECK_EQ(s->textures.size(), 3);
    Texture* h0 = s->get("hero_0.png");
    CHECK(h0->hasTrim);
    CHECK_NEAR(h0->orig.width, 20, 0);
    CHECK_NEAR(h0->trim.x, 2, 0);
    CHECK_NEAR(h0->defaultAnchor.y, 1, 0);
    Texture* h1 = s->get("hero_1.png");
    CHECK_EQ(h1->rotate, 2);
    CHECK_NEAR(h1->frame.width, 16, 0);  // swapped back (rotated in the atlas)
    CHECK_NEAR(h1->frame.height, 24, 0);
    CHECK_NEAR(s->get("panel.png")->borderBottom, 7, 0);
    CHECK_EQ(s->animation("hero").size(), 2);
    CHECK(s->frameOrder[0] == "hero_0.png");
    // a sprite takes the frame's default anchor
    Sprite sp(h0);
    CHECK_NEAR(sp.anchor.x, 0.5, 0);
    NineSliceSprite ns(s->get("panel.png"));
    CHECK_NEAR(ns.leftWidth, 4, 0);
    CHECK_NEAR(ns.rightWidth, 6, 0);
    delete s;  // owns the image source
}

TEST(path_helpers) {
    CHECK(dirName("romfs:/a/b.png") == "romfs:/a/");
    CHECK(baseName("romfs:/a/DejaVuSans.ttf") == "DejaVuSans");
    CHECK(extension("x/y.T3X") == ".t3x");
    CHECK(joinPath("romfs:/a/", "b.png") == "romfs:/a/b.png");
    CHECK(joinPath("romfs:/a/", "sdmc:/b.png") == "sdmc:/b.png");
    CHECK(Assets::resolve("sdmc:/x.png") == "sdmc:/x.png");
}

// ---------------------------------------------------------------------------------------------
// A small TEV simulator (8-bit like the PICA, Citra's buffer timing) to check combiner programs.
namespace {
struct C4 {
    float r, g, b, a;
};
float q8(float v) { return std::round(std::fmin(std::fmax(v, 0.0f), 1.0f) * 255.0f) / 255.0f; }
C4 q8(C4 c) { return {q8(c.r), q8(c.g), q8(c.b), q8(c.a)}; }

C4 runTev(const CombinerProgram& p, C4 tex, C4 prim) {
    C4 prev{0, 0, 0, 0}, buf{p.bufferColor[0], p.bufferColor[1], p.bufferColor[2], p.bufferColor[3]};
    C4 pendingBuf[6];
    for (int i = 0; i < p.stageCount; i++) {
        const CombinerStage& s = p.stages[i];
        C4 cst{s.constant[0], s.constant[1], s.constant[2], s.constant[3]};
        // buffer value seen by stage i: written by stage i-2 (stage n's write visible from n+2)
        if (i >= 2) {
            const CombinerStage& w = p.stages[i - 2];
            if (w.bufferWriteRgb) { buf.r = pendingBuf[i - 2].r; buf.g = pendingBuf[i - 2].g; buf.b = pendingBuf[i - 2].b; }
            if (w.bufferWriteAlpha) buf.a = pendingBuf[i - 2].a;
        }
        auto src = [&](uint8_t k) -> C4 {
            switch (k) {
                case tev::Primary: return prim;
                case tev::Texture0: return tex;
                case tev::Constant: return cst;
                case tev::PreviousBuffer: return buf;
                default: return prev;
            }
        };
        auto opRgb = [&](C4 c, uint8_t o, float out[3]) {
            switch (o) {
                case tev::OneMinusColor: out[0] = 1 - c.r; out[1] = 1 - c.g; out[2] = 1 - c.b; break;
                case tev::Alpha: out[0] = out[1] = out[2] = c.a; break;
                case tev::OneMinusAlpha: out[0] = out[1] = out[2] = 1 - c.a; break;
                default: out[0] = c.r; out[1] = c.g; out[2] = c.b; break;
            }
        };
        float a[3][3];
        for (int k = 0; k < 3; k++) opRgb(src(s.srcRgb[k]), s.opRgb[k], a[k]);
        float r[3];
        for (int ch = 0; ch < 3; ch++) {
            float x = a[0][ch], y = a[1][ch], z = a[2][ch];
            switch (s.funcRgb) {
                case tev::Replace: r[ch] = x; break;
                case tev::Modulate: r[ch] = x * y; break;
                case tev::Add: r[ch] = x + y; break;
                case tev::Subtract: r[ch] = x - y; break;
                case tev::MultiplyAdd: r[ch] = x * y + z; break;
                case tev::Interpolate: r[ch] = x * z + y * (1 - z); break;
                case tev::Dot3Rgb:
                    r[ch] = 4 * ((a[0][0] - 0.5f) * (a[1][0] - 0.5f) + (a[0][1] - 0.5f) * (a[1][1] - 0.5f) +
                                 (a[0][2] - 0.5f) * (a[1][2] - 0.5f));
                    break;
                default: r[ch] = x; break;
            }
            r[ch] = q8(r[ch] * s.scaleRgb);
        }
        C4 asrc[3];
        for (int k = 0; k < 3; k++) asrc[k] = src(s.srcAlpha[k]);
        auto opA = [&](C4 c, uint8_t o) { return o == tev::OneMinusAlpha ? 1 - c.a : c.a; };
        float ax = opA(asrc[0], s.opAlpha[0]), ay = opA(asrc[1], s.opAlpha[1]), az = opA(asrc[2], s.opAlpha[2]);
        float ra;
        switch (s.funcAlpha) {
            case tev::Modulate: ra = ax * ay; break;
            case tev::Add: ra = ax + ay; break;
            case tev::MultiplyAdd: ra = ax * ay + az; break;
            default: ra = ax; break;
        }
        prev = C4{r[0], r[1], r[2], q8(ra * s.scaleAlpha)};
        pendingBuf[i] = prev;
    }
    return prev;
}

C4 reference(const float* m, C4 c) {
    // premultiplied input, pixi.js math on straight colors, premultiplied output (opaque inputs here)
    C4 o;
    o.r = m[0] * c.r + m[1] * c.g + m[2] * c.b + m[3] * c.a + m[4];
    o.g = m[5] * c.r + m[6] * c.g + m[7] * c.b + m[8] * c.a + m[9];
    o.b = m[10] * c.r + m[11] * c.g + m[12] * c.b + m[13] * c.a + m[14];
    o.a = c.a;
    return {q8(o.r), q8(o.g), q8(o.b), o.a};
}
}  // namespace

TEST(tint_programs) {
    C4 tex{0.5f, 0.5f, 0.5f, 0.5f}, prim{1, 0, 1, 0.5f};
    // premultiplied texture: out = tex * tint * alpha
    C4 o = runTev(programTintPremultiplied(), tex, prim);
    CHECK_NEAR(o.r, 0.25, 0.01);
    CHECK_NEAR(o.g, 0, 0.01);
    CHECK_NEAR(o.a, 0.25, 0.01);
    // straight texture: premultiplied by the texture alpha too
    o = runTev(programTintStraight(), tex, prim);
    CHECK_NEAR(o.r, 0.125, 0.01);
    CHECK_NEAR(o.a, 0.25, 0.01);
}

TEST(color_matrix_programs) {
    ColorMatrixFilter f;
    C4 samples[] = {{0.1f, 0.5f, 0.9f, 1}, {1, 1, 1, 1}, {0.8f, 0.2f, 0.3f, 1}, {0, 0, 0, 1}, {0.4f, 0.6f, 0.2f, 1}};
    auto check = [&](const char* name, int expectPasses) {
        ColorMatrixFilter::Pass passes[4];
        int n = f.buildPasses(passes, true);
        CHECK_EQ(n, expectPasses);
        float worst = 0;
        for (C4 c : samples) {
            C4 out{0, 0, 0, 1};
            for (int i = 0; i < n; i++) {
                C4 r = runTev(passes[i].program, q8(c), C4{1, 1, 1, 1});
                if (passes[i].colorMask & 1) out.r = r.r;
                if (passes[i].colorMask & 2) out.g = r.g;
                if (passes[i].colorMask & 4) out.b = r.b;
            }
            C4 ref = reference(f.matrix, c);
            worst = std::fmax(worst, std::fabs(out.r - ref.r));
            worst = std::fmax(worst, std::fabs(out.g - ref.g));
            worst = std::fmax(worst, std::fabs(out.b - ref.b));
        }
        if (worst > 0.035f) std::printf("  %s: worst error %.3f\n", name, worst);
        CHECK(worst <= 0.035f);
    };
    f.greyscale(0.33f);
    check("greyscale", 1);
    f.brightness(1.5f);
    check("brightness", 1);
    f.contrast(0.5f);
    check("contrast", 1);
    f.tint(0xFF8040);
    check("tint", 1);
    f.saturate(1);
    check("saturate", 3);
    f.desaturate();
    check("desaturate", 1);
    f.negative();
    check("negative", 3);
    f.sepia();
    check("sepia", 3);
    f.hue(120);
    check("hue", 3);
    f.toBGR();
    check("toBGR", 3);
    f.kodachrome();
    check("kodachrome", 3);
    f.polaroid();
    check("polaroid", 3);
    f.technicolor();
    check("technicolor", 3);
    f.lsd();
    check("lsd", 3);
    // alpha mixes towards the identity
    f.negative();
    f.alpha = 0;
    ColorMatrixFilter::Pass p[4];
    CHECK_EQ(f.buildPasses(p, true), 1);  // identity is diagonal
}

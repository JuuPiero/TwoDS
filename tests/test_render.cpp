// Renderer: batching decisions, culling, masks, render targets, filters, stereo layers.
#include "recording_device.h"
#include "test.h"

using namespace two;

namespace {
struct Fixture {
    RecordingDevice dev;
    Renderer r;
    Fixture(uint32_t vcap = 65536, uint32_t icap = 98304) : dev(vcap, icap) { r.init(&dev); }
    ~Fixture() { setCurrentDevice(nullptr); }
    RenderStats frame(Container* stage, int screen = 0) {
        dev.reset();
        r.beginFrame();
        RenderOptions o;
        o.screen = screen;
        r.render(stage, o);
        r.endFrame();
        return r.lastFrame;
    }
};
}  // namespace

TEST(batch_same_texture_one_draw) {
    Fixture f;
    TextureSource* s = makeSource(32, 32);
    Texture t(s);
    Container stage;
    for (int i = 0; i < 1000; i++) {
        Sprite* sp = stage.addChild(new Sprite(&t));
        sp->position.set((float)(i % 40) * 10, (float)(i / 40) * 10);
    }
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 1);
    CHECK_EQ(st.quads, 1000);
    CHECK_EQ(f.dev.draws[0].vertexCount, 4000);
    CHECK_EQ(f.dev.draws[0].indexCount, 6000);
    // vertex content of sprite 41 (second row, second column)
    const Vertex& v = f.dev.draws[0].vertices[41 * 4];
    CHECK_NEAR(v.x, 10, 0);
    CHECK_NEAR(v.y, 10, 0);
    CHECK_EQ(v.color, 0xFFFFFFFFu);
    // indices are relative to the batch
    CHECK_EQ(f.dev.draws[0].indices[6 * 41], 41 * 4);
    stage.destroyChildren();
    delete s;
}

TEST(batch_breaks_on_texture_and_blend) {
    Fixture f;
    TextureSource* s1 = makeSource(16, 16);
    TextureSource* s2 = makeSource(16, 16);
    Texture t1(s1), t2(s2);
    Texture f1(s1, Rectangle(0, 0, 8, 8)), f2(s1, Rectangle(8, 8, 8, 8));
    Container stage;
    // frames of one source batch together
    for (int i = 0; i < 10; i++) stage.addChild(new Sprite(i & 1 ? &f1 : &f2));
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 1);
    stage.destroyChildren();
    // alternating sources: one draw each
    for (int i = 0; i < 10; i++) stage.addChild(new Sprite(i & 1 ? &t1 : &t2));
    st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 10);
    CHECK_EQ(st.breaksTexture, 9);
    stage.destroyChildren();
    // blend mode change
    for (int i = 0; i < 6; i++) {
        Sprite* sp = stage.addChild(new Sprite(&t1));
        if (i >= 3) sp->blendMode = BlendMode::Add;
    }
    st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 2);
    CHECK_EQ(st.breaksBlend, 1);
    CHECK(f.dev.draws[1].state.blend == BlendMode::Add);
    stage.destroyChildren();
    // blend mode inherited by children (pixi.js v8 'inherit')
    Container* g = stage.addChild(new Container());
    g->blendMode = BlendMode::Screen;
    g->addChild(new Sprite(&t1));
    st = f.frame(&stage);
    CHECK(f.dev.draws[0].state.blend == BlendMode::Screen);
    stage.destroyChildren();
    delete s1;
    delete s2;
}

TEST(batch_tint_alpha_inherit) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    Container* g = stage.addChild(new Container());
    g->alpha = 0.5f;
    g->tint = 0xFF0000;
    Sprite* sp = g->addChild(new Sprite(&t));
    sp->tint = 0x80FF80;
    sp->alpha = 0.5f;
    f.frame(&stage);
    uint32_t c = f.dev.draws[0].vertices[0].color;
    CHECK_EQ(c & 255, 0x80);          // r = ff * 80
    CHECK_EQ((c >> 8) & 255, 0);      // g = 00 * ff
    CHECK_EQ(c >> 24, 64);            // alpha .25
    // alpha 0 / invisible: skipped
    sp->alpha = 0;
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 0);
    stage.destroyChildren();
    delete s;
}

TEST(batch_stream_full_restarts) {
    Fixture f(400, 600);  // 100 quads per stream
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    for (int i = 0; i < 250; i++) stage.addChild(new Sprite(&t));
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.quads, 250);
    CHECK_EQ(st.drawCalls, 3);
    CHECK_EQ(st.streamRestarts, 2);
    CHECK_EQ(st.breaksFull, 2);
    uint32_t total = 0;
    for (auto& d : f.dev.draws) total += d.indexCount;
    CHECK_EQ(total, 1500);
    stage.destroyChildren();
    delete s;
}

TEST(batch_graphics_and_sprites) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    stage.addChild(new Sprite(&t));
    Graphics* g = stage.addChild(new Graphics());
    g->rect(0, 0, 10, 10).fill(0xFF0000);
    g->circle(50, 50, 10).fill(0x00FF00, 0.5f);
    Graphics* g2 = stage.addChild(new Graphics());
    g2->rect(0, 0, 4, 4).fill(0x0000FF);
    stage.addChild(new Sprite(&t));
    RenderStats st = f.frame(&stage);
    // sprite | graphics (both, WHITE) + g2 | sprite
    CHECK_EQ(st.drawCalls, 3);
    CHECK(f.dev.draws[1].state.texture == Texture::WHITE()->source);
    // the circle chunk got its own color with alpha
    bool found = false;
    for (auto& v : f.dev.draws[1].vertices)
        if (v.color == packVertexColor(0x00FF00, 0.5f)) found = true;
    CHECK(found);
    stage.destroyChildren();
    delete s;
}

TEST(render_culling) {
    Fixture f;
    TextureSource* s = makeSource(16, 16);
    Texture t(s);
    Container stage;
    for (int i = 0; i < 10; i++) {
        Sprite* sp = stage.addChild(new Sprite(&t));
        sp->cullable = true;
        sp->x = i < 5 ? 10.0f : 1000.0f;
    }
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.quads, 5);
    CHECK_EQ(st.culled, 5);
    CHECK(stage.children[9]->culled);
    // cullArea on a container
    Container* group = stage.addChild(new Container());
    group->cullable = true;
    group->hasCullArea = true;
    group->cullArea = Rectangle(0, 0, 10, 10);
    group->x = -100;
    group->addChild(new Sprite(&t));
    st = f.frame(&stage);
    CHECK_EQ(st.culled, 6);
    stage.destroyChildren();
    delete s;
}

TEST(render_sorting_order) {
    Fixture f;
    TextureSource* s1 = makeSource(8, 8);
    TextureSource* s2 = makeSource(8, 8);
    Texture t1(s1), t2(s2);
    Container stage;
    stage.sortableChildren = true;
    Sprite* a = stage.addChild(new Sprite(&t1));
    Sprite* b = stage.addChild(new Sprite(&t2));
    a->zIndex = 10;
    f.frame(&stage);
    CHECK(f.dev.draws[0].state.texture == s2);
    CHECK(f.dev.draws[1].state.texture == s1);
    (void)b;
    stage.destroyChildren();
    delete s1;
    delete s2;
}

TEST(render_masks_scissor_and_stencil) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    // rectangle mask -> scissor
    Container* c = stage.addChild(new Container());
    Graphics* m = stage.addChild(new Graphics());
    m->rect(10, 20, 30, 40).fill(0xFFFFFF);
    m->x = 5;
    c->setMask(m);
    c->addChild(new Sprite(&t));
    RenderStats st = f.frame(&stage);
    CHECK(f.dev.hasOp("scissor:15,20,30,40"));
    CHECK_EQ(st.drawCalls, 1);  // the mask itself is not drawn
    CHECK(f.dev.draws[0].scissor);
    // circle mask -> stencil incr / test / decr
    m->clear();
    m->circle(50, 50, 20).fill(0xFFFFFF);
    st = f.frame(&stage);
    CHECK(f.dev.hasOp("stencil:incr:0"));
    CHECK(f.dev.hasOp("stencil:test:1"));
    CHECK(f.dev.hasOp("stencil:decr:1"));
    CHECK(f.dev.hasOp("stencil:off:0"));
    // draws: mask write, content, mask erase
    CHECK_EQ(st.drawCalls, 3);
    CHECK_EQ(f.dev.draws[0].state.colorMask, 0);
    CHECK(f.dev.draws[0].state.program && f.dev.draws[0].state.program->alphaTest);
    CHECK(f.dev.draws[1].stencil == StencilMode::Test);
    CHECK_EQ(f.dev.draws[1].stencilRef, 1);
    // rotated rectangle -> stencil
    m->clear();
    m->rect(0, 0, 10, 10).fill(0xFFFFFF);
    m->rotation = 0.3f;
    f.frame(&stage);
    CHECK(f.dev.hasOp("stencil:incr:0"));
    stage.destroyChildren();
    delete s;
}

TEST(render_masks_inverse_and_cutoff) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    Container* c = stage.addChild(new Container());
    Graphics* m = stage.addChild(new Graphics());
    m->rect(10, 20, 30, 40).fill(0xFFFFFF);  // would be a scissor, but inverse masks use the stencil
    c->setMask(m, true);
    CHECK(c->maskInverse());
    c->addChild(new Sprite(&t));
    RenderStats st = f.frame(&stage);
    CHECK(!f.dev.hasOp("scissor:10,20,30,40"));
    CHECK(f.dev.hasOp("stencil:incr:0"));
    CHECK(f.dev.hasOp("stencil:test:0"));   // outside: pixels the shape left at 0
    CHECK(f.dev.hasOp("stencil:decr:1"));
    CHECK_EQ(st.drawCalls, 3);
    CHECK(f.dev.draws[1].stencil == StencilMode::Test);
    CHECK_EQ(f.dev.draws[1].stencilRef, 0);
    // back to a normal mask: inverse flag cleared by setMask(m)
    c->setMask(m);
    CHECK(!c->maskInverse());
    // alpha cutoff of the mask's cut-out program
    m->clear();
    m->circle(50, 50, 20).fill(0xFFFFFF);
    m->maskAlphaCutoff = 0.25f;
    f.frame(&stage);
    CHECK(f.dev.draws[0].state.program && f.dev.draws[0].state.program->alphaTest);
    CHECK_NEAR(f.dev.draws[0].state.program->alphaRef, 0.25f, 1e-6f);
    stage.destroyChildren();
    delete s;
}

TEST(render_masks_under_root_transform) {
    // a stencil mask inside a root rendered with RenderOptions::transform keeps that transform
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    Container* c = stage.addChild(new Container());
    Graphics* m = stage.addChild(new Graphics());
    m->circle(10, 10, 5).fill(0xFFFFFF);
    c->setMask(m);
    c->addChild(new Sprite(&t));
    Matrix view(2, 0, 0, 2, 100, 50);
    for (int frame = 0; frame < 2; frame++) {
        f.dev.reset();
        f.r.beginFrame();
        RenderOptions o;
        o.transform = &view;
        f.r.render(&stage, o);
        f.r.endFrame();
        // draws: mask write, sprite, mask erase; the mask's circle sits around (120, 70)
        CHECK_EQ(f.dev.draws.size(), (size_t)3);
        float minX = 1e9f, maxX = -1e9f;
        for (const Vertex& v : f.dev.draws[0].vertices) {
            minX = std::min(minX, v.x);
            maxX = std::max(maxX, v.x);
        }
        CHECK_NEAR(minX, 110.0f, 0.5f);
        CHECK_NEAR(maxX, 130.0f, 0.5f);
        // the sprite after the mask still has the root transform
        CHECK_NEAR(f.dev.draws[1].vertices[0].x, 100.0f, 1e-3f);
        CHECK_NEAR(f.dev.draws[1].vertices[2].x, 116.0f, 1e-3f);
    }
    stage.destroyChildren();
    delete s;
}

TEST(mesh_vertex_alphas) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    MeshSimple* mesh = stage.addChild(new MeshSimple(&t, {0, 0, 10, 0, 10, 10}, {0, 0, 1, 0, 1, 1}, {0, 1, 2}));
    mesh->geometry()->alphas = {1.0f, 0.5f, 0.0f};
    mesh->alpha = 0.5f;
    f.frame(&stage);
    CHECK_EQ(f.dev.draws.size(), (size_t)1);
    const auto& v = f.dev.draws[0].vertices;
    CHECK_EQ(v[0].color, packVertexColor(0xFFFFFF, 0.5f));
    CHECK_EQ(v[1].color, packVertexColor(0xFFFFFF, 0.25f));
    CHECK_EQ(v[2].color, packVertexColor(0xFFFFFF, 0.0f));
    stage.destroyChildren();
    delete s;
}

TEST(render_texture_and_filters) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    Container* g = stage.addChild(new Container());
    g->addChild(new Sprite(&t));
    g->position.set(100, 50);
    AlphaFilter af(0.5f);
    g->filters.push_back(&af);
    RenderStats st = f.frame(&stage);
    // content into a render texture covering the bounds, then one quad into the screen
    CHECK(f.dev.hasOp("target:rt"));
    CHECK_EQ(st.drawCalls, 2);
    const RecordedDraw& last = f.dev.draws.back();
    CHECK(last.state.texture->isRenderTarget);
    CHECK_NEAR(last.vertices[0].x, 100, 0);
    CHECK_NEAR(last.vertices[0].y, 50, 0);
    CHECK_EQ(last.vertices[0].color >> 24, 128);
    CHECK(f.dev.targets[last.target].texture == nullptr);  // back on the screen
    // two filters: one intermediate texture
    BlurFilter blur(4);
    g->filters.insert(g->filters.begin(), &blur);
    st = f.frame(&stage);
    CHECK(st.drawCalls >= 4);
    g->filters.clear();
    // renderer.render into a RenderTexture
    RenderTexture* rt = RenderTexture::create(64, 32);
    f.dev.reset();
    f.r.beginFrame();
    RenderOptions o;
    o.target = rt;
    f.r.render(g, o);
    f.r.endFrame();
    CHECK(f.dev.targets[0].texture == rt->source);
    CHECK_EQ(f.dev.targets[0].width, 64);
    // generateTexture: local bounds
    RenderTexture* gt = f.r.generateTexture(g);
    CHECK_NEAR(gt->width(), 8, 0);
    CHECK_NEAR(f.dev.draws.back().vertices[0].x, 0, 1e-5);  // captured at the origin
    f.r.endFrame();
    rt->destroy(true);
    gt->destroy(true);
    stage.destroyChildren();
    delete s;
}

TEST(render_stereo_depth_layers) {
    Fixture f;
    TextureSource* s = makeSource(8, 8);
    Texture t(s);
    Container stage;
    Container* near = stage.addChild(new Container());
    near->depth3D = 10;
    near->addChild(new Sprite(&t));
    stage.addChild(new Sprite(&t));
    f.r.stereoSlider = 1;
    f.dev.reset();
    f.r.beginFrame();
    RenderOptions o;
    o.eye = 0;
    f.r.render(&stage, o);
    float leftOffset = f.dev.viewOffset;
    f.r.endFrame();
    CHECK_NEAR(leftOffset, 0, 0);  // restored after the layer
    // the layer was drawn separately (flushed around it)
    CHECK_EQ(f.r.lastFrame.drawCalls, 2);
    f.r.stereoSlider = 0;
    stage.destroyChildren();
    delete s;
}

TEST(tiling_and_particles) {
    Fixture f;
    TextureSource* pot = makeSource(16, 16);
    TextureSource* npot = makeSource(10, 10);
    Texture tp(pot), tn(npot);
    Container stage;
    TilingSprite* a = stage.addChild(new TilingSprite(&tp, 64, 32));
    CHECK(a->usesHardwareRepeat());
    RenderStats st = f.frame(&stage);
    CHECK_EQ(st.quads, 1);
    CHECK(pot->addressMode == AddressMode::Repeat);
    CHECK_NEAR(f.dev.draws[0].vertices[2].u, 4, 1e-5);  // 64 / 16 repeats
    a->visible = false;
    TilingSprite* b = stage.addChild(new TilingSprite(&tn, 25, 10));
    b->tilePosition.x = 5;
    CHECK(!b->usesHardwareRepeat());
    st = f.frame(&stage);
    CHECK_EQ(st.quads, 3);  // tiles at -5..5, 5..15, 15..25
    b->visible = false;
    ParticleContainer* pc = stage.addChild(new ParticleContainer(&tp, 100));
    for (int i = 0; i < 100; i++) {
        Particle p;
        p.x = (float)i;
        p.rotation = i * 0.1f;
        pc->addParticle(p);
    }
    st = f.frame(&stage);
    CHECK_EQ(st.drawCalls, 1);
    CHECK_EQ(st.quads, 100);
    stage.destroyChildren();
    delete pot;
    delete npot;
}

// The renderer's inline path for plain leaf sprites must produce exactly the vertices of the
// generic path (Sprite::_worldVertices): rotated / scaled / skewed parents and sprites, anchors,
// trimmed frames, sprites that only moved since the last frame, and an identity parent.
TEST(fast_sprite_path_matches_generic_path) {
    Fixture f;
    TextureSource* s = makeSource(64, 64);
    Texture plain(s, Rectangle(0, 0, 20, 30));
    Rectangle trim(3, 4, 10, 12);
    Texture trimmed(s, Rectangle(20, 0, 10, 12), Rectangle(0, 0, 16, 20), &trim, 0);
    Container stage;
    Container* identityLayer = stage.addChild(new Container());
    Container* turned = stage.addChild(new Container());
    turned->position.set(100, 50);
    turned->rotation = 0.6f;
    turned->scale.set(1.5f, -0.75f);
    turned->skew.set(0.1f, -0.2f);
    turned->pivot.set(5, 7);
    std::vector<Sprite*> sprites;
    for (int i = 0; i < 12; i++) {
        Container* parent = i < 6 ? identityLayer : turned;
        Sprite* sp = parent->addChild(new Sprite(i & 1 ? &trimmed : &plain));
        sp->position.set(10.0f * i + 0.25f, 7.0f * i - 3);
        sp->anchor.set(0.5f, i & 2 ? 1.0f : 0.25f);
        if (i % 3 == 1) sp->rotation = 0.3f * i;
        if (i % 3 == 2) sp->scale.set(-1.25f, 2);
        if (i == 5 || i == 11) sp->pivot.set(2, -3);
        sprites.push_back(sp);
    }
    for (int frame = 0; frame < 3; frame++) {
        if (frame == 1)  // only moved: the position-only update path
            for (Sprite* sp : sprites) sp->position.set(sp->x + 3.5f, sp->y - 1.25f);
        if (frame == 2) turned->rotation = -0.4f;  // parent changed: world recomputed
        RenderStats st = f.frame(&stage);
        CHECK_EQ(st.drawCalls, 1);
        CHECK_EQ(st.quads, 12);
        const std::vector<Vertex>& v = f.dev.draws[0].vertices;
        for (int i = 0; i < 12; i++) {
            const float* ref = sprites[i]->_worldVertices();
            for (int k = 0; k < 4; k++) {
                CHECK_NEAR(v[i * 4 + k].x, ref[k * 2], 1e-4f);
                CHECK_NEAR(v[i * 4 + k].y, ref[k * 2 + 1], 1e-4f);
            }
        }
        // a world transform equal to the full recomputation from scratch
        Matrix lt, wt;
        Sprite* probe = sprites[9];
        float c = std::cos(probe->rotation), sn = std::sin(probe->rotation);
        lt.a = c * probe->scale.x; lt.b = sn * probe->scale.x;
        lt.c = -sn * probe->scale.y; lt.d = c * probe->scale.y;
        lt.tx = probe->x - (probe->pivot.x * lt.a + probe->pivot.y * lt.c);
        lt.ty = probe->y - (probe->pivot.x * lt.b + probe->pivot.y * lt.d);
        Matrix::multiply(turned->worldTransform, lt, wt);
        CHECK_NEAR(probe->worldTransform.tx, wt.tx, 1e-3f);
        CHECK_NEAR(probe->worldTransform.ty, wt.ty, 1e-3f);
        CHECK_NEAR(probe->worldTransform.a, wt.a, 1e-5f);
        CHECK_NEAR(probe->worldTransform.c, wt.c, 1e-5f);
    }
    // a sprite leaving the fast path (onRender) draws the same quad
    float before[8];
    RenderStats st0 = f.frame(&stage);
    (void)st0;
    for (int k = 0; k < 4; k++) {
        before[k * 2] = f.dev.draws[0].vertices[7 * 4 + k].x;
        before[k * 2 + 1] = f.dev.draws[0].vertices[7 * 4 + k].y;
    }
    int calls = 0;
    sprites[7]->onRender = [&] { calls++; };
    f.frame(&stage);
    CHECK_EQ(calls, 1);
    for (int k = 0; k < 4; k++) {
        CHECK_NEAR(f.dev.draws[0].vertices[7 * 4 + k].x, before[k * 2], 1e-4f);
        CHECK_NEAR(f.dev.draws[0].vertices[7 * 4 + k].y, before[k * 2 + 1], 1e-4f);
    }
    stage.destroyChildren();
    delete s;
}

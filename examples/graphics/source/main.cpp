// TwoDS example: Graphics, meshes, tiling and nine-slice sprites.
// Top screen (Graphics): filled shapes (rect, roundRect, circle, ellipse, regularPoly, star,
// polygon), a shape with holes (cut), curves (bezier / quadratic / arc / arcTo), strokes with
// miter / bevel / round joins, butt / square / round caps, inner / centered / outer alignment,
// a translucent thick stroke (no darker overlaps at the joins), a texture fill.
// Bottom screen: MeshPlane warped every frame, MeshRope (snake), TilingSprite with hardware
// repeat (POT texture) and with CPU tiles (NPOT texture), NineSliceSprite panels of several sizes.
#include <3ds.h>
#include <cmath>
#include <two.h>

using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x202830;
    opt.bottomBackground = 0x283038;
    app.init(opt);

    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");
    Texture* tile = Assets::load<Texture>("tile.png");
    Texture* tileNpot = Assets::load<Texture>("tile_npot.png");
    Texture* rope = Assets::load<Texture>("rope.png");
    Texture* bunny = Assets::load<Texture>("bunny.png");

    // ---------------------------------------------------------------- top: shapes
    Graphics* g = app.stage.addChild(new Graphics());
    g->rect(8, 8, 40, 30).fill(0xE04848);
    g->roundRect(56, 8, 40, 30, 10).fill(0x48E048);
    g->circle(120, 23, 15).fill(0x4870F0);
    g->ellipse(160, 23, 22, 12).fill(0xF0C040);
    g->regularPoly(210, 23, 16, 6).fill(0xC060F0);
    g->star(250, 24, 5, 17, 7).fill(0xFFE060);
    g->poly({280, 8, 320, 8, 330, 38, 300, 25, 285, 38}).fill(0x40E0D0);
    // holes
    g->rect(340, 6, 52, 34).fill(0xF08030).circle(354, 23, 8).circle(378, 23, 8).cut();

    // curves (strokes)
    Graphics* c = app.stage.addChild(new Graphics());
    c->moveTo(10, 90).bezierCurveTo(40, 40, 70, 140, 100, 70).stroke(StrokeStyle(3, 0xFFFFFF));
    c->moveTo(110, 90).quadraticCurveTo(140, 40, 170, 90).stroke(StrokeStyle(3, 0x80FF80));
    c->arc(210, 75, 18, 0, PI * 1.5f).stroke(StrokeStyle(4, 0xFF8080));
    c->moveTo(240, 95).arcTo(270, 50, 300, 95, 15).lineTo(300, 95).stroke(StrokeStyle(3, 0x80C0FF));
    // a filled closed curve
    c->moveTo(320, 60).bezierCurveTo(400, 50, 400, 110, 340, 100).closePath().fill(0x6040A0).stroke(StrokeStyle(2, 0xC0A0FF));

    // joins: zig-zag polylines
    const LineJoin joins[3] = {LineJoin::Miter, LineJoin::Bevel, LineJoin::Round};
    const LineCap caps[3] = {LineCap::Butt, LineCap::Square, LineCap::Round};
    for (int i = 0; i < 3; i++) {
        Graphics* z = app.stage.addChild(new Graphics());
        StrokeStyle s(9, 0xF0F0F0);
        s.join = joins[i];
        s.cap = caps[i];
        float x0 = 12 + i * 80.0f;
        z->moveTo(x0, 150).lineTo(x0 + 20, 120).lineTo(x0 + 40, 150).lineTo(x0 + 60, 120).stroke(s);
        // the polyline itself (thin, red) to see the caps
        z->moveTo(x0, 150).lineTo(x0 + 20, 120).lineTo(x0 + 40, 150).lineTo(x0 + 60, 120).stroke(StrokeStyle(1, 0xFF2020));
    }
    // alignment: three squares with the same 8 px stroke (inner / centered / outer) around a guide
    const float aligns[3] = {1.0f, 0.5f, 0.0f};
    for (int i = 0; i < 3; i++) {
        Graphics* a = app.stage.addChild(new Graphics());
        float x = 255 + i * 48.0f;
        StrokeStyle s(8, 0x3090F0);
        s.alignment = aligns[i];
        a->rect(x, 118, 32, 32).fill(0x203048).stroke(s);
        a->rect(x, 118, 32, 32).stroke(StrokeStyle(1, 0xFFFF00));
    }
    // translucent thick stroke: joins must not be darker than the rest
    Graphics* tr = app.stage.addChild(new Graphics());
    StrokeStyle ts(14, 0x40FF40, 0.5f);
    ts.join = LineJoin::Round;
    tr->moveTo(20, 225).lineTo(60, 175).lineTo(100, 225).lineTo(140, 175).lineTo(180, 225).stroke(ts);
    // texture fill (repeat on a POT texture) clipped by a star, plus a texture rectangle
    Graphics* tf = app.stage.addChild(new Graphics());
    FillStyle fs;
    fs.texture = tile;
    tf->star(240, 200, 6, 34, 18).fill(fs).stroke(StrokeStyle(2, 0xFFFFFF));
    tf->texture(bunny, 0xFFFFFF, 290, 168, 26, 37);
    tf->texture(sheet->get("gem.png"), 0xFF80FF, 330, 175, 28, 28);

    // ---------------------------------------------------------------- bottom: meshes etc.
    MeshPlane* plane = app.bottom.addChild(new MeshPlane(sheet->get("panel.png"), 8, 8));
    plane->position.set(10, 10);
    plane->scale.set(3);
    std::vector<float> rest = plane->geometry()->positions;

    std::vector<Point> pts;
    for (int i = 0; i < 20; i++) pts.push_back(Point(i * 10.0f, 0));
    MeshRope* snake = app.bottom.addChild(new MeshRope(rope, pts));
    snake->position.set(100, 40);

    TilingSprite* hw = app.bottom.addChild(new TilingSprite(tile, 140, 70));
    hw->position.set(10, 110);
    TilingSprite* cpu = app.bottom.addChild(new TilingSprite(tileNpot, 140, 70));
    cpu->position.set(170, 110);

    Texture* panel = sheet->get("panel.png");
    const float sizes[3][2] = {{40, 40}, {100, 30}, {60, 50}};
    for (int i = 0; i < 3; i++) {
        NineSliceSprite* n = app.bottom.addChild(new NineSliceSprite(panel));
        n->setSize(sizes[i][0], sizes[i][1]);
        n->position.set(10 + i * 110.0f, 186);
    }

    float t = 0;
    int frame = 0;
    app.ticker.add([&](Ticker& tk) {
        t += tk.deltaTime / 60.0f;
        // warp the plane
        std::vector<float>& p = plane->geometry()->positions;
        for (size_t i = 0; i < p.size(); i += 2) {
            p[i] = rest[i] + std::sin(t * 2 + rest[i + 1] * 0.3f) * 2.0f;
            p[i + 1] = rest[i + 1] + std::cos(t * 2 + rest[i] * 0.3f) * 2.0f;
        }
        plane->geometry()->update();
        for (size_t i = 0; i < snake->points.size(); i++) snake->points[i].y = std::sin(t * 3 + i * 0.5f) * 15;
        hw->tilePosition.x = t * 20;
        hw->tileRotation = std::sin(t) * 0.3f;
        cpu->tilePosition.y = t * 15;
        if (++frame == 180) {
            const RenderStats& s = app.renderer.lastFrame;
            log("graphics: draws %u verts %u indices %u quads %u objects %u hwRepeat %d cpuTiles %d\n", s.drawCalls, s.vertices,
                s.indices, s.quads, s.objects, (int)hw->usesHardwareRepeat(), (int)!cpu->usesHardwareRepeat());
        }
    });
    app.run();
    return 0;
}

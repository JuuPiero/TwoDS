// Graphics geometry: triangulation, lines, shapes, hit tests, scissor detection.
#include <cmath>
#include "recording_device.h"
#include "test.h"

using namespace two;

static float trianglesArea(const std::vector<float>& xy, const std::vector<uint16_t>& idx, size_t i0 = 0, uint16_t base = 0) {
    double a = 0;
    for (size_t i = i0; i + 2 < idx.size(); i += 3) {
        const float* p = &xy[(idx[i] - base) * 2];
        const float* q = &xy[(idx[i + 1] - base) * 2];
        const float* r = &xy[(idx[i + 2] - base) * 2];
        a += std::fabs((q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])) * 0.5;
    }
    return (float)a;
}

TEST(triangulate_concave) {
    // an "L" shape, area 3
    std::vector<float> L = {0, 0, 2, 0, 2, 1, 1, 1, 1, 2, 0, 2};
    std::vector<uint16_t> idx;
    CHECK(geom::triangulate(L, {}, idx, 0));
    CHECK_EQ(idx.size(), 12);
    CHECK_NEAR(trianglesArea(L, idx), 3, 1e-5);
    // reversed winding works too
    std::vector<float> R;
    for (int i = 5; i >= 0; i--) { R.push_back(L[i * 2]); R.push_back(L[i * 2 + 1]); }
    idx.clear();
    CHECK(geom::triangulate(R, {}, idx, 0));
    CHECK_NEAR(trianglesArea(R, idx), 3, 1e-5);
    // star (10 points, concave)
    std::vector<float> star;
    for (int i = 0; i < 10; i++) {
        float r = (i & 1) ? 4.0f : 10.0f, a = PI * i / 5;
        star.push_back(std::cos(a) * r);
        star.push_back(std::sin(a) * r);
    }
    idx.clear();
    CHECK(geom::triangulate(star, {}, idx, 0));
    CHECK_EQ(idx.size(), 24);
    CHECK_NEAR(trianglesArea(star, idx), std::fabs(geom::signedArea(star.data(), 10)), 1e-3);
}

TEST(triangulate_holes) {
    std::vector<float> outer = {0, 0, 10, 0, 10, 10, 0, 10};
    std::vector<std::vector<float>> holes = {{3, 3, 7, 3, 7, 7, 3, 7}};
    std::vector<uint16_t> idx;
    CHECK(geom::triangulate(outer, holes, idx, 0));
    std::vector<float> all = outer;
    all.insert(all.end(), holes[0].begin(), holes[0].end());
    CHECK_NEAR(trianglesArea(all, idx), 100 - 16, 1e-3);
    // no triangle covers the hole center
    bool covered = false;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        Triangle t(all[idx[i] * 2], all[idx[i] * 2 + 1], all[idx[i + 1] * 2], all[idx[i + 1] * 2 + 1], all[idx[i + 2] * 2],
                   all[idx[i + 2] * 2 + 1]);
        if (t.contains(5, 5)) covered = true;
    }
    CHECK(!covered);
}

TEST(build_line_area) {
    // straight polyline: area = length x width, any join
    float pts[] = {0, 0, 50, 0, 100, 0};
    StrokeStyle s(4, 0xFFFFFF);
    std::vector<float> xy;
    std::vector<uint16_t> idx;
    geom::buildLine(pts, 3, false, s, xy, idx, 0);
    CHECK_NEAR(trianglesArea(xy, idx), 400, 1e-2);
    // square cap adds width / 2 at each end
    s.cap = LineCap::Square;
    xy.clear(); idx.clear();
    geom::buildLine(pts, 3, false, s, xy, idx, 0);
    CHECK_NEAR(trianglesArea(xy, idx), 416, 1e-2);
    // closed square outline 10x10, width 2 centered: 12^2 - 8^2 = 80 with miter joins
    float sq[] = {0, 0, 10, 0, 10, 10, 0, 10};
    StrokeStyle s2(2, 0xFFFFFF);
    xy.clear(); idx.clear();
    geom::buildLine(sq, 4, true, s2, xy, idx, 0);
    CHECK_NEAR(trianglesArea(xy, idx), 80, 1e-2);
    // alignment 1 = inside: 10^2 - 6^2 = 64; 0 = outside: 14^2 - 10^2 = 96
    s2.alignment = 1;
    xy.clear(); idx.clear();
    geom::buildLine(sq, 4, true, s2, xy, idx, 0);
    CHECK_NEAR(trianglesArea(xy, idx), 64, 1e-2);
    s2.alignment = 0;
    xy.clear(); idx.clear();
    geom::buildLine(sq, 4, true, s2, xy, idx, 0);
    CHECK_NEAR(trianglesArea(xy, idx), 96, 1e-2);
    // bevel joins cut the corners: less than the miter area
    s2.alignment = 0.5f;
    s2.join = LineJoin::Bevel;
    xy.clear(); idx.clear();
    geom::buildLine(sq, 4, true, s2, xy, idx, 0);
    float bevel = trianglesArea(xy, idx);
    CHECK_NEAR(bevel, 78, 1e-2);  // 4 corner triangles of 0.5
    s2.join = LineJoin::Round;
    xy.clear(); idx.clear();
    geom::buildLine(sq, 4, true, s2, xy, idx, 0);
    float round = trianglesArea(xy, idx);
    CHECK(round > bevel + 0.5f && round < 80 - 4 * (1 - PI / 4) + 0.01f);  // polygonal arcs
}

TEST(graphics_context_api) {
    Graphics g;
    g.rect(0, 0, 10, 20).fill(0xFF0000);
    Rectangle r;
    CHECK(g.isSingleRect(r));
    CHECK_NEAR(r.height, 20, 0);
    CHECK(g.containsPoint(5, 5));
    CHECK(!g.containsPoint(11, 5));
    // fill().stroke() share the path (pixi.js v8)
    g.stroke(StrokeStyle(2, 0x00FF00));
    CHECK_EQ(g.chunks.size(), 2);
    CHECK(!g.isSingleRect(r));
    CHECK_NEAR(g.bounds.minX, -1, 1e-5);
    g.clear();
    CHECK(g.chunks.empty());
    // holes with cut()
    g.rect(0, 0, 10, 10).fill(0xFFFFFF).circle(5, 5, 2).cut();
    CHECK(!g.containsPoint(5, 5));
    CHECK(g.containsPoint(1, 1));
    g.clear();
    // paths: moveTo / lineTo / closePath, curves, arc
    g.moveTo(0, 0).lineTo(10, 0).lineTo(10, 10).closePath().fill(0xFFFFFF);
    CHECK(g.containsPoint(8, 2));
    CHECK(!g.containsPoint(2, 8));
    g.clear();
    g.moveTo(0, 0).bezierCurveTo(10, 0, 10, 10, 0, 10).fill(0x123456);
    CHECK(g.containsPoint(5, 5));
    g.clear();
    g.arc(0, 0, 10, 0, PI).fill(0xFFFFFF);  // half disc (y > 0)
    CHECK(g.containsPoint(0, 5));
    CHECK(!g.containsPoint(0, -5));
    g.clear();
    g.roundRect(0, 0, 20, 20, 5).fill(0xFFFFFF);
    CHECK(!g.containsPoint(0.5f, 0.5f));
    CHECK(g.containsPoint(10, 10));
    g.clear();
    g.star(0, 0, 5, 10).fill(0xFFFFFF);
    g.regularPoly(30, 0, 10, 6).fill(0xFFFFFF);
    CHECK_EQ(g.chunks.size(), 2);
    CHECK(g.containsPoint(30, 0));
    // transforms applied to new points
    g.clear();
    g.translateTransform(100, 0).rect(0, 0, 10, 10).fill(0xFFFFFF);
    CHECK(g.containsPoint(105, 5));
}

TEST(mesh_plane_rope) {
    TextureSource* s = makeSource(32, 16);
    Texture t(s);
    MeshPlane plane(&t, 3, 2);
    CHECK_EQ(plane.geometry()->positions.size(), 12);
    CHECK_EQ(plane.geometry()->indices.size(), 12);
    CHECK_NEAR(plane.vertex(2, 1)[0], 32, 0);
    CHECK_NEAR(plane.vertex(2, 1)[1], 16, 0);
    MeshRope rope(&t, {{0, 0}, {50, 0}, {100, 0}});
    rope.points[1].y = 10;
    RecordingDevice dev;
    Renderer r;
    r.init(&dev);
    Container stage;
    stage.addChild(&rope);
    r.beginFrame();
    r.render(&stage);
    r.endFrame();
    stage.removeChild(&rope);
    CHECK_EQ(dev.draws.size(), 1);
    CHECK_EQ(dev.draws[0].vertexCount, 6);
    // middle pair moved down with the point (rope read every frame)
    CHECK(dev.draws[0].vertices[2].y > 5);
    // uvs: stretched 0..1 over the frame
    CHECK_NEAR(dev.draws[0].vertices[4].u, 1, 1e-5);
    setCurrentDevice(nullptr);
    delete s;
}

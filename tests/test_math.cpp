// Maths, shapes, colors, textures / uvs.
#include "recording_device.h"
#include "test.h"

using namespace two;

TEST(matrix_compose_invert) {
    Matrix m;
    m.setTransform(10, 20, 0, 0, 2, 3, PI / 2, 0, 0);
    Point p = m.apply(Point(1, 0));  // scale x 2, rotate 90: (0, 2) + (10, 20)
    CHECK_NEAR(p.x, 10, 1e-5);
    CHECK_NEAR(p.y, 22, 1e-5);
    Point q = m.applyInverse(p);
    CHECK_NEAR(q.x, 1, 1e-5);
    CHECK_NEAR(q.y, 0, 1e-5);
    Matrix inv = m;
    inv.invert();
    Matrix id;
    Matrix::multiply(m, inv, id);
    CHECK_NEAR(id.a, 1, 1e-5);
    CHECK_NEAR(id.d, 1, 1e-5);
    CHECK_NEAR(id.b, 0, 1e-5);
    CHECK_NEAR(id.tx, 0, 1e-4);
    // append = this * m; prepend = m * this
    Matrix t(1, 0, 0, 1, 5, 0), s(2, 0, 0, 2, 0, 0);
    Matrix a = t;
    a.append(s);  // scale then translate
    CHECK_NEAR(a.apply(Point(1, 1)).x, 7, 1e-6);
    Matrix b = t;
    b.prepend(s);  // translate then scale
    CHECK_NEAR(b.apply(Point(1, 1)).x, 12, 1e-6);
}

TEST(matrix_pivot_skew) {
    Matrix m;
    m.setTransform(0, 0, 10, 10, 1, 1, 0, 0, 0);
    Point p = m.apply(Point(10, 10));
    CHECK_NEAR(p.x, 0, 1e-6);
    CHECK_NEAR(p.y, 0, 1e-6);
    Matrix k;
    k.setTransform(0, 0, 0, 0, 1, 1, 0, 0.5f, 0);
    // skew.x shears x by y: x' = x - sin(-0.5)... pixi: c = -sin(-skewX) = sin(skewX)
    Point q = k.apply(Point(0, 10));
    CHECK_NEAR(q.x, 10 * std::sin(0.5f), 1e-5);
}

TEST(rectangle_bounds) {
    Rectangle a(0, 0, 10, 10), b(5, 5, 10, 10);
    CHECK(a.intersects(b));
    Rectangle f = a;
    f.fit(b);
    CHECK_NEAR(f.x, 5, 0);
    CHECK_NEAR(f.width, 5, 0);
    Rectangle e = a;
    e.enlarge(b);
    CHECK_NEAR(e.width, 15, 0);
    CHECK(a.contains(0, 0));
    CHECK(!a.contains(10, 5));
    Bounds bd;
    Matrix r;
    r.setTransform(0, 0, 0, 0, 1, 1, PI / 4, 0, 0);
    bd.addFrame(-1, -1, 1, 1, r);
    CHECK_NEAR(bd.maxX, std::sqrt(2.0f), 1e-5);
    CHECK_NEAR(bd.minY, -std::sqrt(2.0f), 1e-5);
}

TEST(shapes_contain) {
    Circle c(0, 0, 10);
    CHECK(c.contains(5, 5));
    CHECK(!c.contains(8, 8));
    Ellipse e(0, 0, 20, 5);
    CHECK(e.contains(15, 0));
    CHECK(!e.contains(0, 6));
    RoundedRectangle rr(0, 0, 100, 50, 20);
    CHECK(rr.contains(50, 25));
    CHECK(rr.contains(10, 25));
    CHECK(!rr.contains(1, 1));  // corner cut
    Polygon poly({0, 0, 10, 0, 10, 10, 5, 3, 0, 10});  // concave
    CHECK(poly.contains(2, 2));
    CHECK(!poly.contains(5, 8));
    Triangle t(0, 0, 10, 0, 0, 10);
    CHECK(t.contains(2, 2));
    CHECK(!t.contains(8, 8));
}

TEST(colors) {
    Color c;
    CHECK(Color::parse("#ff8000", c));
    CHECK_EQ(c.toNumber(), 0xff8000);
    CHECK(Color::parse("#0f0", c));
    CHECK_EQ(c.toNumber(), 0x00ff00);
    CHECK(Color::parse("red", c));
    CHECK_EQ(c.toNumber(), 0xff0000);
    CHECK(!Color::parse("nope", c));
    CHECK_EQ(multiplyColors(0xffffff, 0x123456), 0x123456);
    CHECK_EQ(multiplyColors(0xff0000, 0x00ff00), 0);
    CHECK_EQ(multiplyColors(0x808080, 0xffffff), 0x808080);
    uint32_t v = packVertexColor(0x112233, 0.5f);
    CHECK_EQ(v & 255, 0x11);
    CHECK_EQ((v >> 8) & 255, 0x22);
    CHECK_EQ((v >> 16) & 255, 0x33);
    CHECK_EQ(v >> 24, 128);
    CHECK_EQ(nextPow2(1), 8);
    CHECK_EQ(nextPow2(100), 128);
    CHECK_EQ(nextPow2(256), 256);
}

TEST(texture_uvs_pot_padding) {
    // NPOT image padded into POT storage: uvs cover only the content
    TextureSource* s = makeSource(100, 50);
    CHECK_EQ(s->allocWidth, 128);
    CHECK_EQ(s->allocHeight, 64);
    CHECK(!s->repeatable());
    Texture t(s);
    CHECK_NEAR(t.uvs.x1, 100.0 / 128, 1e-6);
    CHECK_NEAR(t.uvs.y2, 50.0 / 64, 1e-6);
    Texture f(s, Rectangle(10, 20, 30, 10));
    CHECK_NEAR(f.uvs.x0, 10.0 / 128, 1e-6);
    CHECK_NEAR(f.uvs.y0, 20.0 / 64, 1e-6);
    CHECK_NEAR(f.uvs.x2, 40.0 / 128, 1e-6);
    CHECK_NEAR(f.uvs.y2, 30.0 / 64, 1e-6);
    CHECK_NEAR(f.width(), 30, 0);
    delete s;
}

TEST(texture_rotated_frame) {
    // TexturePacker rotated frame: the 20x40 sprite is stored as 40x20 in the atlas
    TextureSource* s = makeSource(64, 64);
    Texture t(s, Rectangle(0, 0, 40, 20), Rectangle(0, 0, 20, 40), nullptr, 2);
    float W = 64;
    // top-left of the sprite samples the top-right of the atlas region (pixi.js groupD8)
    CHECK_NEAR(t.uvs.x0, 40 / W, 1e-6);
    CHECK_NEAR(t.uvs.y0, 0, 1e-6);
    CHECK_NEAR(t.uvs.x1, 40 / W, 1e-6);
    CHECK_NEAR(t.uvs.y1, 20 / W, 1e-6);
    CHECK_NEAR(t.uvs.x2, 0, 1e-6);
    CHECK_NEAR(t.uvs.y2, 20 / W, 1e-6);
    CHECK_NEAR(t.uvs.x3, 0, 1e-6);
    CHECK_NEAR(t.uvs.y3, 0, 1e-6);
    delete s;
}

TEST(texture_flipv_and_formats) {
    TextureSource* s = makeSource(16, 16);
    s->flipV = true;
    Texture t(s, Rectangle(0, 0, 16, 8));
    CHECK_NEAR(t.uvs.y0, 1, 1e-6);
    CHECK_NEAR(t.uvs.y3, 0.5, 1e-6);
    delete s;
    // premultiplication on upload
    uint8_t px[4] = {200, 100, 50, 128};
    TextureSource* p = TextureSource::fromPixels(px, 1, 1);
    CHECK(p->premultipliedAlpha);
    CHECK_EQ(p->pixels[0], (200 * 128 + 127) / 255);
    CHECK_EQ(p->pixels[3], 128);
    delete p;
    TextureSourceOptions o;
    o.format = TextureFormat::RGBA4;
    o.premultiplyOnUpload = false;
    uint8_t w[4] = {255, 0, 255, 255};
    TextureSource* q = TextureSource::fromPixels(w, 1, 1, o);
    uint16_t v;
    memcpy(&v, q->pixels.data(), 2);
    CHECK_EQ(v, 0xF0FF);
    CHECK_EQ(q->byteSize(), 8 * 8 * 2);
    delete q;
}

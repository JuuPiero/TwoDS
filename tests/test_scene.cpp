// Scene graph: transforms, dirty tracking, bounds, children, sorting, sprites.
#include "recording_device.h"
#include "test.h"

using namespace two;

TEST(container_world_transform) {
    Container root;
    Container* a = root.addChild(new Container());
    Container* b = a->addChild(new Container());
    a->x = 100;
    a->rotation = PI / 2;
    b->x = 10;
    b->scale.set(2);
    b->updateTransform();
    Point p = b->toGlobal(Point(1, 0));  // b: x2 + 10 -> (12, 0); a: rotate 90 -> (0, 12) + (100, 0)
    CHECK_NEAR(p.x, 100, 1e-4);
    CHECK_NEAR(p.y, 12, 1e-4);
    Point l = b->toLocal(Point(100, 12));
    CHECK_NEAR(l.x, 1, 1e-4);
    CHECK_NEAR(l.y, 0, 1e-4);
    CHECK_NEAR(a->angle(), 90, 1e-4);
    // pivot: rotates around (5, 5)
    Container c;
    c.pivot.set(5, 5);
    c.position.set(5, 5);
    c.rotation = PI;
    c.updateTransform();
    Point q = c.toGlobal(Point(5, 5));
    CHECK_NEAR(q.x, 5, 1e-4);
    CHECK_NEAR(q.y, 5, 1e-4);
    Point r = c.toGlobal(Point(0, 0));
    CHECK_NEAR(r.x, 10, 1e-4);
    CHECK_NEAR(r.y, 10, 1e-4);
}

TEST(container_dirty_ids) {
    Container root;
    Container* a = root.addChild(new Container());
    Container* b = a->addChild(new Container());
    b->updateTransform();
    uint32_t idA = a->_worldId(), idB = b->_worldId();
    b->updateTransform();  // nothing changed: ids stay
    CHECK_EQ(a->_worldId(), idA);
    CHECK_EQ(b->_worldId(), idB);
    a->x = 5;  // parent moves: both recompute
    b->updateTransform();
    CHECK(a->_worldId() != idA);
    CHECK(b->_worldId() != idB);
    uint32_t idA2 = a->_worldId();
    b->y = 3;  // child only
    b->updateTransform();
    CHECK_EQ(a->_worldId(), idA2);
    CHECK_NEAR(b->worldTransform.tx, 5, 0);
    CHECK_NEAR(b->worldTransform.ty, 3, 0);
    // reparenting invalidates
    Container* c = root.addChild(new Container());
    c->x = 50;
    c->addChild(b);
    b->updateTransform();
    CHECK_NEAR(b->worldTransform.tx, 50, 0);
}

TEST(container_children_ownership) {
    Container root;
    Container* a = root.addChild(new Container());
    Container* b = root.addChild(new Container());
    Container* c = root.addChildAt(new Container(), 0);
    CHECK_EQ(root.getChildIndex(c), 0);
    CHECK_EQ(root.getChildIndex(b), 2);
    root.swapChildren(a, b);
    CHECK_EQ(root.getChildIndex(a), 2);
    root.setChildIndex(a, 0);
    CHECK(root.getChildAt(0) == a);
    a->label = "hero";
    CHECK(root.getChildByLabel("hero") == a);
    Container* removed = root.removeChild(b);
    CHECK(removed == b && b->parent == nullptr);
    CHECK_EQ(root.children.size(), 2);
    delete b;  // caller owns it now
    // deleting a child detaches it from the parent
    delete c;
    CHECK_EQ(root.children.size(), 1);
    int added = 0;
    Container* d = new Container();
    d->on("added", [&](Event&) { added++; });
    root.addChild(d);
    CHECK_EQ(added, 1);
}

TEST(container_sort_stable) {
    Container root;
    root.sortableChildren = true;
    Container* k[5];
    int z[5] = {3, 1, 3, 0, 1};
    for (int i = 0; i < 5; i++) {
        k[i] = root.addChild(new Container());
        k[i]->zIndex = z[i];
    }
    root._sortIfNeeded();
    // 0(k3), 1(k1), 1(k4), 3(k0), 3(k2)
    CHECK(root.children[0] == k[3]);
    CHECK(root.children[1] == k[1]);
    CHECK(root.children[2] == k[4]);
    CHECK(root.children[3] == k[0]);
    CHECK(root.children[4] == k[2]);
    // Pia sorting key: layer * 65536 + order
    k[3]->zIndex = 2 * 65536 + 5;
    root._sortIfNeeded();
    CHECK(root.children[4] == k[3]);
}

TEST(sprite_vertices_anchor_trim) {
    TextureSource* s = makeSource(64, 64);
    // 20x10 frame trimmed out of a 40x30 original at (5, 8)
    Rectangle trim(5, 8, 20, 10);
    Texture t(s, Rectangle(0, 0, 20, 10), Rectangle(0, 0, 40, 30), &trim, 0);
    Container root;
    Sprite* sp = root.addChild(new Sprite(&t));
    sp->anchor.set(0.5f);
    sp->position.set(100, 50);
    sp->updateTransform();
    const float* v = sp->_worldVertices();
    CHECK_NEAR(v[0], 100 - 20 + 5, 1e-5);
    CHECK_NEAR(v[1], 50 - 15 + 8, 1e-5);
    CHECK_NEAR(v[4], 100 - 20 + 25, 1e-5);
    CHECK_NEAR(v[5], 50 - 15 + 18, 1e-5);
    CHECK_NEAR(sp->width(), 40, 0);
    sp->setWidth(80);
    CHECK_NEAR(sp->scale.x, 2, 1e-6);
    Rectangle b = sp->getBounds();
    CHECK_NEAR(b.width, 40, 1e-4);  // trimmed quad x2
    // hit test uses the untrimmed frame
    CHECK(sp->_containsOwn(-19, -14));
    CHECK(!sp->_containsOwn(21, 0));
    root.removeChild(sp);
    delete sp;
    delete s;
}

TEST(container_bounds_and_size) {
    TextureSource* s = makeSource(10, 10);
    Texture t(s);
    Container root;
    Container* g = root.addChild(new Container());
    Sprite* a = g->addChild(new Sprite(&t));
    Sprite* b = g->addChild(new Sprite(&t));
    b->position.set(30, 20);
    g->position.set(5, 5);
    Rectangle r = g->getBounds();
    CHECK_NEAR(r.x, 5, 1e-5);
    CHECK_NEAR(r.width, 40, 1e-5);
    CHECK_NEAR(r.height, 30, 1e-5);
    Rectangle lb = g->getLocalBounds();
    CHECK_NEAR(lb.x, 0, 1e-5);
    g->setWidth(80);
    CHECK_NEAR(g->scale.x, 2, 1e-5);
    CHECK_NEAR(g->width(), 80, 1e-4);
    b->visible = false;  // invisible children do not count
    CHECK_NEAR(g->getLocalBounds().width, 10, 1e-5);
    (void)a;
    root.destroyChildren();
    delete s;
}

TEST(nine_slice_grid) {
    TextureSource* s = makeSource(32, 32);
    Texture t(s);
    NineSliceSprite n(&t, 8, 8, 8, 8);
    n.setSize(100, 40);
    float xy[32], uv[32];
    n.buildGrid(xy, uv);
    CHECK_NEAR(xy[2], 8, 0);       // column 1
    CHECK_NEAR(xy[4], 92, 0);      // column 2 = w - right
    CHECK_NEAR(xy[6], 100, 0);
    CHECK_NEAR(xy[2 * 4 * 2 + 1], 32, 0);  // row 2 y = h - bottom
    CHECK_NEAR(uv[2], 8.0 / 32, 1e-6);
    CHECK_NEAR(uv[4], 24.0 / 32, 1e-6);
    // smaller than the borders: borders shrink
    n.setSize(8, 40);
    n.buildGrid(xy, uv);
    CHECK_NEAR(xy[2], 4, 1e-6);
    CHECK_NEAR(xy[4], 4, 1e-6);
    delete s;
}

TEST(animated_sprite_frames) {
    TextureSource* s = makeSource(32, 8);
    std::vector<Texture*> frames;
    for (int i = 0; i < 4; i++) frames.push_back(new Texture(s, Rectangle(i * 8.0f, 0, 8, 8)));
    AnimatedSprite a(frames, false);
    int changes = 0, loops = 0, completes = 0;
    a.onFrameChange = [&](int) { changes++; };
    a.onLoop = [&]() { loops++; };
    a.onComplete = [&]() { completes++; };
    a.animationSpeed = 0.5f;
    a.play();
    a.update(1);
    CHECK_EQ(a.currentFrame(), 0);
    a.update(1);
    CHECK_EQ(a.currentFrame(), 1);
    CHECK(a.texture() == frames[1]);
    for (int i = 0; i < 6; i++) a.update(1);  // 8 frames * 0.5 = 4 -> wrapped to 0
    CHECK_EQ(a.currentFrame(), 0);
    CHECK_EQ(loops, 1);
    a.loop = false;
    for (int i = 0; i < 20; i++) a.update(1);
    CHECK_EQ(completes, 1);
    CHECK(!a.playing());
    CHECK_EQ(a.currentFrame(), 3);
    CHECK(changes >= 4);
    for (Texture* t : frames) delete t;
    delete s;
}

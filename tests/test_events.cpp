// Events (hit testing, bubbling, taps), EventEmitter, Ticker.
#include "recording_device.h"
#include "test.h"

using namespace two;

TEST(emitter_on_off_once) {
    Container c;
    int a = 0, b = 0, p = 0;
    uint32_t id = c.on("ping", [&](Event&) { a++; });
    c.once("ping", [&]() { b++; });
    c.on("pointerdown", [&](FederatedPointerEvent& e) { p += (int)e.global.x; });
    c.emit("ping");
    c.emit("ping");
    CHECK_EQ(a, 2);
    CHECK_EQ(b, 1);
    c.off(id);
    c.emit("ping");
    CHECK_EQ(a, 2);
    CHECK_EQ(c.listenerCount(eventType("ping")), 0);
    FederatedPointerEvent e;
    e.type = eventType("pointerdown");
    e.global = Point(7, 0);
    c.emit(e);
    CHECK_EQ(p, 7);
}

TEST(hit_test_modes) {
    TextureSource* s = makeSource(20, 20);
    Texture t(s);
    Container stage;
    EventSystem ev;
    ev.setRoot(&stage);
    Sprite* a = stage.addChild(new Sprite(&t));
    Sprite* b = stage.addChild(new Sprite(&t));
    b->x = 10;
    CHECK(ev.hitTest(5, 5) == nullptr);  // passive by default
    a->eventMode = EventMode::Static;
    b->eventMode = EventMode::Static;
    CHECK(ev.hitTest(15, 5) == b);  // top-most first
    CHECK(ev.hitTest(5, 5) == a);
    b->visible = false;
    CHECK(ev.hitTest(15, 5) == a);
    b->visible = true;
    // hitArea overrides the texture rectangle
    b->setHitArea(new Circle(10, 10, 3));
    CHECK(ev.hitTest(15, 5) == a);
    CHECK(ev.hitTest(20, 10) == b);
    // interactive container with passive children: the container is the target
    Container* group = stage.addChild(new Container());
    group->eventMode = EventMode::Static;
    group->position.set(100, 100);
    Sprite* inner = group->addChild(new Sprite(&t));
    CHECK(ev.hitTest(105, 105) == group);
    inner->eventMode = EventMode::Static;
    CHECK(ev.hitTest(105, 105) == inner);
    group->interactiveChildren = false;  // plain containers have no shape of their own
    CHECK(ev.hitTest(105, 105) == nullptr);
    group->setHitArea(new RectangleShape(0, 0, 20, 20));
    CHECK(ev.hitTest(105, 105) == group);
    group->eventMode = EventMode::None;
    CHECK(ev.hitTest(105, 105) == nullptr);
    // rotated / scaled objects use their inverse transform
    Sprite* r = stage.addChild(new Sprite(&t));
    r->eventMode = EventMode::Static;
    r->anchor.set(0.5f);
    r->position.set(200, 200);
    r->rotation = PI / 4;
    r->scale.set(2);
    CHECK(ev.hitTest(200, 225) == r);   // within the rotated 40x40 square (half diagonal 28)
    CHECK(ev.hitTest(222, 222) == nullptr);
    stage.destroyChildren();
    delete s;
}

TEST(pointer_events_flow) {
    TextureSource* s = makeSource(20, 20);
    Texture t(s);
    Container stage;
    EventSystem ev;
    ev.setRoot(&stage);
    Container* parent = stage.addChild(new Container());
    parent->eventMode = EventMode::Static;
    Sprite* btn = parent->addChild(new Sprite(&t));
    btn->eventMode = EventMode::Static;
    std::vector<std::string> log;
    auto rec = [&](const char* tag) {
        return [&log, tag](FederatedPointerEvent& e) {
            log.push_back(std::string(tag) + ":" + e.typeName + (e.currentTarget == e.target ? "@target" : "@bubble"));
        };
    };
    btn->on("pointerdown", rec("btn"));
    parent->on("pointerdown", rec("parent"));
    btn->on("pointertap", rec("btn"));
    btn->on("pointerup", rec("btn"));
    btn->on("pointerupoutside", rec("btn"));
    btn->on("pointerover", rec("btn"));
    btn->on("pointerout", rec("btn"));
    btn->on("pointermove", rec("btn"));
    // press, move a bit, release inside -> tap
    ev.update(true, 5, 5, 0);
    ev.update(true, 8, 5, 16);
    ev.update(false, 0, 0, 32);
    std::vector<std::string> expect = {"btn:pointerover@target", "btn:pointerdown@target", "parent:pointerdown@bubble",
                                       "btn:pointermove@target", "btn:pointerup@target", "btn:pointertap@target",
                                       "btn:pointerout@target"};
    CHECK_EQ(log.size(), expect.size());
    for (size_t i = 0; i < expect.size() && i < log.size(); i++) {
        if (log[i] != expect[i]) std::printf("  got %s expected %s\n", log[i].c_str(), expect[i].c_str());
        CHECK(log[i] == expect[i]);
    }
    // stopPropagation keeps the parent from seeing it
    log.clear();
    btn->on("pointerdown", [](FederatedPointerEvent& e) { e.stopPropagation(); });
    ev.update(true, 5, 5, 100);
    bool parentSaw = false;
    for (auto& l : log) parentSaw |= l.rfind("parent", 0) == 0;
    CHECK(!parentSaw);
    // drag out and release outside -> pointerupoutside, no tap
    log.clear();
    ev.update(true, 60, 60, 116);
    ev.update(false, 0, 0, 132);
    bool tap = false, outside = false;
    for (auto& l : log) {
        tap |= l == "btn:pointertap@target";
        outside |= l == "btn:pointerupoutside@target";
    }
    CHECK(!tap);
    CHECK(outside);
    // local position of the event
    btn->x = 50;
    Point lp;
    btn->on("pointerdown", [&](FederatedPointerEvent& e) { lp = e.getLocalPosition(btn); });
    ev.update(true, 55, 3, 200);
    ev.update(false, 0, 0, 216);
    CHECK_NEAR(lp.x, 5, 1e-5);
    CHECK_NEAR(lp.y, 3, 1e-5);
    stage.destroyChildren();
    delete s;
}

TEST(ticker_priorities_delta) {
    Ticker t;
    t.start();
    std::vector<int> order;
    t.add([&](Ticker&) { order.push_back(0); });
    t.add([&](Ticker&) { order.push_back(1); }, UPDATE_PRIORITY::HIGH);
    t.add([&](Ticker&) { order.push_back(2); }, UPDATE_PRIORITY::LOW);
    uint32_t once = t.addOnce([&](Ticker&) { order.push_back(3); }, UPDATE_PRIORITY::INTERACTION);
    (void)once;
    t.update(1000);
    CHECK_EQ(order.size(), 4);
    CHECK_EQ(order[0], 3);
    CHECK_EQ(order[1], 1);
    CHECK_EQ(order[2], 0);
    CHECK_EQ(order[3], 2);
    order.clear();
    t.update(1000 + 1000.0 / 30);  // 30 FPS frame
    CHECK_EQ(order.size(), 3);
    CHECK_NEAR(t.deltaTime, 2, 1e-3);
    CHECK_NEAR(t.deltaMS, 1000.0 / 30, 1e-3);
    t.speed = 0.5f;
    t.update(1000 + 2000.0 / 30);
    CHECK_NEAR(t.deltaTime, 1, 1e-3);
    // capped by minFPS (100 ms)
    t.speed = 1;
    t.update(5000);
    CHECK_NEAR(t.deltaMS, 100, 1e-3);
    // removal and addition during an update
    Ticker u;
    u.start();
    int runs = 0;
    uint32_t idB = 0;
    u.add([&](Ticker& tk) {
        runs++;
        tk.remove(idB);
        tk.add([&](Ticker&) { runs += 100; });
    });
    idB = u.add([&](Ticker&) { runs += 10; });
    u.update(0);
    CHECK_EQ(runs, 1);  // B removed before it ran, the new one runs next frame
    u.update(16);
    CHECK(runs >= 102);
    CHECK(u.count() >= 2);
}

TEST(culler_shared) {
    TextureSource* s = makeSource(10, 10);
    Texture t(s);
    Container stage;
    Sprite* a = stage.addChild(new Sprite(&t));
    Sprite* b = stage.addChild(new Sprite(&t));
    a->cullable = b->cullable = true;
    b->x = 500;
    Culler::shared().cull(&stage, Rectangle(0, 0, 400, 240));
    CHECK(!a->culled);
    CHECK(b->culled);
    stage.destroyChildren();
    delete s;
}

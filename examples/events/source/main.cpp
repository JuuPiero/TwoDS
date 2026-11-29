// TwoDS example: federated pointer events on the touch screen + the Input helper.
// Bottom screen: two buttons (pointerover / out / down / up / upoutside / tap change their look and
// counters), draggable bunnies (pointerdown + globalpointermove + pointerup / upoutside), a slider,
// a sprite with a circular hitArea, an event log. The parent panel also listens to pointerdown
// (bubbling; the second button stops propagation).
// Top screen: a walker moved with the D-pad / circle pad (Input::axis), A jumps, and a mirror of
// the bottom state.
// Without a real touch (Citra screenshots), a scripted touch sequence is injected through
// Application::inputHook after 1 second: tap button 1, drag a bunny, press button 2 and release
// outside, tap the round sprite, move the slider. The resulting counters are logged.
#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <deque>
#include <two.h>

using namespace two;

int main() {
    Application app;
    ApplicationOptions opt;
    opt.background = 0x204060;
    opt.bottomBackground = 0x182028;
    app.init(opt);
    Spritesheet* sheet = Assets::load<Spritesheet>("sheet.json");
    Texture* panelTex = sheet->get("panel.png");

    TextStyle st;
    st.fontFamily = "font8x8";
    st.fontSize = 8;

    std::deque<std::string> logLines;
    BitmapText* logText = nullptr;
    auto addLog = [&](const std::string& s) {
        logLines.push_back(s);
        while (logLines.size() > 7) logLines.pop_front();
        std::string all;
        for (auto& l : logLines) all += l + "\n";
        if (logText) logText->setText(all);
    };

    // panel listening to bubbling pointerdown
    Container* panel = app.bottom.addChild(new Container());
    panel->eventMode = EventMode::Static;
    panel->setHitArea(new RectangleShape(0, 0, 320, 240));
    int panelDowns = 0;
    panel->on("pointerdown", [&](FederatedPointerEvent& e) {
        panelDowns++;
        addLog(std::string("panel got pointerdown (") + (e.target == panel ? "itself" : "bubbled") + ")");
    });

    // ---- buttons
    struct Button {
        NineSliceSprite* bg;
        BitmapText* label;
        int taps = 0, downs = 0, outside = 0;
    };
    Button buttons[2];
    for (int i = 0; i < 2; i++) {
        Button& b = buttons[i];
        b.bg = panel->addChild(new NineSliceSprite(panelTex));
        b.bg->setSize(110, 34);
        b.bg->position.set(8 + i * 120.0f, 8);
        b.bg->eventMode = EventMode::Static;
        b.label = b.bg->addChild(new BitmapText(i ? "Button 2" : "Button 1", st));
        b.label->position.set(12, 13);
        NineSliceSprite* bg = b.bg;
        Button* bp = &b;
        bg->on("pointerover", [bg]() { bg->tint = 0xC0FFC0; });
        bg->on("pointerout", [bg]() { bg->tint = 0xFFFFFF; });
        bg->on("pointerdown", [&, bg, bp, i](FederatedPointerEvent& e) {
            bg->scale.set(0.95f);
            bp->downs++;
            addLog(std::string("button ") + std::to_string(i + 1) + " down");
            if (i == 1) e.stopPropagation();  // the panel does not see it
        });
        bg->on("pointerup", [bg]() { bg->scale.set(1); });
        bg->on("pointerupoutside", [&, bg, bp, i]() {
            bg->scale.set(1);
            bp->outside++;
            addLog(std::string("button ") + std::to_string(i + 1) + " upoutside");
        });
        bg->on("pointertap", [&, bp, i](FederatedPointerEvent& e) {
            bp->taps++;
            addLog(std::string("button ") + std::to_string(i + 1) + " tap #" + std::to_string(bp->taps));
        });
    }

    // ---- draggable bunnies
    Sprite* dragging = nullptr;
    Point dragOffset{0, 0};
    std::vector<Sprite*> bunnies;
    for (int i = 0; i < 3; i++) {
        Sprite* b = panel->addChild(new Sprite(sheet->get("bunny.png")));
        b->anchor.set(0.5f);
        b->position.set(30 + i * 40.0f, 80);
        b->eventMode = EventMode::Static;
        b->tint = i == 0 ? 0xFFFFFF : i == 1 ? 0xFFC0C0 : 0xC0C0FF;
        b->on("pointerdown", [&, b](FederatedPointerEvent& e) {
            dragging = b;
            b->alpha = 0.6f;
            Point p = e.getLocalPosition(b->parent);
            dragOffset = Point(b->x - p.x, b->y - p.y);
            addLog("drag start");
        });
        bunnies.push_back(b);
    }
    panel->on("globalpointermove", [&](FederatedPointerEvent& e) {
        if (!dragging) return;
        Point p = e.getLocalPosition(dragging->parent);
        dragging->position.set(p.x + dragOffset.x, p.y + dragOffset.y);
    });
    auto endDrag = [&]() {
        if (!dragging) return;
        dragging->alpha = 1;
        char b[48];
        snprintf(b, sizeof(b), "drag end at %.0f,%.0f", dragging->x, dragging->y);
        addLog(b);
        dragging = nullptr;
    };
    panel->on("pointerup", endDrag);
    panel->on("pointerupoutside", endDrag);

    // ---- slider
    Graphics* track = panel->addChild(new Graphics());
    track->roundRect(0, -3, 140, 6, 3).fill(0x506070);
    track->position.set(170, 80);
    Graphics* knob = track->addChild(new Graphics());
    knob->circle(0, 0, 9).fill(0xF0C040).stroke(StrokeStyle(2, 0x806010));
    knob->eventMode = EventMode::Static;
    knob->setHitArea(new Circle(0, 0, 14));
    bool sliding = false;
    float value = 0;
    BitmapText* valueText = panel->addChild(new BitmapText("value 0.00", st));
    valueText->position.set(170, 94);
    knob->on("pointerdown", [&]() { sliding = true; });
    knob->on("globalpointermove", [&](FederatedPointerEvent& e) {
        if (!sliding) return;
        Point p = e.getLocalPosition(track);
        knob->x = std::fmin(std::fmax(p.x, 0.0f), 140.0f);
        value = knob->x / 140;
        char b[32];
        snprintf(b, sizeof(b), "value %.2f", value);
        valueText->setText(b);
    });
    auto stopSlide = [&]() { sliding = false; };
    knob->on("pointerup", stopSlide);
    knob->on("pointerupoutside", stopSlide);

    // ---- round hit area
    Sprite* coin = panel->addChild(new AnimatedSprite(sheet->animation("coin")));
    static_cast<AnimatedSprite*>(coin)->animationSpeed = 0.15f;
    static_cast<AnimatedSprite*>(coin)->play();
    coin->anchor.set(0.5f);
    coin->scale.set(3);
    coin->position.set(280, 130);
    coin->eventMode = EventMode::Static;
    coin->setHitArea(new Circle(0, 0, 7));
    int coinTaps = 0;
    coin->on("pointertap", [&]() {
        coinTaps++;
        addLog("coin tapped (circle hit area)");
    });

    logText = panel->addChild(new BitmapText("", st));
    logText->position.set(8, 160);
    addLog("touch the bottom screen");

    // ---- top screen: Input helper
    AnimatedSprite* walker = app.stage.addChild(new AnimatedSprite(sheet->animation("walk")));
    walker->updateAnchor = true;
    walker->animationSpeed = 0.15f;
    walker->scale.set(2);
    walker->position.set(200, 200);
    Graphics* floorG = app.stage.addChild(new Graphics());
    floorG->rect(0, 200, 400, 40).fill(0x305020);
    float vy = 0;
    BitmapText* topInfo = app.stage.addChild(new BitmapText("", st));
    topInfo->position.set(6, 6);
    topInfo->editStyle().fontSize = 8;

    // ---- scripted touches when nobody touches (Citra screenshot)
    int frame = 0;
    bool realTouch = false;
    struct Step {
        int frame;
        bool down;
        float x, y;
    };
    std::vector<Step> script;
    auto press = [&](int f, float x, float y, int hold) {
        script.push_back({f, true, x, y});
        script.push_back({f + hold, false, x, y});
    };
    auto drag = [&](int f, float x0, float y0, float x1, float y1, int frames) {
        for (int k = 0; k <= frames; k++)
            script.push_back({f + k, true, x0 + (x1 - x0) * k / frames, y0 + (y1 - y0) * k / frames});
        script.push_back({f + frames + 1, false, x1, y1});
    };
    press(60, 60, 25, 5);                 // tap button 1
    drag(80, 70, 80, 120, 130, 30);       // drag bunny 2 down-right
    drag(130, 180, 25, 300, 120, 10);     // press button 2, release outside
    press(160, 280, 130, 4);              // tap the coin (inside its circle)
    press(170, 258, 108, 4);              // outside the circle (corner of the sprite): no tap
    drag(180, 170, 80, 260, 85, 20);      // slider knob
    size_t si = 0;
    bool scriptedDown = false;
    float sx = 0, sy = 0;
    app.inputHook = [&](Input& in) {
        if (in.touching) realTouch = true;
        if (realTouch) return;
        while (si < script.size() && script[si].frame <= frame) {
            scriptedDown = script[si].down;
            sx = script[si].x;
            sy = script[si].y;
            si++;
        }
        in.set(in.held, scriptedDown, sx, sy, in.circlePad);
    };

    app.ticker.add([&](Ticker& tk) {
        frame++;
        Point ax = app.input.axis();
        walker->x = std::fmin(std::fmax(walker->x + ax.x * 2 * tk.deltaTime, 20.0f), 380.0f);
        if (ax.x != 0) {
            walker->scale.x = ax.x < 0 ? -2 : 2;
            if (!walker->playing()) walker->play();
        } else {
            walker->stop();
        }
        if (app.input.justPressed(Key::A) && walker->y >= 200) vy = -8;
        vy += 0.5f * tk.deltaTime;
        walker->y = std::fmin(walker->y + vy * tk.deltaTime, 200.0f);
        char b[256];
        snprintf(b, sizeof(b),
                 "D-pad / circle pad: move   A: jump\nheld 0x%08lx  pad %.2f,%.2f\ntouch %s %.0f,%.0f\n\nbutton1 taps %d downs %d\n"
                 "button2 taps %d upoutside %d\npanel pointerdowns %d\ncoin taps %d  slider %.2f\nbunny2 at %.0f,%.0f",
                 (unsigned long)app.input.held, app.input.circlePad.x, app.input.circlePad.y,
                 app.input.touching ? "down" : "up", app.input.touch.x, app.input.touch.y, buttons[0].taps, buttons[0].downs,
                 buttons[1].taps, buttons[1].outside, panelDowns, coinTaps, value, bunnies[1]->x, bunnies[1]->y);
        topInfo->setText(b);
        if (frame == 260)
            log("events: b1 taps %d downs %d, b2 taps %d upoutside %d, panel downs %d, coin taps %d, slider %.2f, bunny2 %.0f,%.0f\n",
                buttons[0].taps, buttons[0].downs, buttons[1].taps, buttons[1].outside, panelDowns, coinTaps, value,
                bunnies[1]->x, bunnies[1]->y);
    });
    app.run();
    return 0;
}

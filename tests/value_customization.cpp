#include "elements.hpp"
#include <cstdlib>

namespace {
using namespace lg;
using E = InputEvent;
void check(bool ok) { if (!ok) std::abort(); }

E mouse(E::Type type, float x) {
    E e = E::signal(type);
    e.x = x;
    e.y = 10;
    return e;
}
E key(uint32_t code) {
    E e = E::signal(E::KeyDown);
    e.keyCode = code;
    return e;
}

void sliderOptics() {
    ElementContext c;
    for (bool overlay : {false,true}) for (float value : {0.f,.5f,1.f}) {
        DrawList out;
        drawLensSlider(c,out,themeFor(c),{0,0,250,5},value,1,0,false,{},overlay);
        const auto& layer = overlay ? out.glassTopLens : out.glassOverlay;
        check(layer.size()==1 && out.glassTopLens.size()+out.glassOverlay.size()==1);
        const auto& lens=layer.front();
        const auto bubble = makeGlassCmd(c, {0,0,44,28}, 14, GlassVariant::LensKnob);
        check(lens.lensContentScale == bubble.lensContentScale && lens.lensAxisScale == bubble.lensAxisScale);
        check(lens.refractionAmount == bubble.refractionAmount && lens.refractionHeight == bubble.refractionHeight);
        check(std::abs(lens.shapes[0].cx-(14+222*value))<.001f);
    }
    AppCustomization custom;
    custom.globalGlass.lensContentScale=.82f;
    custom.globalGlass.refractionAmount=3;
    custom.globalGlass.refractionHeight=2;
    c.custom=&custom;
    DrawList out;
    drawLensSlider(c,out,themeFor(c),{0,0,250,5},.5f,1);
    const auto& lens=out.glassOverlay.at(0);
    check(lens.lensContentScale==.82f && lens.refractionAmount==3 && lens.refractionHeight==2);
}

void sliderTest() {
    Slider s;
    s.frame = {0, 0, 120, 30};
    s.config.thumbWidth = 20;
    s.config.trackHeight = 6;
    s.config.lensWidth = 52;
    s.config.lensGlass.blurMix = .25f;
    s.config.tickColor = Vec4::hex(0xff0000);
    s.config.spring.pressScale = 1;
    s.ticks = 3;
    s.setRange(-10, 10, 2);
    std::vector<float> changes;
    std::vector<bool> edits;
    s.onChange = [&](float v) { changes.push_back(v); };
    s.onEditingChanged = [&](bool b) { edits.push_back(b); };
    s.setValue(-3.5f);
    check(s.value() == -4 && changes.empty());
    check(s.input(mouse(E::MouseDown, 110)) && s.value() == 10);
    DrawList out;
    s.draw({}, out);
    check(out.uiMainRects.front().h == 6 && out.uiMainRects.at(4).fillColor.x == 1);
    check(out.glassOverlay.size() == 1 && out.glassOverlay.front().shapes[0].hx == 26);
    check(out.glassOverlay.front().blurMix == .25f);
    check(out.glassOverlay.front().lensContentScale == .89f);
    check(s.input(mouse(E::MouseMove, -10)) && s.value() == -10);
    check(s.input(key(KeyCode::Escape)) && s.value() == -4);
    check(changes == std::vector<float>{10, -10, -4} && edits == std::vector<bool>{true, false});
    check(s.input(key(KeyCode::RightArrow)) && s.value() == -2);
    check(s.input(mouse(E::MouseDown, 70)) && s.input(mouse(E::MouseUp, 100)));
    check(s.value() == 8 && !s.state().pressed);
    s.setEnabled(false);
    check(!s.input(mouse(E::MouseDown, 15)) && !s.state().focused);
}

void switchTest() {
    Switch s;
    s.config.trackWidth = 80;
    s.config.knobWidth = 28;
    int count = 0;
    s.drawLabel = s.drawThumb = s.drawTrack = [&](auto&, auto&, Rect, ControlState) { ++count; };
    check(s.bounds().w == 80 && s.input(mouse(E::MouseDown, 10)));
    check(s.input(mouse(E::MouseMove, 65)) && s.value());
    check(s.input(E::signal(E::FocusLost)) && !s.value());
    check(s.input(mouse(E::MouseDown, 12)) && s.input(mouse(E::MouseUp, 12)) && s.value());
    E space = key(0);
    space.ch = ' ';
    check(s.input(space) && !s.value());
    DrawList out;
    s.draw({}, out);
    check(count == 3);
}

void switchTrackingTest() {
    // The visible colour on white stays between the endpoints throughout
    // a drag, even when the two rail colours have very different alpha.
    Switch sw;
    sw.config.offTrackColor = Vec4::hex(0x000000,.1f);
    sw.config.onTrackColor = Vec4::hex(0x28cd41);
    check(sw.input(mouse(E::MouseDown,18)));
    float previous = .9f;
    for (int x=22; x<=36; ++x) {
        check(sw.input(mouse(E::MouseMove,x)));
        DrawList out;
        sw.draw({},out);
        const auto c = out.uiMainRects.front().fillColor;
        const float green = c.y*c.w + (1-c.w);
        check(green <= previous+.0001f && green >= 205.f/255-.0001f);
        previous = green;
    }
    check(std::abs(previous-205.f/255)<.0001f);
    for (bool animated : {false, true}) {
        Switch s;
        s.frame = {0, 0, 46, 22};
        s.config.knobWidth = 26;
        s.animated = animated;
        int changes = 0;
        s.onChange = [&](bool v) { check(v); ++changes; };
        float center = 0;
        s.drawThumb = [&](auto&, auto&, Rect r, ControlState) { center = r.center().x; };
        auto sample = [&](float x) {
            check(s.input(mouse(E::MouseMove, x)));
            s.tick(.016f, !animated);
            DrawList out;
            s.draw({}, out);
            check(std::abs(center - x) < .01f && changes == 0);
        };
        check(s.input(mouse(E::MouseDown, 15)));
        sample(20);
        sample(26);
        for (int i = 0; i < 360; ++i) s.tick(1.f / 120);
        check(!s.needsAnimation() && !changes);
        sample(21);
        check(s.input(mouse(E::MouseUp, 21)) && !s.value() && !changes);
        s.tick(1);
        check(s.input(mouse(E::MouseDown, 15)));
        sample(26);
        check(s.input(mouse(E::MouseUp, 26)) && s.value() && changes == 1);
        DrawList out;
        s.draw({}, out);
        check(std::abs(center - (animated ? 26 : 31)) < .01f);
        s.tick(1);
        s.draw({}, out);
        check(std::abs(center - 31) < .01f);
        check(s.input(mouse(E::MouseDown, 31)));
        check(s.input(mouse(E::MouseMove, 18)));
        check(s.input(E::signal(E::Cancel)) && s.value() && changes == 1);
    }
}

void outsideTrackingTest() {
    for (bool outside : {false, true}) {
        for (bool continuous : {false, true}) {
            Switch toggle;
            toggle.frame = {0, 0, 46, 22};
            toggle.tracksOutside = outside;
            toggle.continuous = continuous;
            std::vector<bool> changes, commits;
            toggle.onChange = [&](bool v) { changes.push_back(v); };
            toggle.onCommit = [&](bool v) { commits.push_back(v); };
            check(toggle.input(mouse(E::MouseDown, 12)));
            check(toggle.input(mouse(E::MouseMove, 36)) && toggle.value());
            check(toggle.input(E::signal(E::PointerLeave)) && toggle.value());
            check(toggle.input(mouse(E::MouseUp, 100)) && toggle.value() == outside);
            check(commits.size() == size_t(outside) && (!outside || commits.front()));
            if (outside) check(changes == std::vector<bool>{true});
            else if (continuous) check(changes == std::vector<bool>{true, false});
            else check(changes.empty());
        }
        Slider slider;
        slider.frame = {0, 0, 100, 24};
        slider.tracksOutside = outside;
        int commits = 0;
        slider.onCommit = [&](float) { ++commits; };
        check(slider.input(mouse(E::MouseDown, 10)));
        check(slider.input(mouse(E::MouseMove, 70)));
        check(slider.input(mouse(E::MouseUp, 110)));
        check(slider.value() == float(outside) && commits == int(outside));
    }
}

void tabTrackingTest() {
    SegmentedControl s;
    s.frame = {0, 0, 300, 30};
    s.labels = {"One", "Two", "Three"};
    s.continuous = false;
    int commits = 0;
    s.onCommit = [&](int) { ++commits; };
    auto outside = [](E::Type type, float x) {
        auto e = mouse(type, x);
        e.y = -20;
        return e;
    };
    auto drag = [&] {
        check(s.input(mouse(E::MouseDown, 50)));
        check(s.input(outside(E::MouseMove, 250)) && !commits);
    };
    drag();
    check(s.value() == 2);
    check(s.input(E::signal(E::FocusLost)) && !commits && s.value() == 0);
    s.tracksOutside = false;
    drag();
    check(s.input(outside(E::MouseUp, 250)) && !commits && s.value() == 0);
    s.tracksOutside = true;
    s.setSegmentEnabled(1, false);
    drag();
    check(s.input(outside(E::MouseUp, 150)) && !commits && s.value() == 0);
    drag();
    check(s.input(outside(E::MouseUp, 350)) && commits == 1 && s.value() == 2);
    check(s.input(mouse(E::MouseDown, 250)));
    check(s.input(outside(E::MouseUp, 250)) && commits == 1);
    check(s.input(mouse(E::MouseDown, 250)));
    check(s.input(outside(E::MouseMove, -50)) && s.value() == 0);
    check(s.input(mouse(E::MouseUp, 50)) && commits == 2 && s.value() == 0);
    s.setSegmentEnabled(1, true);
    s.setSegmentWidth(0, 150);
    s.setSegmentWidth(1, 150);
    check(s.input(mouse(E::MouseDown, 50)) && s.input(outside(E::MouseMove, 350)));
    check(s.input(outside(E::MouseUp, 350)) && commits == 3 && s.value() == 1);
    for (auto mode : {SegmentedControl::TrackingMode::SelectAny, SegmentedControl::TrackingMode::Momentary}) {
        s.trackingMode = mode;
        check(s.input(mouse(E::MouseDown, 50)) && s.input(outside(E::MouseMove, 250)));
        check(s.input(outside(E::MouseUp, 250)) && commits == 3 && !s.isSegmentSelected(1));
    }
}

void segmentedTest() {
    SegmentedControl s;
    s.frame = {0, 0, 300, 0};
    s.labels = {"One", "Two", "Three"};
    s.config.useGlassThumb = true;
    s.config.trackGlass.blurMix = .1f;
    s.config.thumbGlass.blurMix = .3f;
    s.setSegmentEnabled(1, false);
    check(!s.input(mouse(E::MouseDown, 150)));
    s.focus();
    s.animated = true;
    check(s.input(key(KeyCode::RightArrow)) && s.value() == 2);
    s.tick(.5f);
    DrawList out;
    s.draw({}, out);
    check(out.glassMain.size() == 2 && out.texts.size() == 3);
    check(out.glassMain[0].blurMix == .1f && out.glassMain[1].blurMix == .3f);
    check(out.glassMain[1].shapes[0].cx == 250);
    check(s.input(mouse(E::MouseDown, 10)) && s.value() == 0);
    check(s.input(E::signal(E::Cancel)) && s.value() == 2);
    int painted = 0;
    s.drawSegment = [&](auto&, auto&, Rect, ControlState state, int i) {
        check(state.enabled == (i != 1) && state.selected == (i == 2));
        ++painted;
    };
    s.draw({}, out);
    check(painted == 3);
}

void verticalSliderTest() {
    Slider s;
    s.vertical = s.snapToTicks = true;
    s.config.spring.hoverScale = 1;
    s.continuous = false;
    s.frame = {20, 30, 30, 120};
    s.config.thumbWidth = 20;
    s.config.trackHeight = 6;
    s.ticks = 5;
    s.tickPosition = Slider::TickPosition::Before;
    s.setRange(0, 100, 2);
    check(s.tickRect(0).center().y == 140 && s.tickRect(4).center().y == 40);
    check(s.tickRect(0).right() < 32 && s.tickAt(s.tickRect(3).center()) == 3);
    check(s.tickValue(3) == 75 && s.closestTickValue(68) == 75);
    auto move = [&](E::Type type, float y) {
        auto e = mouse(type, 35);
        e.y = y;
        check(s.input(e));
    };
    std::vector<float> changes, commits;
    s.onChange = [&](float v) { changes.push_back(v); };
    s.onCommit = [&](float v) { commits.push_back(v); };
    move(E::MouseDown, 90);
    move(E::MouseMove, 62);
    check(s.value() == 75 && changes.empty());
    check(s.input(E::signal(E::Cancel)) && s.value() == 0 && changes.empty() && commits.empty());
    move(E::MouseDown, 90);
    move(E::MouseUp, 65);
    check(changes == std::vector<float>{75} && commits == changes);
    DrawList list;
    s.draw({}, list);
    check(list.uiMainRects.at(0).w == 6 && list.uiMainRects.at(1).y == 65 && list.uiMainRects.at(1).h == 85);
    check(list.uiMainRects.at(7).h == 20);
    s.altIncrement = 50;
    E alt = key(KeyCode::DownArrow);
    alt.alt = true;
    check(s.input(alt) && s.value() == 25 && commits.back() == 25);
    check(s.input(key(KeyCode::UpArrow)) && s.value() == 50);
}

void segmentModesTest() {
    using S = SegmentedControl;
    S s;
    s.labels = {"A", "B", "C"};
    s.frame = {10, 0, 340, 30};
    s.setSegmentWidth(0, 40);
    s.measureSegment = [](size_t i) { return i == 1 ? 40.f : 80.f; };
    check(s.segmentRect(0).w == 40 && s.segmentRect(1).w == 150);
    s.distribution = S::Distribution::Fit;
    check(s.segmentRect(2).right() == 170 && !s.input(mouse(E::MouseDown, 200)));
    s.distribution = S::Distribution::Fill;
    check(s.segmentRect(1).w == 130 && s.segmentRect(2).w == 170);
    s.distribution = S::Distribution::FillProportionally;
    check(s.segmentRect(1).w == 100 && s.segmentRect(2).w == 200);
    s.setSegmentTag(1, 12);
    s.setSegmentAlignment(0, S::Alignment::Trailing);
    s.trackingMode = S::TrackingMode::SelectAny;
    check(s.selectSegmentWithTag(12) && s.isSegmentSelected(1));
    std::vector<int> activations;
    s.onCommit = [&](int i) { activations.push_back(i); };
    check(s.input(mouse(E::MouseDown, 20)) && s.isSegmentSelected(0));
    check(s.input(E::signal(E::Cancel)) && !s.isSegmentSelected(0) && activations.empty());
    check(s.input(mouse(E::MouseDown, 20)) && s.input(mouse(E::MouseUp, 20)));
    check(s.isSegmentSelected(0) && s.isSegmentSelected(1));
    DrawList list;
    s.draw({}, list);
    check(list.texts.at(0).align == 2 && list.texts.at(2).x == 250);
    s.setSegmentEnabled(1, false);
    check(!s.input(mouse(E::MouseDown, 90)) && !s.selectSegmentWithTag(12));
    s.focus();
    check(s.input(key(KeyCode::RightArrow)) && s.value() == 2 && activations.size() == 1);
    check(s.input(key(KeyCode::Return)) && s.isSegmentSelected(2));
    check(s.input(key(KeyCode::Return)) && !s.isSegmentSelected(2));
    s.trackingMode = S::TrackingMode::Momentary;
    check(s.input(mouse(E::MouseDown, 180)) && s.isSegmentSelected(2));
    check(s.input(mouse(E::MouseUp, 180)) && !s.isSegmentSelected(2));
    check(s.input(mouse(E::MouseDown, 20)) && s.input(mouse(E::MouseUp, 90)));
    check(activations == std::vector<int>{0, 2, 2, 2});
}
} // namespace

int main() {
    sliderOptics();
    sliderTest();
    switchTest();
    switchTrackingTest();
    outsideTrackingTest();
    tabTrackingTest();
    segmentedTest();
    verticalSliderTest();
    segmentModesTest();
}

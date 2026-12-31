// Each pull changes direction, crosses the original hit rectangle and
// then either cancels or releases outside it. Inspect the actual commands
// sent to the Metal renderer while captured and during the return spring.
if (record == 5) {
    frames(9);
    auto pull = [&](Vec2 origin, bool cancel, const std::string &label) {
        const bool mini = label == song().title;
        const bool rail = label == "Radio";
        const bool detached = label == "sf:magnifyingglass";
        const bool field = label == "jazz";
        const bool button = label == "All Genres";
        auto frameOf = [&]() -> Rect {
            auto layout = tabs.layout();
            if (mini)
                return layout.accessory;
            if (rail)
                return layout.track;
            if (detached)
                return layout.find("search")->frame;
            if (field)
                return search.layout().field;
            if (button)
                return more.frame;
            return menuFrame;
        };
        const Rect rest = frameOf();
        const DrawList before = out;
        auto textAt = [&](const DrawList &in, const std::string &value) -> DrawList::TextCall {
            // Metadata can be repeated on the player underneath an open menu.
            for (auto t = in.texts.rbegin(); t != in.texts.rend(); ++t)
                if (t->text == value && rest.inset(-30).contains({t->x, t->y}))
                    return *t;
            throw std::runtime_error("Missing " + value + " at frame " + std::to_string(frame));
        };
        auto shapeAt = [&] {
            auto best = GlassShapeGPU{};
            float distance = 100, dispersion = 0;
            for (auto *layer : {&out.glassMain, &out.glassOverlay})
                for (auto &g : *layer)
                    for (unsigned i = 0; i < g.shapeCount; ++i) {
                        auto s = g.shapes[i];
                        float d = std::hypot(s.cx - rest.center().x, s.cy - rest.center().y);
                        if (d < distance) {
                            best = s;
                            distance = d;
                            dispersion = g.dispersion;
                        }
                    }
            check(distance < 35, "Missing moving glass");
            if (mini || rail || detached)
                check(std::abs(dispersion - makeGlassParams(GlassVariant::Regular, false).dispersion) < .001f,
                      "Unexpected rail dispersion");
            return best;
        };
        auto near = [](float a, float b) { return std::abs(a - b) < .06f; };
        float travel = 0, maxLensDispersion = 0, maxGrowth = 0;
        auto verify = [&] {
            auto g = shapeAt();
            Rect hit = frameOf();
            check(near(hit.x, rest.x) && near(hit.y, rest.y) && near(hit.w, rest.w) && near(hit.h, rest.h),
                  "Drag must not change hit target");
            float sx = g.scale * g.stretchX, sy = g.scale * g.stretchY;
            float dx = g.cx - rest.center().x, dy = g.cy - rest.center().y;
            if (!rail)
                travel = std::max(travel, std::hypot(dx, dy));
            auto x = [&](float u) { return g.cx + (u - rest.center().x) * sx; };
            auto y = [&](float v) { return g.cy + (v - rest.center().y) * sy; };
            auto validateLabel = [&](const std::string &value) {
                auto a = textAt(before, value), b = textAt(out, value);
                check(near(x(a.x), b.x) && near(y(a.y), b.y), "Detached label position");
                check(near(sx, b.drawScale) && near(sy, b.drawScaleY > 0 ? b.drawScaleY : b.drawScale),
                      "Label stretch");
                if (a.clipRect.z > 0) {
                    check(near(x(a.clipRect.x), b.clipRect.x) && near(y(a.clipRect.y), b.clipRect.y) &&
                              near(sx * a.clipRect.z, b.clipRect.z) && near(sy * a.clipRect.w, b.clipRect.w),
                          "Label clip");
                }
            };
            if (rail) {
                // The bar grows around its center. Only the selection tracks the drag.
                float growth = g.hx - rest.w * .5f;
                maxGrowth = std::max(maxGrowth, growth);
                check(near(dx, 0) && near(dy, 0) && near(sx, 1) && near(sy, 1) &&
                          near(growth, (g.hy - rest.h * .5f) * 6.8f),
                      "Tab bar stretch changed");
                auto title = textAt(out, label), icon = textAt(out, "sf:dot.radiowaves.left.and.right");
                check(near(title.x, icon.x) && near(title.clipRect.y + title.clipRect.w / 2, g.cy),
                      "Tab content");
                if (!out.glassTopLens.empty()) {
                    check(title.tint && title.tint <= out.textTints.size(), "Tint mask");
                    auto mask = out.textTints[title.tint - 1].frame;
                    auto lens = out.glassTopLens.back().shapes[0];
                    travel = std::max(travel, std::abs(lens.cx - origin.x));
                    maxLensDispersion = std::max(maxLensDispersion, out.glassTopLens.back().dispersion);
                    check(near(mask.center().x, lens.cx) && near(mask.center().y, lens.cy) &&
                              near(mask.w, lens.hx * 2 * lens.stretchX) &&
                              near(mask.h, lens.hy * 2 * lens.stretchY),
                          "Lens mask detached from selection");
                }
            } else
                validateLabel(label);
            if (button)
                validateLabel("sf:chevron.down");
            if (label == "Go to Artist")
                validateLabel(catalog[targetId].title);
            if (label == "Go to Album") {
                validateLabel(album().title);
                validateLabel(album().artist);
            }
            if (mini) {
                validateLabel(outputName);
                validateLabel("sf:play.fill");
                if (controlsWidth(rest) > 50)
                    validateLabel("sf:forward.fill");
                auto findCover = [&](const DrawList &commands) -> Rect {
                    for (auto &im : commands.images)
                        if (im.style.layer == ImageLayer::Overlay && im.frame.w < 42 &&
                            rest.inset(-16).contains(im.frame.center()))
                            return im.frame;
                    throw std::runtime_error("Missing thumbnail");
                };
                auto a = findCover(before), b = findCover(out);
                check(near(x(a.x), b.x) && near(y(a.y), b.y) && near(sx * a.w, b.w) && near(sy * a.h, b.h),
                      "Detached cover");
            }
        };
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                frames(1);
                verify();
            }
        };
        down(origin);
        step(5);
        auto from = origin;
        for (Vec2 by : {Vec2{92, 0}, Vec2{-78, 39}, Vec2{46, -42}, Vec2{-112, -31}}) {
            auto dest = origin + by;
            for (int i = 1; i <= 8; ++i) {
                point(InputEvent::MouseMove, from + (dest - from) * (i / 8.f));
                step(1);
            }
            from = dest;
        }
        check(travel > 4, "No elastic movement");
        if (rail)
            check(near(maxGrowth, 6.8f), "Tab bar did not reach full expansion");
        if (rail)
            check(maxLensDispersion > .95f * makeGlassParams(GlassVariant::LensKnob, false).dispersion,
                  "Lens dispersion did not reach full lift");
        end(from, cancel);
        step(1);
        auto rebound = shapeAt();
        check(rail ? rebound.hx > rest.w * .5f + .1f
                   : std::hypot(rebound.cx - rest.center().x, rebound.cy - rest.center().y) > .1f,
              "Spring return skipped");
        step(14);
        auto endPose = shapeAt();
        if (rail)
            check(near(endPose.hx, rest.w * .5f), "Tab bar stayed expanded");
        check(near(endPose.cx, rest.center().x) && near(endPose.cy, rest.center().y),
              "Spring failed to settle");
        std::printf("%s checked through frame %d, %.2f pt travel\n", label.c_str(), frame, travel);
    };
    pull(tabs.layout().accessory.center(), true, song().title);
    check(!expanded && progress == 0, "Expanded player retained");
    pull(tabs.layout().find("radio")->frame.center(), true, "Radio");
    check(tabs.value() == "home", "Cancelled tab change");
    for (int i = 0; i < 14; i++) {
        scrollBy(12);
        frames(1);
    }
    frames(10);
    pull(tabs.layout().accessory.center(), false, song().title);
    check(!expanded && progress == 0, "Inline player retained");
    pull(tabs.layout().find("search")->frame.center(), true, "sf:magnifyingglass");
    for (int i = 0; i < 14; i++) {
        scrollBy(-12);
        frames(1);
    }
    frames(10);
    select("search");
    press(search.frame.center());
    search.setValue("jazz");
    invalidate(search);
    invalidate(feed);
    frames(8);
    pull(search.layout().field.center(), true, "jazz");
    press(search.layout().cancel.center());
    press({102, 705});
    pull(more.frame.center(), true, "All Genres");
    press({300, 234});
    pull({185, 335}, true, "Go to Artist");
    press({55, 585});
    press(tabs.layout().accessory.center(), 17);
    press({353, 500});
    pull({220, 410}, true, "Go to Album");
    return 0;
}

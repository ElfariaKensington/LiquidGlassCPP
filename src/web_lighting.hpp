#pragma once
#include "elements.hpp"

namespace lg::web {
// Pointer lighting is independent of hit testing. Resolve it on the assembled
// list so even cached controls and the moving upper lens see the current point.
struct PointerLight {
    Vec2 position{};
    bool visible = false, down = false;
    float remaining = 0;
    float pressure = 0;
    bool affectsAny = false;
    std::vector<Rect> litBounds;

    bool nearLitGlass(Vec2 p) const {
        for (const auto& r : litBounds) {
            if (p.x >= r.x && p.x <= r.x + r.w && p.y >= r.y && p.y <= r.y + r.h)
                return true;
        }
        return false;
    }

    void leave() {
        if (visible) remaining = 1;
        visible = down = false;
    }

    bool advance(float dt, bool reduced) {
        remaining = (visible || reduced) ? 0.f : std::max(0.f, remaining - dt / .16f);
        const float target = down ? 1.f : 0.f;
        if (reduced) pressure = target;
        else pressure = clampf(pressure + (down ? dt/.08f : -dt/.12f),0,1);
        return remaining > 0.f || pressure != target;
    }

    void input(const InputEvent& e) {
        if (e.type == InputEvent::MouseDown || e.type == InputEvent::MouseMove || e.type == InputEvent::MouseUp) {
            position = {e.x, e.y};
            visible = true;
            if (e.type != InputEvent::MouseMove) down = e.type == InputEvent::MouseDown;
        } else if (e.type == InputEvent::FocusLost || e.type == InputEvent::Cancel ||
                   e.type == InputEvent::PointerLeave) {
            leave();
        }
    }

    void apply(DrawList& list) {
        litBounds.clear();
        affectsAny = false;
        const bool active = visible || remaining > 0;
        const float strength = visible ? 1.f : remaining*remaining*(3-2*remaining);
        auto light = [&](auto& layer) {
            for (auto& glass : layer) {
                if (!glass.shapeCount || glass.refractionHeight <= 0 ||
                    (glass.hdrHoverShine <= 0 && glass.hdrPressShine <= 0)) continue;
                // Record padded bounds even when idle so approaching pointers know
                // when they enter the 86pt specular halo without waking every frame.
                const uint32_t count = std::min<uint32_t>(glass.shapeCount, kMaxShapesPerGroup);
                for (uint32_t i = 0; i < count; ++i) {
                    const auto& s = glass.shapes[i];
                    const float hx = s.hx * std::max(.5f, s.scale * s.stretchX) + 86.f;
                    const float hy = s.hy * std::max(.5f, s.scale * s.stretchY) + 86.f;
                    litBounds.push_back({s.cx - hx, s.cy - hy, hx * 2.f, hy * 2.f});
                }
                if (!active) continue;
                // Project onto the actual stretched contour, not its layout box.
                detail::placeGlassShine(glass, position);
                float d = std::hypot(position.x-glass.pointerX, position.y-glass.pointerY);
                // A morphing menu can span both its panel and its trigger.
                // Find the nearest contour without changing the actual group.
                if (glass.shapeCount > 1 && d > 0) {
                    auto probe = glass;
                    for (uint32_t i=1; i<count; ++i) {
                        probe.shapes[0] = glass.shapes[i];
                        detail::placeGlassShine(probe,position);
                        const float dist = std::hypot(position.x-probe.pointerX,position.y-probe.pointerY);
                        if (dist < d) {
                            d = dist;
                            glass.pointerX = probe.pointerX;
                            glass.pointerY = probe.pointerY;
                        }
                    }
                }
                float t = clampf(1-d/86.f,0,1);
                // The cursor may cross a moving contour repeatedly during one
                // drag. Fade contact over the bevel instead of flipping at 1 pt.
                const float contact = clampf(1-d/6.f,0,1);
                glass.lightHover = t*t*(3-2*t)*strength;
                glass.lightPress = glass.lightHover * contact*contact*(3-2*contact)
                                   * pressure*pressure*(3-2*pressure);
                if (glass.lightHover > 0.f || glass.lightPress > 0.f) affectsAny = true;
            }
        };
        light(list.glassMain);
        light(list.glassChrome);
        light(list.glassOverlay);
        light(list.glassTopLens);
    }
};
} // namespace lg::web

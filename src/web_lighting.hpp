#pragma once
#include "elements.hpp"

namespace lg::web {
// Pointer lighting is independent of hit testing. Resolve it on the assembled
// list so even cached controls and the moving upper lens see the current point.
struct PointerLight {
    Vec2 position{};
    bool visible = false, down = false;
    float remaining = 0;
    bool releasingPress = false;

    void leave() {
        if (visible) {
            remaining = 1;
            releasingPress = down;
        }
        visible = down = false;
    }

    bool advance(float dt, bool reduced) {
        remaining = (visible || reduced) ? 0.f : std::max(0.f, remaining - dt / .16f);
        return remaining > 0.f;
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

    void apply(DrawList& list) const {
        if (!visible && remaining <= 0) return;
        const float strength = visible ? 1.f : remaining*remaining*(3-2*remaining);
        auto light = [&](auto& layer) {
            for (auto& glass : layer) {
                if (!glass.shapeCount || glass.refractionHeight <= 0 ||
                    (glass.hdrHoverShine <= 0 && glass.hdrPressShine <= 0)) continue;
                // Project onto the actual stretched contour, not its layout box.
                detail::placeGlassShine(glass, position);
                float d = std::hypot(position.x-glass.pointerX, position.y-glass.pointerY);
                // A morphing menu can span both its panel and its trigger.
                // Find the nearest contour without changing the actual group.
                if (glass.shapeCount > 1 && d > 0) {
                    auto probe = glass;
                    for (uint32_t i=1; i<std::min<uint32_t>(glass.shapeCount,kMaxShapesPerGroup); ++i) {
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
                float amount = t*t*(3-2*t)*strength;
                glass.hoverAmount = std::max(glass.hoverAmount,amount);
                if ((visible ? down : releasingPress) && d < 1)
                    glass.pressAmount = std::max(glass.pressAmount,amount);
            }
        };
        light(list.glassMain);
        light(list.glassChrome);
        light(list.glassOverlay);
        light(list.glassTopLens);
    }
};
} // namespace lg::web

// Included by elements.hpp
#pragma once
namespace lg {

inline PopoverTransform drawFloatingPopover(const ElementContext &ctx, DrawList &local, Rect box, Vec2 beak,
                                            float progress = 1, const GlassStyleOverride &glassStyle = {}) {
    if (progress <= .02f || box.w <= 0 || box.h <= 0) return {beak, 0, 0};
    auto xf = drawGlassPopoverFrame(ctx, local, box, beak, progress, 0.f,
                                    glassStyle.variant.value_or(GlassVariant::Menu));
    if (!local.glassOverlay.empty()) {
        auto &panel = local.glassOverlay.back();
        panel.refractionAmount *= xf.scale;
        if (!ctx.darkMode) panel.fillColor = Vec4::hex(0xfefefe, .80f * xf.opacity);
        applyGlassOverride(panel, glassStyle);
    }

    return xf;
}
inline void drawPopoverText(const ElementContext &ctx, DrawList &local, const PopoverTransform &xf,
                            const std::string &label, float x, float y, float size, FontWeight weight, Vec4 c,
                            int align = 0, Vec4 clip = {}) {
    Vec2 p = xf.pt(x, y);
    putTextCmd(ctx, local, label, p.x, p.y, size, weight, xf.fade(c), align, 2, clip, xf.scale);
}
inline void drawPopoverRect(const ElementContext &ctx, DrawList &local, const PopoverTransform &xf, Rect r,
                            float radius, Vec4 c, Vec4 clip = {}) {
    local.uiOverlayRects.push_back(
        makeRectCmd(ctx, xf.rect(r), radius * xf.scale, xf.fade(c), {}, 0, {}, 0, 0, clip));
}
inline void drawGlassCloseButton(const ElementContext &ctx, DrawList &local, Rect clear, bool enabled = true,
                                 bool hovered = false, float pressed = 0, const PopoverTransform &xf = {}) {
    if (clear.w <= 0 || clear.h <= 0) return;
    float press = enabled ? clampf(pressed, 0, 1) : 0;
    float hover = enabled && hovered ? 1.f : 0.f;
    ThemeColors theme = themeFor(ctx);
    theme.textPrimary.w = .72f;
    Rect disk = xf.rect(clear.inset(-press));
    auto button =
        makeGlassCmd(toolbarGlassContext(ctx), disk, disk.w * .5f, GlassVariant::ControlPill, {}, {}, hover, press);
    button.shadowAlpha *= .26f * xf.opacity;
    button.shadowBlur = 5.f * xf.scale;
    button.shadowOffsetY = 2.f * xf.scale;
    button.hoverRimBias = .97f;
    local.glassOverlay.push_back(button);
    if (press > 0)
        drawPopoverRect(ctx, local, xf, clear.inset(-press), clear.w * .5f + press,
                        Vec4::hex(ctx.darkMode ? 0xffffff : 0, .09f * press));
    drawPopoverText(ctx, local, xf, "sf:xmark", clear.center().x, clear.center().y, 11, FontWeight::Medium,
                    enabled ? theme.textPrimary : theme.textDisabled, 1);
}
inline void drawFileIcon(const ElementContext &ctx, DrawList &out, Vec2 center, const PopoverTransform &xf = {},
                         Vec4 clip = {}) {
    auto layer = [&](const char *name, Vec4 tint, float dy = 0) {
        drawPopoverText(ctx, out, xf, name, center.x, center.y + dy, 28, FontWeight::Regular, tint, 1, clip);
    };
    layer("lg:file.sheet", Vec4::hex(0x072867, .3f), .6f);
    layer("lg:file.sheet", Vec4::hex(0x0c55d4));
    layer("lg:file.fold", Vec4::hex(0x063ca4));
    layer("lg:file.edit", Vec4::hex(0xffffff, .96f));
}
inline void drawProgressTrack(const ElementContext &ctx, DrawList &out, Rect frame, float fraction,
                              bool selected = false, const PopoverTransform &xf = {}, Vec4 clip = {}) {
    auto theme = themeFor(ctx);
    drawPopoverRect(ctx, out, xf, frame, frame.h * .5f, theme.borderedIdle, clip);
    frame.w *= clampf(fraction, 0, 1);
    if (frame.w > 0)
        drawPopoverRect(ctx, out, xf, frame, frame.h * .5f, selected ? Vec4::hex(0xffffff) : theme.accentBlue,
                        clip);
}
inline void drawRoundAction(const ElementContext &ctx, DrawList &out, Vec2 center, const std::string &symbol,
                            bool selected = false, bool pressed = false, const PopoverTransform &xf = {},
                            Vec4 clip = {}) {
    auto theme = themeFor(ctx);
    Vec4 buttonColor = selected ? Vec4::hex(0xffffff, .27f) : theme.textDisabled;
    if (pressed) buttonColor.w = .65f;
    drawPopoverRect(ctx, out, xf, {center.x - 7.25f, center.y - 7.25f, 14.5f, 14.5f}, 7.25f, buttonColor, clip);
    drawPopoverText(ctx, out, xf, symbol, center.x, center.y, 8.0f, FontWeight::Semibold, Vec4::rgba(1, 1, 1, 1), 1,
                    clip);
}

} // namespace lg

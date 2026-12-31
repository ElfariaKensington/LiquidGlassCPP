// Keep page content and navigation controls in the same coordinate space.
// These are retained vector commands, including the actual glass surfaces.
// The mini player and the tab bar stay fixed above both pages.
DrawList body, shown, outgoing;
std::vector<DrawList> ancestors;
enum class Passage { Push, Pop, Switch };
Passage passage = Passage::Switch;
float edgeProgress = 0;
bool returningEdge = false;
float pageWidth = 0, pageHeight = 0;
static void translatePage(DrawList &out, const DrawList &src, float dx, Rect region, float opacity = 1) {
    if (region.w <= 0 || opacity <= 0)
        return;
    lg::detail::PaintRange start(out);
    lg::detail::appendCommands(out, src);
    auto shift = [&](Vec4 &clip) {
        if (clip.z > 0)
            clip.x += dx;
    };
    auto rects = [&](auto &commands, size_t first) {
        for (size_t i = first; i < commands.size(); i++) {
            commands[i].x += dx;
            shift(commands[i].clipRect);
        }
    };
    auto glass = [&](auto &commands, size_t first) {
        for (size_t i = first; i < commands.size(); i++) {
            auto &cmd = commands[i];
            for (unsigned j = 0; j < cmd.shapeCount; ++j)
                cmd.shapes[j].cx += dx;
            shift(cmd.clipRect);
        }
    };
    rects(out.backdropRects, start.back);
    rects(out.uiMainRects, start.ui);
    rects(out.uiOverlayRects, start.top);
    glass(out.glassMain, start.main);
    glass(out.glassChrome, start.chrome);
    glass(out.glassOverlay, start.overlay);
    glass(out.glassTopLens, start.lens);
    for (size_t i = start.text; i < out.texts.size(); ++i) {
        auto &cmd = out.texts[i];
        cmd.x += dx;
        cmd.snapToPixels = false;
        shift(cmd.clipRect);
    }
    for (size_t i = start.textTint; i < out.textTints.size(); ++i)
        out.textTints[i].frame.x += dx;
    for (size_t i = start.image; i < out.images.size(); ++i) {
        auto &im = out.images[i];
        im.frame.x += dx;
        shift(im.style.clipRect);
    }
    start.apply(out, opacity, region);
}
void splitPages(DrawList &out, const DrawList &under, const DrawList &front, float progress) const {
    float width = context().vpW, height = context().vpH;
    float split = std::round(width * progress * 2) / 2;
    Rect left{0, 0, split, height}, right{split, 0, width - split, height};
    float dir = rightToLeft ? -1 : 1;
    if (rightToLeft) {
        left.x = width - split;
        right.x = 0;
    }
    translatePage(out, under, -dir * (width - split) * .26f, left);
    translatePage(out, front, dir * split, right);
}
void composePage(DrawList &out, const DrawList &floating) {
    DrawList current = body;
    if (isVisible(back))
        lg::detail::appendCommands(current, back.commands);
    if (isVisible(alternate))
        lg::detail::appendCommands(current, alternate.commands);
    if (isVisible(more))
        lg::detail::appendCommands(current, more.commands);
    if (isVisible(search))
        lg::detail::appendCommands(current, search.commands);
    shown.clear();
    if (edgeProgress > 0 && !ancestors.empty() && !ancestors.back().backdropRects.empty())
        splitPages(shown, ancestors.back(), current, edgeProgress);
    else if (pageReveal >= 1 || outgoing.backdropRects.empty())
        shown = std::move(current);
    else if (passage == Passage::Pop)
        splitPages(shown, current, outgoing, pageReveal);
    else if (passage == Passage::Push)
        splitPages(shown, outgoing, current, 1 - pageReveal);
    else {
        // Root tabs replace each other immediately. Animate only the
        // arriving surface so rapid selection cannot stack translucent text.
        lg::detail::PaintRange arriving(shown);
        lg::detail::appendCommands(shown, current);
        arriving.apply(shown, .74f + .26f * pageReveal, {});
    }
    out.clear();
    out.backdrop = floating.backdrop;
    lg::detail::appendCommands(out, shown);
    lg::detail::appendCommands(out, floating);
}
void startPassage(Passage kind, float from = 0) {
    passage = kind;
    if (closingMenu && playerMenu && !expanded)
        from = 1;
    ++pageCycle;
    edgeProgress = 0;
    returningEdge = false;
    pageReveal = context().reducedMotion || outgoing.backdropRects.empty() ? 1.f : from;
    if (pageReveal >= 1) {
        outgoing.clear();
        return;
    }
    float duration = kind == Passage::Switch ? .165f : .35f * (1 - from * .55f);
    motion([this, from, duration, cycle = pageCycle, t = 0.f](float dt) mutable {
        if (cycle != pageCycle)
            return false;
        t = context().reducedMotion ? 1.f : std::min(1.f, t + dt / duration);
        float u = 1 - t;
        pageReveal = lerpf(from, 1.f, 1 - u * u * u * (1 + 1.7f * t));
        invalidate(feed);
        invalidate(more);
        if (t >= 1)
            outgoing.clear();
        return t < 1;
    });
}
void releaseEdge(bool cancelled) {
    if (!cancelled && edgeProgress >= .36f) {
        pop(edgeProgress);
        return;
    }
    returningEdge = true;
    motion([this, cycle = pageCycle, start = edgeProgress, t = 0.f](float dt) mutable {
        if (cycle != pageCycle || !returningEdge)
            return false;
        t = context().reducedMotion ? 1.f : std::min(1.f, t + dt / .24f);
        edgeProgress = start * (1 - t) * (1 - t) * (1 - t);
        invalidate(feed);
        if (t >= 1)
            returningEdge = false;
        return t < 1;
    });
}

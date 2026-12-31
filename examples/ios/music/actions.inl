// Transient menus use the library's glass pass. Buttons that would share,
// purchase or modify a library only close the menu in this offline demo.
bool closingMenu = false;
GlassInteractionState menuPull;
Rect menuFrame{};
unsigned menuPress = 0;
void grabMenu(Vec2 point) {
    menuPull.onPointerDown(point);
    motion([this, cycle = ++menuPress](float dt) {
        if (cycle != menuPress)
            return false;
        menuPull.stepControl(dt, true, context().reducedMotion, DragStretchStyle::Liquid, false);
        invalidate(popup);
        invalidate(player);
        return menuPull.captured || menuPull.moving();
    });
}
void moveMenuContent(Ink &p, const lg::detail::ControlContent &content, Rect target, Rect face) {
    menuFrame = target;
    auto pose = menuPull.buttonPose(target, p.c.windowActive && !p.c.reducedMotion, DragStretchStyle::Liquid);
    auto &glass = p.out.glassOverlay.back();
    glass.shapes[0].cx += pose.offset.x;
    glass.shapes[0].cy += pose.offset.y;
    menuPull.applyPose(glass, pose, true);
    auto scale = pose.contentScale();
    scale.x *= face.w / target.w;
    scale.y *= face.h / target.h;
    content.transform(p.out, target.center(), scale, {}, &glass,
                      face.center() - target.center() + pose.offset);
}
void closePopup() {
    if (closingMenu || (!playerMenu && sheet == Sheet::None))
        return;
    closingMenu = true;
    previewHeld = false;
    motion([this, start = menuProgress, cycle = ++menuCycle, t = 0.f](float dt) mutable {
        if (cycle != menuCycle)
            return false;
        t = context().reducedMotion ? 1.f : std::min(1.f, t + dt / .16f);
        menuProgress = start * (1 - t * t * (3 - 2 * t));
        if (t >= 1) {
            sheet = Sheet::None;
            playerMenu = false;
            closingMenu = false;
            menuHits.clear();
        }
        invalidate(popup);
        invalidate(player);
        return t < 1;
    });
}
void animatePopup() {
    closingMenu = false;
    ++menuPress;
    menuPull = {};
    menuFrame = {};
    menuProgress = 0;
    motion([this, cycle = ++menuCycle, t = 0.f](float dt) mutable {
        if (cycle != menuCycle)
            return false;
        t = context().reducedMotion ? 1.f : std::min(1.f, t + dt / .36f);
        float v = t - 1;
        menuProgress = 1 + 2.04f * v * v * v + 1.04f * v * v;
        invalidate(popup);
        invalidate(player);
        return t < 1;
    });
}
void showPopup(Sheet kind, Vec2 point, int item = 0) {
    anchor = point;
    sheet = kind;
    targetId = item;
    animatePopup();
}
void menuGlass(Ink &p, Rect r, bool dark) {
    auto c = p.c;
    c.darkMode = dark;
    auto cmd = makeGlassCmd(c, r, std::min(32.f, r.h / 2), GlassVariant::Menu);
    cmd.blurMix = .865f;
    cmd.saturation = 1.12f;
    cmd.rimHighlightAmount = .26f;
    cmd.refractionHeight = 10;
    cmd.refractionAmount = 14.5f;
    cmd.faceBlack = dark ? .06f : .24f;
    cmd.faceWhite = dark ? .62f : 1.f;
    cmd.fillColor = dark ? Vec4::hex(0x303033, .31f) : alpha(white, .47f);
    cmd.shadowAlpha = .1f;
    cmd.shadowBlur = 18;
    cmd.shadowOffsetY = 8;
    cmd.transparency = 1 - clampf(menuProgress * 1.7f, 0, 1);
    p.out.glassOverlay.push_back(cmd);
}
void drawPopup(Ink &p) {
    const bool preview = sheet == Sheet::Preview, chart = sheet == Sheet::Chart;
    bool dark = p.c.darkMode && !preview;
    auto ink = dark ? white : black;
    auto sub = alpha(ink, .44f);
    menuHits.clear();
    struct Row {
        std::string label, icon = {}, detail = {};
        bool checked = false;
    };
    std::vector<Row> rows;
    bool shortcuts = false, selection = false;
    switch (sheet) {
    case Sheet::Station:
    case Sheet::Episode:
        rows = {{"Share", "square.and.arrow.up"}, {"Play", "play"}};
        break;
    case Sheet::Artist:
        rows = {{"Share", "square.and.arrow.up"}};
        break;
    case Sheet::Album:
        shortcuts = true;
        rows = {{"Add to Playlist", "text.badge.plus"}};
        break;
    case Sheet::Chart:
        shortcuts = true;
        rows = {{"Go to Album", "music.note.square", catalog[targetId].title}, {"Go to Artist", "music.mic"}};
        break;
    case Sheet::Preview:
        shortcuts = true;
        rows = {{"Play", "play"}, {"Shuffle", "shuffle"}, {""}, {"Ask Siri", "circle"}};
        break;
    case Sheet::Filter:
        selection = true;
        rows = {{"All " + page.title, "music.note.list", "", true},
                {""},
                {"Favorites", "star"},
                {"Downloads", "arrow.down.circle"}};
        break;
    case Sheet::Sort: {
        selection = true;
        bool playlist = page.title == "Playlists";
        if (page.title != "Songs")
            rows = {{"Grid", "square.grid.2x2", "", !playlist}, {"List", "list.bullet", "", playlist}, {""}};
        rows.push_back({"Title"});
        rows.push_back({"Date Added"});
        if (playlist) {
            rows.push_back({"Last Played Date"});
            rows.push_back({"Updated Date"});
            rows.push_back({"Playlist Type", "", "", true});
        } else {
            rows.push_back({"Artist", "", "A-Z", true});
            if (page.title == "Albums")
                rows.push_back({"Year"});
        }
        break;
    }
    case Sheet::Genre:
        selection = true;
        rows = {{"All Genres", "", "", true},
                {""},
                {"Alternative"},
                {"Country"},
                {"Dance"},
                {"Hip-Hop"},
                {"Pop"},
                {"Rock"}};
        break;
    default:
        return;
    }
    auto rowHeight = [](const Row &r) { return r.label.empty() ? 20.f : r.detail.empty() ? 36.f : 51.f; };
    float w = std::min(250.f, canvas.w - 32), h = shortcuts ? 86.f : 20.f;
    for (auto &r : rows)
        h += rowHeight(r);
    bool above = anchor.y > canvas.h * .55f;
    float x = clampf(anchor.x - w, canvas.x + 16, canvas.right() - w - 16);
    float y = clampf(anchor.y - (above ? h : 0), top, bottom - h);
    Rect card{};
    if (preview) {
        p.box(canvas, alpha(black, .23f * clampf(menuProgress, 0, 1)));
        float cw = std::min(canvas.w - 32, 272.f);
        x = canvas.center().x - w * .5f;
        y = clampf(anchor.y + 77, top + 142, bottom - h - 18);
        card = {canvas.center().x - cw / 2, y - 140, cw, 124};
        lg::detail::PaintRange lifted(p.out);
        card.y += 12 * (1 - menuProgress);
        p.box(card, white, 32, 16);
        p.photo(cover(targetId), {card.x + 16, card.y + 16, 92, 92}, 16);
        p.text(catalog[targetId].title, card.x + 124, card.y + 54, 14, F::Semibold, black, cw - 150);
        p.text(catalog[targetId].artist, card.x + 124, card.y + 71, 12, F::Regular, sub, cw - 150);
        p.icon("chevron.right", card.right() - 16, card.center().y, 10, sub);
        lifted.apply(p.out, clampf(menuProgress, 0, 1), {});
        menuHits.push_back({card, [this] {
                                closePopup();
                                showAlbum(targetId);
                            }});
    }
    float scale = .50f + .50f * menuProgress;
    float slide = (1 - scale) * (above ? h : 0);
    Rect panel{x + w * (1 - scale), y + slide, w * scale, h * scale};
    menuGlass(p, panel, dark);
    lg::detail::PaintRange items(p.out);
    Rect resting{x, y, w, h};
    lg::detail::ControlContent content(p.out);
    p.bounds = clip(resting);
    float base = y + 10;
    auto line = [&](float v) { p.box({x + 24, v, w - 48, .5f}, alpha(ink, .14f)); };
    if (shortcuts) {
        for (int i = 0; i < 2; i++) {
            float cx = x + w * (i ? .74f : .26f);
            p.icon(i ? "square.and.arrow.up.fill" : "plus.circle.fill", cx, y + 23, 14, ink);
            p.text(i ? "Share" : "Add to Library", cx, y + 44, 11, F::Medium, ink, 0, 1);
        }
        line(y + 66);
        base += 66;
    }
    for (auto &row : rows) {
        float dy = rowHeight(row), cy = base + dy * .5f;
        if (row.label.empty())
            line(cy);
        else {
            if (row.checked)
                p.icon("checkmark", x + 25, cy, 11, ink);
            float start = selection ? 41 : 30;
            if (!row.icon.empty()) {
                p.icon(row.icon, x + start + 8, cy, 14, ink, F::Regular);
                start += 30;
            }
            p.text(row.label, x + start, cy - (row.detail.empty() ? 0 : 8), 14, F::Regular, ink,
                   w - start - 12);
            if (!row.detail.empty())
                p.text(row.detail, x + start, cy + 9, 12, F::Regular, sub, w - start - 12);
            menuHits.push_back(
                {{x, base, w, dy}, [this, label = row.label, chart, preview] {
                     closePopup();
                     if (chart && label == "Go to Artist")
                         showArtist(targetId);
                     else if (chart && label == "Go to Album")
                         showAlbum(targetId);
                     else if (label == "Play" || label == "Shuffle") {
                         choose({targetId, label == "Play" ? 0 : int(catalog[targetId].songs.size() / 2)});
                         live = !preview;
                         openPlayer(true);
                     }
                 }});
        }
        base += dy;
    }
    items.apply(p.out, clampf((menuProgress - .36f) / .59f, 0, 1), resting);
    moveMenuContent(p, content, resting, panel);
}

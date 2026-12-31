// Included inside Music. This is a visual player only. Its position changes
// when scrubbed, never from a timer, and no audio session is created.
float controlsWidth(Rect r) const { return r.w < 250 ? 50.f : 98.f; }
std::string miniText, outputName;
void mini(const ElementContext &c, DrawList &out, Rect r, bool showImage = true) {
    float side = std::min(30.f, r.h - 12), y = r.center().y;
    float controls = controlsWidth(r);
    Vec4 ink = c.darkMode ? white : black;
    Rect art{r.x + 16, y - side / 2, side, side};
    if (showImage)
        out.drawImage(
            cover(current.album), art,
            {.layer = ImageLayer::Overlay, .scale = ImageScale::Fill, .radius = 5, .clipRect = clip(r)});
    float x = art.right() + 9;
    Vec4 crop = clip({x, r.y, std::max(1.f, r.right() - x - controls), r.h});
    {
        putTextCmd(c, out, outputName, x, y - 7, 12, F::Regular, alpha(ink, .53f), 0, 2, crop);
        out.texts.back().mobileLabel = true;
    }
    putTextCmd(c, out, miniText, x, y + 7, 12, F::Semibold, ink, 0, 2, crop);
    out.texts.back().mobileLabel = true;
    putTextCmd(c, out, playing ? "sf:pause.fill" : "sf:play.fill", r.right() - controls + 24, y, 16, F::Bold,
               ink, 1, 2);
    if (controls > 50)
        putTextCmd(c, out, "sf:forward.fill", r.right() - 30, y, 15, F::Bold, live ? alpha(ink, .34f) : ink,
                   1, 2);
}
void fitMini(Renderer &renderer) {
    Rect r = tabs.layout().accessory;
    float room = std::max(1.f, r.w - 60 - controlsWidth(r));
    miniText = renderer.fitText(song().title, room, 12, F::Semibold);
    outputName = renderer.fitText("iPhone → MacBook Pro", room, 12, F::Regular);
}
void openPlayer(bool show) {
    float delay = playerMenu ? .10f : 0.f;
    if (playerMenu)
        closePopup();
    bool startFresh = show && !expanded && progress <= 0;
    expanded = show;
    velocity = 0;
    clearFocus();
    if (startFresh) {
        queue = false;
        queueTransition = 0;
        ++queueCycle;
    }
    float from = progress, to = show ? 1.f : 0.f;
    motion([this, from, to, cycle = ++playerCycle, t = -delay / .44f](float dt) mutable {
        if (cycle != playerCycle)
            return false;
        t = context().reducedMotion ? 1.f : std::min(1.f, t + dt / .44f);
        if (t < 0)
            return true;
        progress = t >= 1 ? to : lerpf(from, to, 1 - std::pow(1 - t, 3.4f));
        invalidate(tabs);
        invalidate(player);
        return t < 1;
    });
}
void playerButton(Ink &p, const std::string &symbol, float x, float y, float size, std::function<void()> tap,
                  Vec4 color = white, bool circle = false) {
    if (circle)
        p.box({x - 16, y - 16, 32, 32}, alpha(white, .18f), 16);
    p.icon(symbol, x, y, size, color, F::Semibold);
    if (tap)
        playerHits.push_back({{x - 22, y - 22, 44, 44}, std::move(tap)});
}
void bar(Ink &p, Rect r, float fraction) {
    p.box(r, alpha(white, .27f), r.h / 2);
    if (fraction > 0)
        p.box({r.x, r.y, r.w * fraction, r.h}, alpha(white, .83f), r.h / 2);
}

void toggleQueue() {
    queue = !queue;
    motion([this, cycle = ++queueCycle](float dt) {
        if (cycle != queueCycle)
            return false;
        float target = queue ? 1.f : 0.f;
        queueTransition =
            lerpf(queueTransition, target, context().reducedMotion ? 1.f : 1 - std::exp(-19 * dt));
        if (std::abs(queueTransition - target) < .002f)
            queueTransition = target;
        invalidate(player);
        return queueTransition != target;
    });
}
void drawPlayer(Ink &p) {
    playerHits.clear();
    float h = canvas.h, w = canvas.w, mid = canvas.center().x;
    Rect source = tabs.layout().accessory;
    float inset = source.x * (1 - progress);
    float edge = lerpf(source.bottom(), h, progress);
    float offset = source.y * (1 - progress);
    float radius = lerpf(24.f, 54.f, progress);
    Rect pane{inset, offset, lerpf(source.w, p.c.vpW, progress), edge - offset};
    if (progress > .965f)
        radius *= clampf((1 - progress) * 28, 0, 1);
    // Transfer the real accessory material into the moving panel. Keep
    // a single cover all the way from the 30 pt thumbnail to the full sleeve.
    float washOpacity = clampf(progress / .16f, 0, 1);
    if (washOpacity < 1) {
        auto lens = makeGlassCmd(p.c, pane, radius, GlassVariant::Regular);
        applyGlassOverride(lens, tabs.glassStyle);
        lens.transparency = washOpacity;
        p.out.glassOverlay.push_back(lens);
    }
    lg::detail::PaintRange surface(p.out);
    p.box(pane, Vec4::hex(0x20212c), radius);
    auto &bg = backgrounds[current.album];
    if (!bg)
        bg = wash(cover(current.album));
    if (bg)
        p.photo(bg, pane, radius);
    surface.apply(p.out, washOpacity, {});
    lg::detail::PaintRange appearance(p.out);
    p.bounds = clip(pane);
    if (progress < .17f) {
        float alphaMini = clampf(1 - progress * 10, 0, 1);
        if (alphaMini > 0) {
            auto miniRect = source;
            miniRect.y = offset;
            float shift = std::min(progress * 390, source.w * .25f);
            miniRect.x += shift;
            miniRect.w -= shift;
            mini(p.c, p.out, miniRect, false);
            appearance.apply(p.out, alphaMini, pane);
        }
    }
    p.bounds = clip(pane);
    float handle = offset + top + 7;
    lg::detail::PaintRange grabber(p.out);
    p.box({mid - 30, handle, 60, 4}, alpha(white, .37f), 3);
    grabber.apply(p.out, clampf((progress - .68f) / .32f, 0, 1), {});
    playerHits.push_back({{mid - 54, handle - 21, 108, 44}, [this] { openPlayer(false); }});
    bool wide = w > h * 1.17f;
    if (live && !wide) {
        p.box(pane, alpha(black, .48f * washOpacity), radius);
        drawLive(p, offset, pane);
        return;
    }
    float room = bottom - top - 20;
    float width = std::min((wide ? w * .47f : w) - 68, 444.f);
    float artSize =
        wide ? std::min({w * .43f, room - 24, 448.f}) : std::min(width, room * (room < 600 ? .43f : .48f));
    float artX = wide ? mid - w * .244f : mid;
    float artY = wide ? offset + top + room * .5f + 14 : handle + 30 + artSize / 2;
    float rightX = wide ? mid + w * .244f : mid;
    float x = rightX - width / 2, right = x + width;
    float y = wide ? handle + 35 : artY + artSize / 2 + std::clamp(room * .07f, 35.f, 64.f);
    float base = offset + bottom - 45;
    float range = std::max(163.f, base - y);
    float q = wide ? 0.f : queueTransition * clampf((progress - .22f) / .4f, 0, 1);
    float qArt = clampf(1 - q * 1.7f, 0, 1);
    if (qArt > 0) {
        lg::detail::PaintRange sleeve(p.out);
        float size = lerpf(30.f, artSize * lerpf(.84f, 1.f, playScale) * (1 - q * .34f), progress);
        Rect art{lerpf(source.x + 16, artX - size / 2, progress),
                 lerpf(offset + 9, artY - size / 2, progress), size, size};
        p.box(art, alpha(black, .4f), 10, 28);
        p.photo(cover(current.album), art, lerpf(5.f, 10.f, progress));
        sleeve.apply(p.out, qArt, {});
    }
    lg::detail::PaintRange controls(p.out);
    if (q > .36f) {
        lg::detail::PaintRange upcoming(p.out);
        float shift = (1 - q) * 36;
        p.text("Playing Next", x, handle + 44 + shift, 23, F::Bold, white);
        int count = int(album().songs.size());
        for (int i = 1; i < count && handle + 36 + i * 60 < y - 52; i++) {
            int n = (current.index + i) % count;
            float cy = handle + 36 + i * 60 + shift;
            p.photo(cover(current.album), {x, cy - 22, 44, 44}, 5);
            p.text(album().songs[n].title, x + 54, cy - 9, 16, F::Medium, white, width - 82);
            p.text(album().artist, x + 54, cy + 10, 14, F::Regular, dim, width - 82);
            p.icon("line.3.horizontal", right - 10, cy, 14, dim);
            if (queue && q > .93f)
                playerHits.push_back({{x, cy - 28, width, 56}, [this, n] { choose({current.album, n}); }});
        }
        upcoming.apply(p.out, clampf((q - .36f) / .64f, 0, 1), {});
    }
    lg::detail::PaintRange trackMetadata(p.out);
    p.text(song().title, x + trackDirection * (1 - trackReveal) * 18, y - 10, 21, F::Semibold, white,
           width - 88);
    p.text(album().artist, x, y + 15, 20, F::Regular, dim, width - 88);
    trackMetadata.apply(p.out, trackReveal, {});
    playerButton(
        p, favorite ? "star.fill" : "star", right - 59, y, 16,
        [this] {
            favorite = !favorite;
            invalidate(player);
        },
        white, true);
    playerButton(
        p, "ellipsis", right - 16, y, 16,
        [this, wide] {
            if (!wide) {
                playerMenu = true;
                animatePopup();
            }
        },
        white, true);
    scrub = {x, y + range * .22f, width, 6};
    bar(p, scrub, position);
    int duration = song().seconds, elapsed = int(duration * position);
    p.text(clockText(elapsed), x, scrub.y + 22, 12, F::Medium, dim);
    p.text("−" + clockText(duration - elapsed), right, scrub.y + 22, 12, F::Medium, dim, 0, 2);
    float cy = y + range * .48f;
    playerButton(p, "backward.fill", rightX - width * .32f, cy, 29, [this] { skip(-1); });
    playerButton(p, playing ? "pause.fill" : "play.fill", rightX, cy, 44, [this] { toggle(); });
    playerButton(p, "forward.fill", rightX + width * .32f, cy, 29, [this] { skip(1); });
    sound = {x + 28, y + range * .735f, width - 63, 5};
    bar(p, sound, volume);
    p.icon("speaker.fill", x + 6, sound.y + 3, 14, dim);
    p.icon("speaker.wave.3.fill", right - 10, sound.y + 3, 14, dim);
    float icons = base;
    playerButton(p, "quote.bubble.fill", rightX - width * .31f, icons, 21, {}, dim);
    playerButton(p, "airplay.audio", rightX, icons, 22, {}, white);
    playerButton(
        p, "list.bullet", rightX + width * .31f, icons, 22,
        [this, wide] {
            if (!wide)
                toggleQueue();
        },
        queue ? white : dim, queue);
    if (progress < 1)
        controls.apply(p.out, clampf(progress * 2.3f, 0, 1), pane);
    if (playerMenu)
        drawTrackMenu(p, right, y);
}

// Live radio has a single transport action and no seek position.
void drawLive(Ink &p, float offset, Rect pane) {
    float center = canvas.center().x;
    float room = bottom - top, base = offset + top;
    float w = std::min(canvas.w - 64, 460.f), x = center - w / 2, right = x + w;
    float y = base + room * .555f;
    float side = std::min(w * lerpf(.734f, 1.f, playScale), room * lerpf(.315f, .42f, playScale));
    Rect art{center - side / 2, base + room * .256f - side / 2, side, side};
    auto source = tabs.layout().accessory;
    float scale = lerpf(30.f, side, progress);
    float k = queueTransition * clampf((progress - .22f) / .40f, 0, 1);
    art = {lerpf(lerpf(source.x + 16, art.x, progress), x, k),
           lerpf(offset + 9, art.y, progress) * (1 - k) + (base + 19) * k, lerpf(scale, 72, k),
           lerpf(scale, 72, k)};
    p.box(art, alpha(black, .2f), 10, 12);
    p.photo(cover(current.album), art, lerpf(5.f, 10.f, progress));
    lg::detail::PaintRange controls(p.out);
    // Hide the captions as the cover passes through their previous
    // position, then fade them back in to the right of the small cover.
    float strength = clampf(std::max(1 - k * 3.5f, (k - .84f) / .16f), 0, 1);
    float titleX = lerpf(x, x + 84, k), titleY = lerpf(y, base + 55, k * k * (3 - 2 * k));
    lg::detail::PaintRange metadata(p.out);
    p.text(song().title, titleX, titleY - lerpf(12, 8, k), lerpf(20, 14, k), F::Semibold, white,
           right - titleX - 38);
    p.text(album().artist, titleX, titleY + lerpf(12, 8, k), lerpf(20, 12, k), F::Regular, dim,
           right - titleX - 38);
    playerButton(p, "ellipsis", right - 16, titleY, 17, [this] {
        playerMenu = true;
        animatePopup();
    });
    metadata.apply(p.out, strength, {});
    if (k > .01f) {
        lg::detail::PaintRange tools(p.out);
        float width = (w - 39) / 4;
        const char *icons[] = {"shuffle", "repeat", "infinity", "waveform"};
        for (int i = 0; i < 4; i++) {
            Rect key{x + (width + 13) * i, base + 99, width, 38};
            p.box(key, alpha(white, .085f * k), 19);
            p.icon(icons[i], key.center().x, key.center().y, 15, alpha(white, .12f * k));
        }
        float label = base + room * .314f;
        p.text("To see the schedule and find more live shows,", center, label, std::min(14.f, w / 21.8f),
               F::Regular, alpha(white, .64f * k), w, 1);
        p.text("explore Radio.", center, label + 18, 14, F::Regular, alpha(white, .64f * k), w, 1);
        tools.apply(p.out, clampf((k - .53f) / .47f, 0, 1), {});
    }
    float meter = y + room * .075f;
    for (int i = 0; i < 34; i++) {
        float a = alphaGradient(i / 34.f);
        float length = (w / 2 - 28) / 34;
        p.box({x + i * length, meter - 3.5f, length + .15f, 7}, alpha(white, a));
        p.box({right - (i + 1) * length, meter - 3.5f, length + .15f, 7}, alpha(white, a));
    }
    p.text("LIVE", center, meter, 12, F::Bold, white, 0, 1);
    playerButton(p, playing ? "pause.fill" : "play.fill", center, meter + room * .117f, 38,
                 [this] { toggle(); });
    float level = base + room * .862f;
    sound = {x + 25, level - 3.5f, w - 59, 7};
    bar(p, sound, volume);
    p.icon("speaker.fill", x + 6, level, 13, dim);
    p.icon("speaker.wave.3.fill", right - 11, level, 13, dim);
    float icons = base + room * .928f;
    p.icon("quote.bubble", center - w * .337f, icons, 20, alpha(white, .23f));
    p.icon("laptopcomputer", center, icons, 21, dim);
    if (k > .01f)
        p.box({center + w * .337f - 19, icons - 19, 38, 38}, alpha(white, .58f * k), 19);
    playerButton(
        p, "list.bullet", center + w * .337f, icons, 20, [this] { toggleQueue(); },
        queue ? alpha(black, .74f) : dim);
    p.text("iPhone → MacBook Pro", center, icons + 30, 11, F::Semibold, dim, 0, 1);
    if (progress < 1)
        controls.apply(p.out, clampf(progress * 2.3f, 0, 1), pane);
    if (playerMenu)
        drawTrackMenu(p, right, titleY);
}
float alphaGradient(float progress) const { return .24f * (1 - progress) * (1 - progress); }

void drawTrackMenu(Ink &p, float right, float y) {
    DrawList::ScopedOverlayGroup group(p.out, DrawList::OverlayLayer::Menu);
    ElementContext c = p.c;
    c.darkMode = true;
    float w = std::min(canvas.w - 32, 250.f);
    Rect menu{right - w, std::max(top, y - 245), w, 261};
    float x = menu.x, base = menu.y;
    if (y < top + 126)
        menu.y = y - 16;
    float f = .46f + menuProgress * .54f;
    Rect reveal{right - menu.w * f, menu.y + (y < top + 126 ? 0 : menu.h * (1 - f)), menu.w * f, menu.h * f};
    menuGlass(p, reveal, true);
    lg::detail::PaintRange labels(p.out);
    base = menu.y;
    lg::detail::ControlContent content(p.out);
    p.bounds = clip(menu);
    playerHits.clear();
    playerHits.push_back({canvas, [this] { closePopup(); }});
    p.icon("plus.circle.fill", x + w * .26f, base + 24, 14, white);
    p.text("Add to Library", x + w * .26f, base + 44, 11, F::Medium, white, 0, 1);
    p.icon("square.and.arrow.up", x + w * .74f, base + 24, 14, white);
    p.text("Share", x + w * .74f, base + 44, 11, F::Medium, white, 0, 1);
    for (float offset : {66.f, 122.f})
        p.box({x + 23, base + offset, w - 46, .5f}, alpha(white, .16f));
    p.icon("text.badge.plus", x + 37, base + 94, 13, white);
    p.text("Add to Playlist", x + 58, base + 94, 14, F::Regular, white);
    p.icon("music.note.square.stack", x + 37, base + 165, 13, white);
    p.text("Go to Album", x + 58, base + 155, 14, F::Regular, white);
    p.text(album().title, x + 58, base + 173, 12, F::Regular, dim, w - 75);
    p.icon("music.mic", x + 37, base + 226, 13, white);
    p.text("Go to Artist", x + 58, base + 217, 14, F::Regular, white);
    p.text(album().artist, x + 58, base + 234, 12, F::Regular, dim, w - 75);
    labels.apply(p.out, clampf((menuProgress - .68f) / .30f, 0, 1), menu);
    moveMenuContent(p, content, menu, reveal);
    playerHits.push_back({{x, base + 122, w, 76}, [this] {
                              openPlayer(false);
                              showAlbum(current.album);
                          }});
    playerHits.push_back({{x, base + 198, w, 63}, [this] {
                              openPlayer(false);
                              showArtist(current.album);
                          }});
}

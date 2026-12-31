// Included inside Music. A gesture retains its initial owner through release,
// including when it moves over a floating control or outside the viewport.
enum class Gesture { None, Browse, Shelf, Scroll, Edge, Mini, Lift, Player, Dismiss, Scrub, Volume, Control };
Gesture gesture = Gesture::None;
Vec2 down{}, last{};
int row = -1;
float velocity = 0, playerOrigin = 0, shelfOrigin = 0;
bool priorExpansion = false, miniPull = false;
int miniPart = 0;

void buildDrawList(DrawList &out, Renderer &r) override {
    positionTabs();
    updateSearch();
    const bool dark = context().darkMode;
    // The same optical response follows the artwork as it scrolls.
    // The selection tint is lighter when there is no cover under the tabs.
    const bool plain = tabs.value() == "library" || (searching() && search.searchActive()) ||
                       (root() && tabs.value() == "home" && limit > 0 && page.offset >= limit - 15);
    search.config.glass.fillColor = search.searchActive() ? alpha(dark ? black : white, .38f)
                                    : dark                ? Vec4::hex(0x2c2c2e)
                                                          : Vec4::hex(0xeeeeef);
    search.config.glass.suppressOutline = !search.searchActive();
    search.config.glass.rimHighlightAmount = search.searchActive() ? .22f : 0;
    // Titles passing under controls need more frost than a continuous
    // cover or a plain canvas. Keep the rim profile constant in both cases.
    const bool typeUnderBar = darkPage() || page.kind == PageKind::Charts ||
                              (root() && tabs.value() == "radio") ||
                              (root() && tabs.value() == "home" && canvas.h < 680);
    float contraction = tabs.minimization.progress();
    tabs.glassStyle.blurMix = lerpf(typeUnderBar ? .465f : dark ? .27f : .115f, .465f, contraction);
    search.config.iconColor = dark ? white : black;
    search.config.placeholderColor = Vec4::hex(0x8e8e93);
    tabs.glassStyle.fillColor = dark ? alpha(white, .077f) : alpha(white, .405f);
    tabs.tintColor = dark ? Vec4::hex(0x45c4ff) : Vec4::hex(0x007aff);
    tabs.selectionColor = alpha(black, (1 - contraction) * (plain ? .076f : dark ? .29f : .21f));
    back.configuration.background.fillColor = more.configuration.background.fillColor =
        tabs.glassStyle.fillColor;
    float miniAlpha = progress > 0 ? 0.f : 1.f;
    if (miniAlpha != tabs.accessoryOpacity) {
        tabs.accessoryOpacity = miniAlpha;
        invalidate(tabs);
    }
    fitMini(r);
    DrawList floating;
    GlassApp::buildDrawList(floating, r);
    composePage(out, floating);
}

int miniTarget(Vec2 pos) const {
    Rect r = tabs.layout().accessory;
    float width = controlsWidth(r);
    if (pos.x < r.right() - width)
        return 0;
    return width > 50 && pos.x > r.right() - 54 ? 2 : 1;
}
void miniTap() {
    if (miniPart == 1)
        toggle();
    else if (miniPart == 2) {
        if (!live)
            skip(1);
    } else
        openPlayer(true);
    miniPart = 0;
}

void scrollBy(float dy) {
    float v = clampf(page.offset + dy, 0, limit);
    if (v == page.offset)
        return;
    page.offset = v;
    bool collapse = page.offset > 72 && dy > 0 && page.offset < limit - 1;
    if ((collapse || dy < -1 || page.offset == limit || page.offset == 0) &&
        collapse != tabs.minimization.minimized()) {
        minimize(collapse);
    }
    if (searching()) {
        search.frame.y = top + searchOffset();
        invalidate(search);
    }
    invalidate(feed);
}
void scrollToTop() {
    velocity = 0;
    if (page.offset <= 0)
        return;
    if (context().reducedMotion) {
        scrollBy(-page.offset);
        return;
    }
    motion([this, cycle = pageCycle, press = pressCycle, lastOffset = page.offset](float dt) mutable {
        // A new touch, wheel scroll or page change takes over immediately.
        if (cycle != pageCycle || press != pressCycle || page.offset != lastOffset)
            return false;
        float next = page.offset * std::exp(-18.f * dt);
        scrollBy((next < .5f || context().reducedMotion ? 0.f : next) - page.offset);
        lastOffset = page.offset;
        return page.offset > 0;
    });
}
int shelfAt(Vec2 point) const {
    for (int i = 0; i < int(page.shelves.size()); i++)
        if (page.shelves[i].frame.h > 0 && page.shelves[i].frame.contains(point))
            return i;
    return -1;
}
void scrollAcross(int index, float dx) {
    auto &s = page.shelves[index];
    s.x = clampf(s.x + dx, 0, s.limit);
    invalidate(feed);
}
void settleShelf(int index, float origin = -1) {
    auto &s = page.shelves[index];
    if (s.pitch <= 0)
        return;
    float target = clampf(std::round(s.x / s.pitch) * s.pitch, 0, s.limit);
    if (s.limit - s.x < s.pitch * .35f)
        target = s.limit;
    if (origin >= 0)
        target = origin;
    motion([this, index, target, cycle = pageCycle, press = pressCycle](float dt) {
        if (cycle != pageCycle || press != pressCycle)
            return false;
        auto &shelf = page.shelves[index];
        float d = target - shelf.x;
        bool moving = gesture == Gesture::None && !context().reducedMotion && std::abs(d) > .4f;
        shelf.x = moving ? target - d * std::exp(-22.f * dt) : target;
        invalidate(feed);
        return moving;
    });
}
void glide() {
    motion([this, cycle = pageCycle, press = pressCycle](float dt) {
        if (cycle != pageCycle || press != pressCycle)
            return false;
        if (gesture != Gesture::None || context().reducedMotion || std::abs(velocity) < 5)
            return false;
        scrollBy(velocity * dt);
        velocity *= std::exp(-7.f * dt);
        return page.offset > 0 && page.offset < limit;
    });
}
void slider(Vec2 pos) {
    Rect r = gesture == Gesture::Scrub ? scrub : sound;
    float &value = gesture == Gesture::Scrub ? position : volume;
    value = clampf((pos.x - r.x) / r.w, 0, 1);
    invalidate(player);
}
static void activate(const std::vector<Hit> &items, Vec2 pos) {
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        if (it->rect.contains(pos)) {
            auto tap = it->tap;
            tap();
            return;
        }
    }
}
void onInput(const InputEvent &e) override {
    using E = InputEvent;
    using G = Gesture;
    Vec2 pos{e.x, e.y};
    bool cancel = e.type == E::FocusLost || e.type == E::Cancel;
    if (closingMenu)
        return;
    if (sheet != Sheet::None || playerMenu) {
        if (cancel || (e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
            bool pulling = menuPull.captured;
            if (pulling)
                menuPull.onPointerUp(menuPull.pointer, false, menuFrame);
            if (!pulling || e.type != E::Cancel)
                closePopup();
            gesture = G::None;
            return;
        }
        if (e.type == E::MouseDown) {
            down = pos;
            gesture = G::Control;
            if (menuFrame.contains(pos))
                grabMenu(pos);
        }
        if (e.type == E::MouseMove && menuPull.captured)
            menuPull.onPointerMove(pos, menuFrame.contains(pos), menuFrame);
        if (e.type == E::MouseUp) {
            bool wasPulling = menuPull.captured;
            if (wasPulling)
                menuPull.onPointerUp(pos, false, menuFrame);
            if (wasPulling && menuPull.dragged) {
                gesture = G::None;
                return;
            }
            if (!previewHeld && gesture == G::Control && menuProgress > .78f) {
                activate(playerMenu ? playerHits : menuHits, pos);
                if (sheet != Sheet::None)
                    closePopup();
            }
            previewHeld = false;
            gesture = G::None;
        }
        return;
    }
    if (more.isModal()) {
        gesture = G::None;
        GlassApp::onInput(e);
        return;
    }
    if (e.type == E::KeyDown && e.keyCode == KeyCode::Escape) {
        if (playerMenu) {
            closePopup();
            return;
        }
        if (expanded) {
            openPlayer(false);
            gesture = G::None;
            return;
        }
        if (searching() && search.searchActive()) {
            search.cancelSearch();
            invalidate(search);
            return;
        }
        if (!root()) {
            pop();
            gesture = G::None;
            return;
        }
    }
    if (cancel) {
        if (gesture == G::Dismiss || gesture == G::Lift)
            openPlayer(priorExpansion);
        if (gesture == G::Edge)
            releaseEdge(true);
        if (gesture == G::Shelf)
            settleShelf(row, shelfOrigin);
        gesture = G::None;
        velocity = 0;
        miniPart = 0;
        GlassApp::onInput(e);
        return;
    }
    if (e.type == E::MouseDown) {
        down = last = pos;
        ++pressCycle;
        leftAction = isVisible(alternate) && alternate.frame.contains(pos)
                         ? pos.x < alternate.frame.center().x
                         : pos.x < more.frame.center().x;
        velocity = 0;
        priorExpansion = expanded;
        playerOrigin = progress;
        if (progress > 0 || expanded) {
            if (!expanded || progress < .999f) {
                ++playerCycle;
                gesture = G::Lift;
                return;
            }
            gesture = G::Player;
            if (playerMenu)
                return;
            if (!live && scrub.inset(-6, -14).contains(pos))
                gesture = G::Scrub;
            else if (sound.inset(-6, -18).contains(pos))
                gesture = G::Volume;
            if (gesture != G::Player)
                slider(pos);
            return;
        }
        if ((returningEdge || (pageReveal < .97f && passage != Passage::Switch)) && !tabs.contains(pos) &&
            !tabs.layout().accessory.contains(pos))
            return;
        if (tabs.layout().accessory.contains(pos)) {
            gesture = G::Mini;
            miniPull = false;
            miniPart = miniTarget(pos);
        } else if (tabs.contains(pos) || (isVisible(back) && back.frame.contains(pos)) ||
                   (isVisible(more) && more.frame.contains(pos)) ||
                   (isVisible(alternate) && alternate.frame.contains(pos)) ||
                   (searching() && search.contains(pos))) {
            gesture = G::Control;
        } else {
            if (pageReveal < .995f || returningEdge)
                return;
            if (!root() && (rightToLeft ? canvas.right() - pos.x : pos.x - canvas.x) < 21.f &&
                !ancestors.empty() && !ancestors.back().backdropRects.empty()) {
                gesture = G::Edge;
                return;
            }
            if (searching())
                clearFocus();
            gesture = G::Browse;
            row = shelfAt(pos);
            if (row >= 0)
                shelfOrigin = page.shelves[row].x;
            if (heldAlbum >= 0 && heldArt.contains(pos)) {
                motion([this, cycle = pressCycle, time = 0.f](float dt) mutable {
                    if (gesture != Gesture::Browse || cycle != pressCycle)
                        return false;
                    time += dt;
                    if (time < .47f)
                        return true;
                    previewHeld = true;
                    showPopup(Sheet::Preview, heldArt.center(), heldAlbum);
                    return false;
                });
            }
            return;
        }
    }
    if (gesture == G::Control || gesture == G::Mini) {
        const bool controlsSearch = searching() && gesture == G::Control;
        // An upward lift opens the sheet. Once a horizontal or diagonal
        // pull has engaged, crossing the edge cannot take that drag away.
        if (gesture == G::Mini && e.type == E::MouseMove && !miniPull &&
            std::hypot(pos.x - down.x, pos.y - down.y) > 7)
            miniPull = down.y - pos.y <= 1.3f * std::abs(pos.x - down.x);
        if (gesture == G::Mini && e.type == E::MouseMove && !miniPull && down.y - pos.y > 7) {
            GlassApp::onInput(E::signal(E::Cancel));
            miniPart = 0;
            gesture = G::Lift;
            ++playerCycle;
            queue = false;
            queueTransition = 0;
            ++queueCycle;
            progress = clampf((down.y - pos.y) / std::max(1.f, tabs.layout().accessory.y), 0, 1);
            invalidate(player);
            return;
        }
        if (e.type == E::MouseUp) {
            if (gesture == G::Mini && (miniPull || miniPart != miniTarget(pos))) {
                gesture = G::None;
                miniPart = 0;
                GlassApp::onInput(E::signal(E::Cancel));
                return;
            }
            gesture = G::None;
        }
        GlassApp::onInput(e);
        if (controlsSearch) {
            updateSearch();
            invalidate(feed);
        }
        return;
    }
    if (e.type == E::Scroll && !expanded && progress == 0) {
        int shelf = shelfAt(pos);
        if (shelf >= 0 && (std::abs(e.dx) > std::abs(e.dy) || e.shift))
            scrollAcross(shelf, e.shift ? -e.dy : -e.dx);
        else
            scrollBy(-e.dy);
        return;
    }
    if (gesture == G::None) {
        if (progress <= 0 && !expanded)
            GlassApp::onInput(e);
        return;
    }
    float dx = pos.x - down.x, dy = pos.y - down.y;
    bool moved = std::abs(dx) > 6 || std::abs(dy) > 6;
    if (e.type == E::MouseMove && gesture == G::Edge) {
        edgeProgress = clampf(dx * (rightToLeft ? -1 : 1) / canvas.w, 0, 1);
        invalidate(feed);
        return;
    }
    if (e.type == E::MouseMove && gesture == G::Lift) {
        progress = clampf(playerOrigin - dy / std::max(1.f, tabs.layout().accessory.y), 0, 1);
        invalidate(player);
        return;
    }
    if (e.type == E::MouseMove) {
        if (gesture == G::Browse && moved)
            gesture = row >= 0 && std::abs(dx) > std::abs(dy) ? G::Shelf : G::Scroll;
        if (gesture == G::Scroll) {
            float delta = last.y - pos.y;
            scrollBy(delta);
            velocity = clampf(.6f * velocity + 24 * delta, -2000, 2000);
        } else if (gesture == G::Shelf)
            scrollAcross(row, last.x - pos.x);
        else if (gesture == G::Scrub || gesture == G::Volume)
            slider(pos);
        else if (gesture == G::Dismiss || (gesture == G::Player && dy > 6 && dy > std::abs(dx))) {
            if (gesture != G::Dismiss)
                ++playerCycle;
            gesture = G::Dismiss;
            progress = clampf(playerOrigin - dy / std::max(1.f, tabs.layout().accessory.y), 0, 1);
            invalidate(player);
        }
        last = pos;
    } else if (e.type == E::MouseUp) {
        G was = std::exchange(gesture, G::None);
        if (was == G::Browse && !moved && pos.y > top + (searching() ? 36 : root() ? 60 : 50))
            activate(hits, pos);
        else if (was == G::Scroll)
            glide();
        else if (was == G::Shelf)
            settleShelf(row);
        else if (was == G::Player && !moved && (!playerMenu || menuProgress > .78f))
            activate(playerHits, pos);
        else if (!live && was == G::Player && std::abs(dx) > 55)
            skip(dx < 0 ? 1 : -1);
        else if (was == G::Dismiss)
            openPlayer(dy < canvas.h * .14f);
        else if (was == G::Lift)
            openPlayer(!moved ? !priorExpansion : progress > (priorExpansion ? .83f : .17f));
        else if (was == G::Edge)
            releaseEdge(false);
    }
}

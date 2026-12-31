// The sample offer is a static design element. It never contacts a store.
void offerBanner(Ink &p, float y, bool inverted) {
    Rect r{canvas.x + 20, y, canvas.w - 40, 54};
    Vec4 ink = inverted ? black : white;
    p.box(r, inverted ? white : black, 27);
    p.out.drawImage(note, {r.x + 15, y + 13, 19, 23},
                    {.layer = ImageLayer::Backdrop, .clipRect = p.bounds, .tint = ink});
    p.icon("apple.logo", r.x + 51, y + 17, 12, ink, F::Semibold);
    p.text("music", r.x + 59, y + 17, 14, F::Bold, ink);
    p.text("Try one month free.", r.x + 45, y + 36, 12, F::Regular, ink);
    p.box({r.right() - 42, y + 12, 30, 30}, Vec4::hex(0x008aff, inverted ? .15f : .08f), 15);
    p.icon("chevron.right", r.right() - 27, y + 27, 9, Vec4::hex(0x008aff));
}
float radio(Ink &p, float start) {
    float x = canvas.x + 20, y = start;
    offerBanner(p, y, false);
    p.text("Radio", x, y + 114, 34, F::Bold, p.ink);
    y += 156;
    float side = (canvas.w - 64) / 3;
    for (int i = 0; i < 6; i++) {
        Rect b{x + (i % 3) * (side + 12), y + (i / 3) * (side + 12), side, side};
        p.out.backdropRects.push_back(
            makeRectCmd(p.c, b, 20, p.paper, alpha(p.ink, .055f), .5f, alpha(black, .09f), 20, 10, p.bounds));
        p.photo(cover(int(catalog.size()) + i), b, 20, i == 0 || i == 4 ? .48f : 1.f);
        action(b, [this, i] {
            choose({i, 1});
            live = true;
            openPlayer(true);
        });
    }
    y += 2 * side + 12 + 42;
    p.text("Listen to Live Radio for Free", x, y, 17, F::Semibold, p.ink, canvas.w - 40);
    y += 23;
    float width = std::min(384.f, (canvas.w - 40) * .835f), h = width * .6667f;
    auto &s = page.shelves[0];
    s.pitch = width + 12;
    s.frame = {canvas.x, y, canvas.w, h + 90};
    s.limit = std::max(0.f, 2 * s.pitch - 12 - (canvas.w - 40));
    s.x = clampf(s.x, 0, s.limit);
    for (int i = 0; i < 2; i++) {
        Rect b{x + i * s.pitch - s.x, y, width, h + 90};
        float bottom = y + h;
        p.box(b, Vec4::hex(i ? 0x35214b : 0x362032), 13);
        int id = int(catalog.size()) + stationCount + 14 + i;
        auto &art = cover(id);
        if (art) {
            auto prior = p.bounds;
            p.bounds = clip({b.x, y, width, h});
            p.photo(art, {b.x, b.y, width, h + 13}, 13);
            p.bounds = prior;
        }
        p.text(i ? "Apple Music 1" : "Apple Music Club", b.x + 16, bottom + 19, 11, F::Semibold, white,
               width - 28);
        p.text(i ? "NYE 2027: DJ Mix" : "NYE 2027: Soulection", b.x + 16, bottom + 36, 12, F::Bold, white,
               width - 28);
        p.text("A New Year’s Eve DJ set.", b.x + 16, bottom + 53, 12, F::Regular, white, width - 28);
        action(b, [this, i] {
            choose({9 + i, 0});
            live = true;
            openPlayer(true);
        });
    }
    return lowerRadio(p, stations(p, 1, s.frame.bottom() + 42, false));
}

float library(Ink &p, float y) {
    y -= 25;
    const std::string names[] = {"Playlists", "Artists",      "Albums",    "Songs",      "Music Videos",
                                 "Genres",    "Compilations", "Composers", "TV & Movies"};
    const std::string icons[] = {"music.note.list",
                                 "music.mic",
                                 "square.stack",
                                 "music.note",
                                 "music.note.tv",
                                 "guitars",
                                 "person.2.square.stack",
                                 "music.quarternote.3",
                                 "tv"};
    for (int i = 0; i < 9; ++i) {
        if (!editing && !visibleRows[i])
            continue;
        float x = canvas.x + 20;
        if (editing) {
            p.icon(visibleRows[i] ? "checkmark.circle.fill" : "circle", x + 10, y + 26, 17,
                   visibleRows[i] ? p.ink : alpha(p.ink, .2f), F::Regular);
            x += 40;
        }
        p.icon(icons[i], x + 11, y + 26, 18, p.ink, F::Regular);
        p.text(names[i], x + 38, y + 26, 14, F::Regular, p.ink);
        p.icon(editing ? "line.3.horizontal" : "chevron.right", canvas.right() - (editing ? 30 : 25), y + 26,
               editing ? 15 : 10, alpha(p.ink, .24f), F::Semibold);
        separator(p, x + 38, y + 52);
        action({canvas.x + 16, y, canvas.w - 32, 52}, [this, i, name = names[i]] {
            if (editing) {
                visibleRows[i] = !visibleRows[i];
                invalidate(feed);
            } else
                showList(name, {});
        });
        y += 52;
    }
    return y;
}

float emptyCollection(Ink &p, float y) {
    float center = canvas.center().x;
    p.text(page.title, canvas.x + 20, y, 30, F::Bold, p.ink);
    y = std::max(y + 96, canvas.h * .483f);
    if (page.title == "Playlists" || page.title == "Artists") {
        bool playlists = page.title == "Playlists";
        p.icon(playlists ? "music.note.list" : "music.mic", center, y + 10, 39, Vec4::hex(0x8e8e93),
               F::Semibold);
        p.text(playlists ? "Playlists you create will appear here."
                         : "Add an artist’s music and they will appear here.",
               center, y + 59, std::min(14.f, canvas.w / 26), F::Regular, Vec4::hex(0x8e8e93), canvas.w - 26,
               1);
        return y + 90;
    }
    if (page.title == "Songs")
        p.icon("music.note", center, y, 38, Vec4::hex(0x8e8e93));
    else
        p.out.drawImage(note, {center - 23, y - 22, 46, 50},
                        {.layer = ImageLayer::Backdrop, .clipRect = p.bounds, .tint = Vec4::hex(0x8e8e93)});
    const float size = std::min(14.f, canvas.w / 23.f);
    p.text("Music purchased in iTunes or added from your", center, y + 50, size, F::Regular, p.sub,
           canvas.w - 32, 1);
    p.text("computer will appear here.", center, y + 69, size, F::Regular, p.sub, canvas.w - 32, 1);
    return y + 90;
}
float searchOffer(Ink &p, float y) {
    float mid = canvas.center().x, w = canvas.w - 40;
    float h = std::min(w * .625f, 280.f), base = y + h;
    Rect card{canvas.x + 20, y, w, h + 151};
    p.out.backdropRects.push_back(
        makeRectCmd(p.c, card, 14, p.paper, {}, 0, alpha(black, .065f), 16, 7, p.bounds));
    auto previous = p.bounds;
    float clipY = std::max(y, p.bounds.y);
    if (base > clipY) {
        p.bounds = clip({canvas.x, clipY, canvas.w, base - clipY});
        p.photo(offer, {card.x, y, w, h + 20}, 14);
        float unit = std::min(1.f, w / 350);
        p.icon("apple.logo", mid - 100 * unit, y + h * .5f, 44 * unit, white, F::Bold);
        auto before = p.out.texts.size();
        p.text("music", mid + 23 * unit, y + h * .5f, 58 * unit, F::Bold, white, w - 40, 1);
        if (p.out.texts.size() != before) {
            p.out.texts.back().drawScale = 1.22f;
            p.out.texts.back().drawScaleY = 1.f;
        }
        p.icon("xmark.circle.fill", card.right() - 19, y + 19, 13, dim);
        action({card.right() - 39, y, 39, 39}, [this] {
            dismissOffer = true;
            invalidate(feed);
        });
        p.bounds = previous;
    }
    float f = std::min(19.f, (w - 24) / 17.45f);
    p.text("Try Apple Music free for one month.", mid, base + 27, f, F::Bold, p.ink, w - 18, 1);
    float small = std::min(11.5f, (w - 22) / 29.f);
    p.text("Discover millions of songs and take your music library", mid, base + 50, small, F::Regular, p.ink,
           w - 16, 1);
    p.text("with you on all your devices.", mid, base + 63, small, F::Regular, p.ink, w - 16, 1);
    p.box({mid - 66, base + 82, 132, 28}, Vec4::hex(0x008aff), 14);
    p.text("Try It Free", mid, base + 96, 12, F::Semibold, white, 0, 1);
    p.text("See All Plans", mid, base + 128, 12, F::Regular, Vec4::hex(0x008aff), 0, 1);
    return card.bottom() + 14;
}

float categoryTiles(Ink &p, float y) {
    if (!dismissOffer)
        y = searchOffer(p, y);
    static const std::string titles[] = {
        "NYE 2027", "Concerts",          "Charts",       "DJ Mixes", "Hits",     "Hip-Hop", "Country", "R&B",
        "Pop",      "Apple Music Radio", "Best of 2026", "Rock",     "Acoustic", "Jazz"};
    float w = (canvas.w - 52) / 2, h = w * .5625f;
    for (int i = 0; i < 14; i++) {
        Rect b{canvas.x + 20 + (w + 12) * (i % 2), y + (h + 12) * (i / 2), w, h};
        p.photo(cover(int(catalog.size()) + stationCount + i), b, 14);
        p.text(titles[i], b.x + 12, b.bottom() - 20, 14, F::Semibold, white, w - 22);
        action(b, [this, i] {
            if (i == 2) {
                openPage(PageKind::Charts, "Charts");
                return;
            }
            auto ids = all();
            std::rotate(ids.begin(), ids.begin() + i, ids.end());
            ids.resize(8);
            showList(titles[i], ids);
        });
    }
    return y + 7 * (h + 12);
}

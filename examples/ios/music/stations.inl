inline static const std::array<std::string, 13> stationNames = {
    "Music Club",          "Music 1",         "Music Hits",
    "Music Country",       "NPR News",        "Music Chill",
    "Holiday Hits",        "Classic Holiday", "Country Holiday",
    "Classical Christmas", "Rockin’ Holiday", "Sounds of Christmas",
    "BBC Radio 1"};
// Included inside Music. The station shelves share the same card metric and
// spacing as the iPhone's four-tab Home view.
float stations(Ink &p, int row, float y, bool live) {
    const auto &names = stationNames;
    const int order[] = {1, 2, 3, 0, 5, 4, 6, 12, 7, 8, 9, 10, 11};
    int first = live ? 0 : 6, count = live ? 6 : 7;
    bool directory = root() && tabs.value() == "radio";
    if (directory)
        disclosure(p, "Hear Nonstop Music", y, PageKind::Stations);
    else
        p.text(live ? "Live Radio Stations" : "Hear Nonstop Music", canvas.x + 20, y, 17, F::Semibold, p.ink,
               canvas.w - 40);
    auto &s = page.shelves[row];
    float width = std::min(182.f, std::round((canvas.w - 40) * .4f));
    s.pitch = width + 12;
    s.frame = {canvas.x, y + 21, canvas.w, width + 38};
    s.limit = std::max(0.f, s.pitch * count - 12 - (canvas.w - 40));
    s.x = clampf(s.x, 0, s.limit);
    for (int i = 0; i < count; i++) {
        int id = order[first + i];
        Rect b{canvas.x + 20 + i * s.pitch - s.x, s.frame.y, width, width};
        if (b.right() < canvas.x || b.x > canvas.right())
            continue;
        p.photo(cover(int(catalog.size()) + id), b, 7);
        if (live && id != 4) {
            p.out.backdropRects.push_back(
                makeRectCmd(p.c, b, 7, {}, alpha(black, .065f), .5f, {}, 0, 0, p.bounds));
            p.icon("apple.logo", b.x + 4, b.bottom() + 14, 9, p.ink, F::Semibold);
        }
        p.text(names[id], b.x + (live && id != 4 ? 9 : 0), b.bottom() + 14, 12, F::Regular, p.ink,
               width - 10);
        if (id == 1) {
            p.box({b.x + 58, b.bottom() + 9, 9, 9}, p.sub, 1.5f);
            p.text("E", b.x + 62.5f, b.bottom() + 13.5f, 6, F::Semibold, p.paper, 0, 1);
        }
        if (!directory)
            p.text(live ? "Apple Music" : "Radio Station", b.x, b.bottom() + 28, 12, F::Regular,
                   p.c.darkMode ? Vec4::hex(0x99999d) : Vec4::hex(0x8e8e93), width);
        action({b.x, b.y, b.w, b.h + 38}, [this, id] {
            auto ids = all();
            std::rotate(ids.begin(), ids.begin() + id, ids.end());
            ids.resize(6);
            showList(names[id], ids);
        });
    }
    return s.frame.y + width + (live ? 54 : 78);
}

float home(Ink &p, float y) {
    y = stations(p, 0, y, false);
    y = stations(p, 1, y, true);
    float width = canvas.w - 40, mid = canvas.center().x;
    Rect card{canvas.x + 20, y, width, width * 1.25f};
    p.photo(offer, card, 26);
    float font = std::min(24.f, (width - 28) / 12.1f);
    p.text("Students get one month", mid, y + 33, font, F::Bold, white, width - 24, 1);
    p.text("of Apple Music free.", mid, y + 64, font, F::Bold, white, 0, 1);
    float icon = std::min(width * .49f, 196.f);
    Rect face{mid - icon / 2, card.center().y - icon / 2, icon, icon};
    p.box(face, Vec4::hex(0x19191b), icon * .28f, 15);
    p.photo(note, {mid - icon * .35f, face.y + icon * .12f, icon * .70f, icon * .76f}, 0);
    p.text("Try It Free", mid, card.bottom() - 46, 14, F::Semibold, white, 0, 1);
    p.text("Enjoy ad-free music on all your devices.", mid, card.bottom() - 28, 12, F::Regular, dim,
           width - 24, 1);
    card.y = card.bottom() + 18;
    p.photo(offer, card, 26);
    p.box(card, Vec4::hex(0x173477, .35f), 26);
    p.text("Music for the whole family.", mid, card.y + 35, font, F::Bold, white, width - 16, 1);
    p.text("One month free.", mid, card.y + 66, font, F::Bold, white, width - 16, 1);
    for (int i = -6; i <= 6; i++) {
        float height = icon * (.12f + .35f * (1 - std::abs(i) / 6.f) + .08f * std::sin(i * 2.8f));
        float x = mid + i * icon * .1f;
        p.box({x - icon * .04f, card.center().y - height, icon * .08f, height},
              alpha(white, 1 - .1f * std::abs(i)), icon * .04f, 6);
        if (std::abs(i) < 4)
            p.box({x - icon * .04f, card.center().y - height - icon * .10f, icon * .08f, icon * .08f}, white,
                  icon * .04f);
    }
    p.text("music", mid, card.center().y + 25, 22, F::Bold, white, 0, 1);
    p.text("Try It Free", mid, card.bottom() - 46, 14, F::Semibold, white, 0, 1);
    p.text("Share music with up to five other people.", mid, card.bottom() - 28, 12, F::Regular, dim,
           width - 24, 1);
    return card.bottom() + 4;
}

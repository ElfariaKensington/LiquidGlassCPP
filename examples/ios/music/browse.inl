// Included inside Music. Geometry is shared by drawing and gesture hit testing.
std::vector<int> all() const { return {1, 2, 0, 5, 3, 6, 4, 13, 7, 9, 10, 11, 12, 8, 14, 15}; }

void action(Rect b, std::function<void()> tap) {
    if (b.bottom() > 0 && b.y < canvas.h && b.x < canvas.right() && b.right() > canvas.x)
        hits.push_back({b, std::move(tap)});
}

void heading(Ink &p, const std::string &title, float y, const std::vector<int> &ids = {}) {
    float x = canvas.x + 20;
    p.text(title, x, y, 23, F::Bold, p.ink, canvas.w - 65);
    if (!ids.empty()) {
        float w = p.renderer.measureTextWidth(title, 23, F::Bold);
        p.icon("chevron.right", std::min(canvas.right() - 28, x + w + 13), y + 1, 16, p.sub, F::Bold);
        action({x, y - 20, w + 34, 40}, [this, title, ids] { showList(title, ids); });
    }
}

void tile(Ink &p, int id, Rect b) {
    const auto &a = catalog[id];
    p.photo(cover(id), b, 8);
    p.text(a.title, b.x, b.bottom() + 15, 14, F::Regular, p.ink, b.w);
    p.text(a.artist, b.x, b.bottom() + 32, 14, F::Regular, p.sub, b.w);
    action({b.x, b.y, b.w, b.h + 40}, [this, id] { showAlbum(id); });
}

float shelf(Ink &p, int row, float y, const std::string &name, std::vector<int> ids, bool featured = false) {
    heading(p, name, y, ids);
    y += 25;
    auto &s = page.shelves[row];
    float size = std::min(featured ? 287.f : 174.f, (canvas.w - 40) * (featured ? .814f : .425f));
    float pitch = size + 12;
    s.frame = {canvas.x, y, canvas.w, size + (featured ? 0 : 40.f)};
    s.pitch = pitch;
    s.limit = std::max(0.f, pitch * ids.size() - 12 - (canvas.w - 40));
    s.x = clampf(s.x, 0, s.limit);
    for (int i = 0; i < int(ids.size()); i++) {
        int id = ids[i];
        auto &a = catalog[id];
        Rect b{canvas.x + 20 + i * pitch - s.x, y, size, size};
        if (b.right() < canvas.x || b.x > canvas.right())
            continue;
        if (!featured) {
            tile(p, id, b);
            continue;
        }
        p.photo(cover(id), b, 13);
        p.photo(gradient, b, 13);
        float x = b.x + 15, base = b.bottom() - 18;
        p.text(a.title, x, base - 21, 18, F::Semibold, white, size - 65);
        p.text(a.artist, x, base, 15, F::Regular, alpha(white, .86f), size - 65);
        action(b, [this, id] { showAlbum(id); });
        Rect play{b.right() - 46, b.bottom() - 48, 34, 34};
        p.box(play, alpha(white, .26f), 17);
        bool live = playing && current.album == id;
        p.icon(live ? "pause.fill" : "play.fill", play.center().x + (live ? 0 : 1), play.center().y, 14,
               white, F::Semibold);
        action(play.inset(-5), [this, id] {
            if (id == current.album)
                toggle();
            else
                choose({id, 0});
        });
    }
    return s.frame.bottom() + 38;
}

float grid(Ink &p, float y, const std::vector<int> &ids) {
    int cols = std::clamp(int((canvas.w - 24) / 155), 2, 5);
    float size = (canvas.w - 40 - (cols - 1) * 14) / cols, pitch = size + 58;
    for (int i = 0; i < int(ids.size()); i++) {
        Rect b{canvas.x + 20 + i % cols * (size + 14), y + i / cols * pitch, size, size};
        if (b.bottom() + 40 > 0 && b.y < canvas.h)
            tile(p, ids[i], b);
    }
    return y + ((ids.size() + cols - 1) / cols) * pitch;
}

void separator(Ink &p, float x, float y) { p.box({x, y, canvas.right() - 20 - x, .5f}, alpha(p.ink, .18f)); }

float trackRow(Ink &p, float y, Track t, bool numbered = false) {
    const auto &a = catalog[t.album];
    const auto &track = a.songs[t.index];
    bool active = t.album == current.album && t.index == current.index;
    float h = numbered ? 52 : 64, cy = y + h / 2, x = canvas.x + 20;
    if (numbered) {
        if (active && playing)
            p.icon("waveform", x + 10, cy, 15, red);
        else
            p.text(std::to_string(t.index + 1), x + 10, cy, 15, F::Regular, p.sub, 0, 1);
        x += 32;
    } else {
        p.photo(cover(t.album), {x, y + 7, 50, 50}, 6);
        x += 62;
        p.text(a.artist, x, cy + 10, 14, F::Regular, p.sub, canvas.right() - x - 62);
    }
    p.text(track.title, x, cy - (numbered ? 0 : 10), 17, F::Regular, active ? red : p.ink,
           canvas.right() - x - 62);
    p.icon("ellipsis", canvas.right() - 31, cy, 17, p.ink);
    separator(p, x, y + h);
    action({canvas.x + 16, y, canvas.w - 66, h}, [this, t, active] {
        if (active)
            toggle();
        else
            choose(t);
    });
    action({canvas.right() - 50, y, 44, h}, [this, t, numbered] {
        if (numbered) {
            choose(t);
            openPlayer(true);
        } else
            showAlbum(t.album);
    });
    return y + h;
}

#include "details.inl"
#include "stations.inl"

#include "newpages.inl"

float categories(Ink &p, float y) {
    std::string query = lower(search.value());
    if (!query.empty()) {
        std::vector<int> matches;
        std::vector<Track> songs;
        for (int id : all()) {
            const auto &a = catalog[id];
            if (lower(a.title + " " + a.artist).find(query) != std::string::npos)
                matches.push_back(id);
            for (int n = 0; n < int(a.songs.size()); n++)
                if (lower(a.songs[n].title).find(query) != std::string::npos)
                    songs.push_back({id, n});
        }
        if (matches.empty() && songs.empty()) {
            p.icon("magnifyingglass", canvas.center().x, y + 80, 42, p.sub);
            p.text("No Results", canvas.center().x, y + 129, 22, F::Bold, p.ink, 0, 1);
        }
        if (!matches.empty()) {
            heading(p, "Albums", y);
            y = grid(p, y + 26, matches) + 20;
        }
        if (!songs.empty()) {
            heading(p, "Songs", y);
            y += 22;
            for (auto t : songs)
                y = trackRow(p, y, t);
        }
        return y;
    }
    return categoryTiles(p, y);
}
float albumPage(Ink &p, float y) {
    int id = page.album;
    const auto &a = catalog[id];
    float size = std::min({canvas.w * .695f, canvas.h * .39f, 360.f}), mid = canvas.center().x;
    float rest = passage == Passage::Push ? 1 - pageReveal : 0;
    Rect b{mid - size / 2, y + rest * 20, size, size};
    auto &bg = backgrounds[id];
    if (!bg)
        bg = wash(cover(id));
    Rect surface = canvas.inset(rest * 16, rest * 36);
    p.box(surface, Vec4::hex(0x1e1e1e), rest * 50);
    if (bg)
        p.photo(bg, surface, rest * 50, .2f);
    p.box(b, alpha(black, .4f), 11, 18);
    p.photo(cover(id), b, 11, clampf((.88f - rest) / .82f, 0, 1));
    y = b.bottom();
    p.text(a.title, mid, y + 33, 19, F::Bold, white, canvas.w - 40, 1);
    p.text(a.artist, mid, y + 59, 17, F::Regular, white, canvas.w - 40, 1);
    p.text(a.genre + " · " + a.year + " ·  ∿ Lossless", mid, y + 81, 11, F::Semibold, dim, canvas.w - 32, 1);
    float w = std::min(160.f, canvas.w - 164);
    Rect play{mid - w / 2, y + 100, w, 48};
    p.box(play, white, 24);
    p.icon("play.fill", mid - 17, y + 124, 13, black, F::Semibold);
    p.text("Play", mid + 10, y + 124, 14, F::Semibold, black, 0, 1);
    action(play, [this, id] { choose({id, 0}); });
    for (int i = 0; i < 2; i++) {
        float x = mid + (i ? 1 : -1) * (w / 2 + 38);
        Rect circle{x - 24, y + 100, 48, 48};
        p.box(circle, alpha(white, .10f), 24);
        p.icon(i ? "plus" : "shuffle", x, y + 124, 15, white, F::Medium);
        if (!i)
            action(circle, [this, id] { choose({id, int(catalog[id].songs.size() / 2)}); });
    }
    separator(p, canvas.x + 20, y + 171);
    offerBanner(p, y + 182, true);
    y += 246;
    for (int n = 0; n < int(a.songs.size()); n++) {
        bool active = current.album == id && current.index == n;
        float x = canvas.x + 20;
        if (active)
            p.box({canvas.x, y, canvas.w, 49}, alpha(white, .095f));
        else
            separator(p, x + 28, y + 49);
        if (active)
            p.box({x - 11, y + 22, 5, 5}, dim, 2.5f);
        p.text(std::to_string(n + 1), x + 9, y + 24, 12, F::Regular, dim, 0, 1);
        p.text(a.songs[n].title, x + 28, y + 24, 13, F::Regular, white, canvas.w - 108);
        p.icon("ellipsis", canvas.right() - 32, y + 24, 12, dim, F::Semibold);
        action({x, y, canvas.w - 78, 49}, [this, id, n, active] {
            if (active && !live)
                toggle();
            else
                choose({id, n});
        });
        action({canvas.right() - 54, y, 44, 49}, [this, id, y] {
            showPopup(Sheet::Album, {canvas.right() - 27, y + (y > canvas.h * .55f ? 44.f : 6.f)}, id);
        });
        y += 49;
    }
    int total = 0;
    for (auto &t : a.songs)
        total += t.seconds;
    p.text(a.year, canvas.x + 20, y + 22, 12, F::Regular, dim);
    p.text(std::to_string(a.songs.size()) + " songs, " + std::to_string(total / 60) + " minutes",
           canvas.x + 20, y + 39, 12, F::Regular, dim);
    separator(p, canvas.x + 20, y + 84);
    p.text("Buy on iTunes Store", canvas.x + 20, y + 110, 14, F::Regular, white);
    p.box({canvas.x, y + 143, canvas.w, canvas.h}, alpha(black, .34f));
    p.text("More to Explore", canvas.x + 20, y + 180, 17, F::Semibold, white);
    return grid(p, y + 202, {0, 1, 4, 3, 7});
}

void drawPage(Ink &p) {
    hits.clear();
    heldAlbum = -1;
    const bool homeVisible = root() && tabs.value() == "home";
    p.box({0, 0, p.c.vpW, p.c.vpH}, p.paper);
    bool isRadio = root() && tabs.value() == "radio";
    bool albumVisible = page.album >= 0;
    float bar = top + (root() ? 60 : 50);
    if (searching())
        bar = search.frame.bottom();
    if (albumVisible || isRadio || homeVisible || page.kind == PageKind::Artist)
        bar = 0;
    if (searching() && searchTarget)
        bar = search.layout().scopes.bottom();
    lg::detail::PaintRange reveal(p.out);
    p.bounds = clip({canvas.x, bar, canvas.w, canvas.h - bar});
    float y = bar + 19 - page.offset;
    std::string title = root() ? tabs.selectedTab()->title : page.title;
    if (albumVisible)
        y = albumPage(p, top + 74 - page.offset);
    else if (page.kind == PageKind::Stations || page.kind == PageKind::Episodes ||
             page.kind == PageKind::Genres)
        y = stationDirectory(p, bar - 2 - page.offset);
    else if (page.kind == PageKind::Charts || page.kind == PageKind::Ranking ||
             page.kind == PageKind::Cities || page.kind == PageKind::Daily)
        y = chartsPage(p, bar + 6 - page.offset);
    else if (page.kind == PageKind::Artist)
        y = artistPage(p, top - page.offset);
    else if (libraryDetail())
        y = emptyCollection(p, top + 80 - page.offset);
    else if (!root()) {
        if (page.title == "Songs") {
            for (int id : page.albums)
                for (int n = 0; n < int(catalog[id].songs.size()); n++)
                    y = trackRow(p, y, {id, n});
        } else
            y = grid(p, y, page.albums);
    } else if (tabs.value() == "home")
        y = home(p, top + 79 - page.offset);
    else if (isRadio)
        y = radio(p, top - page.offset);
    else if (tabs.value() == "library")
        y = library(p, y);
    else
        y = searchTarget ? matchingRows(p, bar - page.offset) : categories(p, y - 2);
    float opacity = albumVisible && passage == Passage::Push ? pageReveal : 1.f;
    if (searching())
        opacity = searchTarget ? searchLift : clampf(1 - searchLift / .30f, 0, 1);
    reveal.apply(p.out, opacity, {});
    limit = std::max(0.f, y + page.offset - bottom + 145);
    p.bounds = {};
    if (page.offset > 0) {
        float header = bar == 0 ? top + 8 : 28;
        ios::ScrollEdgeEffect{.edge = ios::Edge::Top,
                              .fadeLength = header,
                              .blur = .8f,
                              .tint = alpha(p.paper, bar == 0 ? .22f : .78f)}
            .draw(p.c, p.out, {canvas.x, bar, canvas.w, header});
    }
    if (root() && !isRadio) {
        float scale = searching()   ? clampf(1 - page.offset / 48, 0, 1) * (1 - searchLift)
                      : homeVisible ? clampf(1 - page.offset / 55, 0, 1)
                                    : 1;
        p.text(title, rightToLeft ? canvas.right() - 20 : canvas.x + 20, top + 22 - (1 - scale) * 30, 34,
               F::Bold, alpha(p.ink, scale), canvas.w - 82, rightToLeft ? 2 : 0);
        if (homeVisible && scale > .01f) {
            lg::detail::PaintRange profile(p.out);
            float x = rightToLeft ? canvas.x + 38 : canvas.right() - 38;
            p.box({x - 22, top, 44, 44}, p.paper, 22, 1.5f);
            p.photo(avatar, {x - 19, top + 3, 38, 38}, 19);
            p.text("AM", x, top + 22, 17, F::Semibold, white, 0, 1);
            profile.apply(p.out, scale, {});
        }
    } else if (!root() && !darkPage() && page.kind != PageKind::Charts && !libraryDetail())
        p.text(title, canvas.center().x, top + 22, 17, F::Semibold, p.ink, canvas.w - 136, 1);
}

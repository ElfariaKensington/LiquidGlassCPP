// Directories, ranked rows and the artist detail share the same shelf and
// retained navigation controls as Home. Only the catalog is local.
inline static const std::array<std::string, 6> episodeTitles = {
    "Best of 2026",           "Episode 758",
    "Country Stories",        "A Guide to Justin Timberlake",
    "Classics in the Making", "Stop Stealing from Tinashe"};
inline static const std::array<std::string, 6> episodeSeries = {
    "RAP LIFE RADIO",   "SOULECTION",    "THE KELLEIGH BANNEN SHOW",
    "ESSENTIALS RADIO", "SYNCHRO RADIO", "FIVE ON IT FRIDAYS"};
inline static const std::array<std::string, 6> episodeSubjects = {
    "A year in hip-hop", "The year in review",     "A trip through Nashville",
    "A pop rewind",      "New sounds to discover", "Vince Staples on air"};
inline static const std::array<std::string, 7> genreTitles = {
    "Pop", "Hip-Hop", "Acoustic", "Classic Rock", "Alternative", "Dance", "Sleep"};
inline static const std::array<int, 7> genreColors = {0xe74074, 0x4d7ede, 0xbcb500, 0xdb5926,
                                                      0xc2a800, 0x00b46a, 0x364683};
inline static const std::array<std::string, 8> charts = {
    "New York City", "Los Angeles", "Atlanta", "Nashville", "Global", "USA", "UK", "Canada"};
Image &episodeArt(int i) { return cover(int(catalog.size()) + stationCount + 16 + i); }
Image &chartArt(int i) { return cover(int(catalog.size()) + stationCount + 22 + i); }
void disclosure(Ink &p, std::string title, float y, PageKind kind) {
    float x = canvas.x + 20;
    p.text(title, x, y, 17, F::Semibold, p.ink, canvas.w - 60);
    float width = p.renderer.measureTextWidth(title, 17, F::Semibold);
    p.icon("chevron.right", std::min(canvas.right() - 22, x + width + 10), y, 12, p.sub, F::Bold);
    action({x, y - 18, width + 25, 36}, [this, title, kind] { openPage(kind, title); });
}
void genreArt(Ink &p, Rect b, int id) {
    p.box(b, Vec4::hex(genreColors[id]), 6);
    p.photo(gradient, b, 6, .52f);
    p.icon("apple.logo", b.right() - b.w * .19f, b.y + b.w * .065f, b.w * .042f, white);
    p.text("music", b.right() - b.w * .035f, b.y + b.w * .065f, b.w * .047f, F::Bold, white, 0, 2);
    p.text(genreTitles[id], b.x + b.w * .05f, b.bottom() - b.w * .12f, b.w * .115f, F::Semibold, white,
           b.w * .93f);
}
void directoryRow(Ink &p, Rect b, int i, PageKind kind) {
    bool episode = kind == PageKind::Episodes, genre = kind == PageKind::Genres;
    float x = b.x + 100, cy = b.center().y, w = b.w - 138;
    Rect art{b.x, b.y + 7, 88, 88};
    if (episode) {
        p.photo(episodeArt(i), art, 6);
        p.text(episodeSeries[i], x, cy - 23, 11, F::Semibold, p.sub, w);
        p.text(episodeTitles[i], x, cy - 5, 12, F::Regular, p.ink, w);
        p.text(episodeSubjects[i], x, cy + 12, 12, F::Regular, p.sub, w);
    } else if (genre) {
        genreArt(p, art, i);
        p.text(genreTitles[i] + " Station", x, cy - 8, 12, F::Regular, p.ink, w);
        p.text("Apple Music " + genreTitles[i], x, cy + 8, 12, F::Regular, p.sub, w);
    } else {
        p.photo(cover(int(catalog.size()) + 6 + i), art, 5);
        p.text(stationNames[6 + i], x, cy, 12, F::Regular, p.ink, w);
    }
    float end = b.right() - 22;
    p.icon("ellipsis", end, cy, 12, p.sub);
    p.box({b.x + 114, b.bottom(), b.w - 114, .5f}, alpha(p.ink, .14f));
    action(b, [this, i] {
        choose({i, 0});
        live = true;
        openPlayer(true);
    });
    action({end - 20, cy - 22, 42, 44}, [this, end, cy, i, episode] {
        showPopup(episode ? Sheet::Episode : Sheet::Station,
                  {end + 12, cy + (cy > canvas.h * .55f ? 14.f : -14.f)}, i);
    });
}
float stationDirectory(Ink &p, float y) {
    int count = page.kind == PageKind::Episodes ? 6 : 7;
    for (int i = 0; i < count; i++, y += 102)
        directoryRow(p, {canvas.x + 20, y, canvas.w - 40, 102}, i, page.kind);
    return y;
}
float lowerRadio(Ink &p, float y) {
    disclosure(p, "Subscribe to Play Episodes", y, PageKind::Episodes);
    auto &ep = page.shelves[2];
    float w = std::min(386.f, (canvas.w - 40) * .835f);
    ep.pitch = w + 12;
    ep.frame = {canvas.x, y + 14, canvas.w, 306};
    ep.limit = std::max(0.f, ep.pitch * 2 - canvas.w + 28);
    for (int i = 0; i < 6; ++i)
        directoryRow(p, {canvas.x + 20 + (i / 3) * ep.pitch - ep.x, y + 14 + (i % 3) * 102, w, 102}, i,
                     PageKind::Episodes);
    y += 361;
    disclosure(p, "Stations by Genre", y, PageKind::Genres);
    auto &g = page.shelves[3];
    w = std::min(182.f, std::round((canvas.w - 40) * .4f));
    g.pitch = w + 12;
    g.limit = std::max(0.f, g.pitch * 7 - canvas.w + 28);
    g.frame = {canvas.x, y + 21, canvas.w, w + 38};
    for (int i = 0; i < 7; i++) {
        Rect b{canvas.x + 20 + i * g.pitch - g.x, y + 21, w, w};
        if (b.right() < canvas.x || b.x > canvas.right())
            continue;
        genreArt(p, b, i);
        p.text(genreTitles[i] + " Station", b.x, b.bottom() + 14, 12, F::Regular, p.ink, w);
        p.text("Apple Music " + genreTitles[i], b.x, b.bottom() + 28, 12, F::Regular, p.sub, w);
        action(b, [this, i] {
            choose({i, 1});
            live = true;
            openPlayer(true);
        });
    }
    return y + 21 + w + 38;
}
void songEntry(Ink &p, Rect b, int id, int n, int rank = 0) {
    float cy = b.center().y, end = b.right() - 22;
    p.photo(cover(id), {b.x, cy - 20.5f, 41, 41}, 5);
    float x = b.x + 53;
    if (rank) {
        p.text(std::to_string(rank), x + 12, cy, 14, F::Semibold, p.ink, 0, 1);
        x += 32;
    }
    auto &a = catalog[id];
    p.text(a.songs[n].title, x, cy - 7, 12, F::Regular, p.ink, end - x - 20);
    p.text(rank ? a.artist : a.title + " · " + a.year, x, cy + 8, 12, F::Regular, p.sub, end - x - 20);
    p.icon("ellipsis", end, cy, 12, p.sub);
    p.box({b.x + 53, b.bottom(), b.w - 53, .5f}, alpha(p.ink, .135f));
    action(b, [this, id, n] { choose({id, n}); });
    action({end - 22, cy - 22, 44, 44}, [this, id, end, cy] {
        showPopup(Sheet::Chart, {end + 12, cy + (cy > canvas.h * .55f ? 14.f : -14.f)}, id);
    });
}
float chartsPage(Ink &p, float y) {
    const auto order = all();
    bool main = page.kind == PageKind::Charts;
    if (main) {
        p.text("Charts", canvas.x + 20, y + 23, 30, F::Bold, p.ink);
        y += 73;
        disclosure(p, "Top Songs", y, PageKind::Ranking);
        auto &s = page.shelves[0];
        float width = std::min(400.f, (canvas.w - 40) * .835f);
        s.pitch = width + 12;
        s.limit = std::max(0.f, s.pitch * 3 - canvas.w + 28);
        s.frame = {canvas.x, y + 18, canvas.w, 147};
        for (int i = 0; i < 9; ++i)
            songEntry(p, {canvas.x + 20 + (i / 3) * s.pitch - s.x, y + 18 + (i % 3) * 49, width, 49},
                      order[i], 1, i + 1);
        y += 207;
    }
    if (page.kind == PageKind::Ranking) {
        for (int i = 0; i < int(order.size()); ++i, y += 49)
            songEntry(p, {canvas.x + 20, y, canvas.w - 40, 49}, order[i], 1, i + 1);
        return y;
    }
    for (int row = 0; row < 2; row++) {
        auto kind = row ? PageKind::Daily : PageKind::Cities;
        if (!main && page.kind != kind)
            continue;
        auto &s = page.shelves[row + 1];
        if (main)
            disclosure(p, row ? "Daily Top 100" : "City Charts", y, kind);
        float w = main ? std::min(182.f, std::round((canvas.w - 40) * .4f)) : (canvas.w - 52) / 2;
        s.pitch = w + 12;
        s.limit = main ? std::max(0.f, 4 * s.pitch - canvas.w + 28) : 0;
        if (main)
            s.frame = {canvas.x, y + 21, canvas.w, w + 38};
        for (int i = 0; i < 4; i++) {
            Rect b{canvas.x + 20 + (main ? i : i % 2) * s.pitch - s.x, y + (main ? 21 : (i / 2) * (w + 48)),
                   w, w};
            if (b.right() < canvas.x || b.x > canvas.right())
                continue;
            auto title = std::string(row ? "Top 100: " : "Top 25: ") + charts[i + 4 * row];
            p.photo(chartArt(i + 4 * row), b, 7);
            p.text(title, b.x, b.bottom() + 14, 12, F::Regular, p.ink, w);
            p.text("Apple Music", b.x, b.bottom() + 28, 12, F::Regular, p.sub, w);
            action(b, [this, title] { openPage(PageKind::Ranking, title); });
        }
        y += main ? w + 99 : 2 * (w + 48);
    }
    return y;
}
float artistPage(Ink &p, float y) {
    int id = page.artist;
    const auto &a = catalog[id];
    auto &bg = backgrounds[id];
    if (!bg)
        bg = wash(cover(id));
    p.photo(bg, canvas, 0);
    p.box(canvas, alpha(black, .34f));
    float center = canvas.center().x;
    p.text(a.artist, center, y + 130, 30, F::Bold, white, canvas.w - 36, 1);
    y += 194;
    for (int i = -1; i <= 1; i++) {
        float x = center + 76 * i, d = i ? 38 : 66;
        Rect b{x - d / 2, y - d / 2, d, d};
        p.box(b, i ? alpha(white, .13f) : white, d / 2);
        p.icon(i == 0  ? "play.fill"
               : i < 0 ? "info"
                       : "star",
               x, y, i ? 17 : 26, i ? dim : Vec4::hex(0x4d3c55));
        if (i == 0)
            action(b, [this, id] { choose({id, 0}); });
    }
    y += 57;
    heldAlbum = id;
    heldArt = {canvas.x + 20, y, canvas.w - 40, 120};
    p.box(heldArt, alpha(white, .13f), 24);
    p.photo(cover(id), {heldArt.x + 12, y + 12, 96, 96}, 10);
    float x = heldArt.x + 120;
    p.text(a.year, x, y + 44, 12, F::Regular, dim);
    p.text(a.title, x, y + 60, 12, F::Semibold, white, heldArt.w - 132);
    p.text(std::to_string(a.songs.size()) + " songs", x, y + 76, 12, F::Regular, dim);
    action(heldArt, [this, id] { showAlbum(id); });
    y += 151;
    disclosure(p, "Top Songs", y, PageKind::Ranking);
    y += 18;
    for (int i = 0; i < std::min(5, int(a.songs.size())); ++i, y += 49)
        songEntry(p, {canvas.x + 20, y, canvas.w - 40, 49}, id, i);
    std::vector<int> albums;
    for (int i : all())
        if (catalog[i].artist == a.artist)
            albums.push_back(i);
    return shelf(p, 1, y + 39, "Albums", albums);
}
float matchingRows(Ink &p, float y) {
    std::string query = lower(search.value());
    auto mid = canvas.center().x;
    if (query.empty() || search.scopes.value() == 1) {
        float base = canvas.h * .457f;
        p.icon("magnifyingglass", mid, base, 39, Vec4::hex(0x8e8e93));
        p.text(query.empty() ? "No Recent Searches" : "No Results", mid, base + 50, 19, F::Bold, p.ink,
               canvas.w - 32, 1);
        if (query.empty()) {
            p.text("Your recent searches will", mid, base + 72, 12, F::Regular, p.sub, 0, 1);
            p.text("appear here", mid, base + 88, 12, F::Regular, p.sub, 0, 1);
        }
        return base + 100;
    }
    std::vector<std::string> hints = {query};
    if (query == "jazz")
        hints = {"jazz", "jazz blues", "jazz house"};
    struct Match {
        int index;
        std::string title, subtitle;
        int track;
    };
    std::vector<Match> matches;
    for (int i : all()) {
        const auto &a = catalog[i];
        if (lower(a.artist).find(query) != std::string::npos) {
            matches.push_back({i, a.artist, "Artist", -2});
            if (hints.size() < 3 && lower(a.artist) != query)
                hints.push_back(lower(a.artist));
        }
        if (lower(a.title + " " + a.artist + " " + a.genre).find(query) != std::string::npos)
            matches.push_back({i, a.title, "Album · " + a.artist, -1});
        for (int j = 0; j < int(a.songs.size()); ++j)
            if (lower(a.songs[j].title).find(query) != std::string::npos)
                matches.push_back({i, a.songs[j].title, "Song · " + a.artist, j});
    }
    float x = canvas.x + 20;
    for (const auto &hint : hints) {
        p.icon("magnifyingglass", x + 8, y + 24, 13, p.ink, F::Regular);
        p.text(hint, x + 21, y + 24, 14, F::Regular, p.ink, canvas.w - 65);
        separator(p, x + 21, y + 49);
        action({x, y, canvas.w - 40, 49}, [this, hint] {
            search.setValue(hint);
            invalidate(search);
            invalidate(feed);
        });
        y += 49;
    }
    if (query == "jazz") {
        p.photo(cover(int(catalog.size()) + stationCount + 13), {x, y + 10, 56, 56}, 5);
        p.text("Apple Music Jazz", x + 68, y + 30, 12, F::Regular, p.ink);
        p.text("Category", x + 68, y + 46, 12, F::Regular, p.sub);
        p.icon("chevron.right", canvas.right() - 24, y + 38, 11, p.sub);
        separator(p, x + 68, y + 76);
        return y + 76;
    }
    if (matches.empty())
        p.text("No Results", mid, y + 76, 19, F::Bold, p.ink, canvas.w - 40, 1);
    for (const auto &item : matches) {
        p.photo(cover(item.index), {x, y + 10, 56, 56}, item.track == -2 ? 28 : 5);
        p.text(item.title, x + 68, y + 30, 12, F::Regular, p.ink, canvas.w - 143);
        p.text(item.subtitle, x + 68, y + 46, 12, F::Regular, p.sub, canvas.w - 143);
        p.icon(item.track >= 0 ? "ellipsis" : "chevron.right", canvas.right() - 24, y + 38, 11, p.sub);
        separator(p, x + 68, y + 76);
        action({x, y, canvas.w - 40, 76}, [this, item] {
            if (item.track == -2)
                showArtist(item.index);
            else if (item.track == -1)
                showAlbum(item.index);
            else
                choose({item.index, item.track});
        });
        y += 76;
    }
    return y;
}

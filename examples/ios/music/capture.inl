int capture(const fs::path &dir, int record = 0, bool verifyOnly = false) {
    fs::create_directories(dir);
    for (int i = 0; i < 500 && images.stats().pending; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (images.stats().loads != paths.size()) {
        std::fprintf(stderr, "Check bundled artwork in %s\n", paths.front().parent_path().string().c_str());
        return 10;
    }
    window.macOSNativeWindowButtons = false;
    return runHeadlessSession(*this, 2, [&](Renderer &r) {
        DrawList out;
        auto settle = [&](int limit = 160) {
            for (int i = 0; i < limit && frameDelay() == 0; i++) {
                tick(1.f / 60);
                buildDrawList(out, r);
            }
        };
        auto resize = [&](int w, int h, Insets insets = {}, bool rtl = false) {
            r.resize(w * 2, h * 2, 2);
            onSafeAreaChanged(insets, rtl);
            setViewport(w, h);
            settle();
        };
        auto snap = [&](std::string name) {
            settle();
            if (!r.captureNextFrameToPNG((dir / (name + ".png")).string()))
                throw std::runtime_error(name);
            r.render(out);
            std::printf("%s  %.2f ms  %llu builds  %llu reuses\n", name.c_str(), stats().lastBuildMs,
                        (unsigned long long)stats().componentBuilds,
                        (unsigned long long)stats().componentReuses);
        };
        auto point = [&](InputEvent::Type type, Vec2 pos) {
            InputEvent e = InputEvent::signal(type);
            e.x = pos.x;
            e.y = pos.y;
            onInput(e);
        };
        auto tap = [&](Vec2 pos) {
            point(InputEvent::MouseDown, pos);
            point(InputEvent::MouseUp, pos);
            point(InputEvent::PointerLeave, {-1, -1});
            settle();
        };
        auto tab = [&](std::string name) {
            tap(tabs.layout().find(name)->frame.center());
            if (tabs.value() != name)
                throw std::runtime_error("Tab " + name);
            snap(name);
        };
        resize(402, 874, {62, 0, 34, 0});
        onInterfaceStyleChanged(false);
        if (record) {
            settle();
            int frame = 0;
            auto frames = [&](int count) {
                for (int i = 0; i < count; ++i) {
                    tick(1.f / 30);
                    buildDrawList(out, r);
                    auto geometry = tabs.layout();
                    auto disjoint = [](Rect a, Rect b) {
                        return a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y;
                    };
                    if (!disjoint(geometry.track, geometry.accessory) ||
                        !disjoint(geometry.find("search")->frame, geometry.accessory))
                        throw std::runtime_error("Accessory overlap at frame " + std::to_string(frame));
                    if (!(progress >= 0 && progress <= 1 && pageReveal >= 0 && pageReveal <= 1 &&
                          queueTransition >= 0 && queueTransition <= 1 && searchLift >= 0 && searchLift <= 1))
                        throw std::runtime_error("Transition progress at frame " + std::to_string(frame));
                    if (searching() && search.showsScopeBar) {
                        auto slots = search.layout();
                        if (slots.cancel.right() > canvas.right() || slots.cancel.x < canvas.x ||
                            slots.scopes.w != canvas.w - 40)
                            throw std::runtime_error("Search geometry at frame " + std::to_string(frame));
                    }
                    if (verifyOnly) {
                        ++frame;
                        continue;
                    }
                    char name[32];
                    std::snprintf(name, sizeof(name), "frame-%04d.png", frame++);
                    if (!r.captureNextFrameToPNG((dir / name).string()))
                        throw std::runtime_error(name);
                    r.render(out);
                }
            };
            auto touch = [&](Vec2 pos) {
                point(InputEvent::MouseDown, pos);
                frames(4);
                point(InputEvent::MouseUp, pos);
                point(InputEvent::PointerLeave, {-1, -1});
                frames(19);
            };
#include "stress.inl"

#include "drag.inl"
            frames(15);
            for (int dir : {1, -1}) {
                for (int i = 1; i <= 24; i++) {
                    scrollBy(dir * 14.f * std::sin((i - .5f) * 3.14159f / 24));
                    frames(1);
                }
                frames(15);
            }
            touch(tabs.layout().find("radio")->frame.center());
            touch(tabs.layout().find("search")->frame.center());
            touch(tabs.layout().accessory.center());
            if (!expanded || !live)
                return 61;
            touch({315, top + (bottom - top) * .928f});
            if (!queue)
                return 62;
            touch({315, top + (bottom - top) * .928f});
            touch({353, 500});
            if (!playerMenu)
                return 63;
            touch({55, 420});
            touch({201, top + 7});
            if (expanded)
                return 64;
            touch({102, 705});
            if (page.kind != PageKind::Charts)
                return 65;
            touch({300, 234});
            touch({172, 366});
            if (page.kind != PageKind::Artist)
                return 66;
            Vec2 feature = heldArt.center();
            point(InputEvent::MouseDown, feature);
            frames(30);
            point(InputEvent::MouseUp, feature);
            frames(9);
            if (sheet != Sheet::Preview)
                return 67;
            touch(feature);
            if (page.album < 0)
                return 68;
            frames(15);
            return 0;
        }
        snap("home");
        auto drag = [&](Vec2 from, Vec2 to, bool cancel = false) {
            point(InputEvent::MouseDown, from);
            for (int i = 1; i <= 8; i++) {
                point(InputEvent::MouseMove, {lerpf(from.x, to.x, i / 8.f), lerpf(from.y, to.y, i / 8.f)});
                tick(1.f / 60);
                buildDrawList(out, r);
            }
            point(cancel ? InputEvent::Cancel : InputEvent::MouseUp, to);
            settle();
        };
        drag({245, 284}, {32, 282});
        if (page.shelves.front().x < 145)
            return 11;
        snap("swipe");
        tap({147, 296});
        if (root())
            return 12;
        snap("station");
        tap({92, 220});
        if (page.album < 0)
            return 12;
        snap("album");
        tap(more.frame.center());
        if (sheet != Sheet::Album)
            return 13;
        snap("menu");
        tap({50, 412});
        tap(back.frame.center());
        tap(back.frame.center());
        if (!root())
            return 14;
        drag({150, 532}, {150, 357});
        if (page.offset < 100 || !tabs.minimization.minimized())
            return 15;
        snap("scroll");
        drag({150, 275}, {150, 621});
        if (tabs.minimization.minimized())
            return 16;
        settle();
        scrollBy(2400);
        settle();
        if (tabs.minimization.minimized())
            return 31;
        snap("home-family");
        scrollBy(-2400);
        settle();
        tab("radio");
        scrollBy(512);
        settle();
        snap("radio-shelves");
        tap({115, page.shelves[1].frame.y - 21});
        if (page.kind != PageKind::Stations)
            return 32;
        snap("stations");
        tap({360, 161});
        if (sheet != Sheet::Station)
            return 33;
        snap("station-menu");
        tap({73, 580});
        tap(back.frame.center());
        if (!root() || !tabs.minimization.minimized())
            return 34;
        scrollBy(395);
        settle();
        snap("radio-genres");
        tap({130, page.shelves[3].frame.y - 21});
        if (page.kind != PageKind::Genres)
            return 35;
        snap("genres");
        tap(back.frame.center());
        scrollBy(-1600);
        settle();
        tab("library");
        tap({more.frame.right() - 22, more.frame.center().y});
        if (!editing)
            return 36;
        snap("edit-library");
        tap(more.frame.center());
        if (editing)
            return 37;
        tap({125, 142});
        if (page.title != "Playlists")
            return 38;
        snap("playlists");
        tap({alternate.frame.right() - 23, alternate.frame.center().y});
        if (sheet != Sheet::Filter)
            return 39;
        snap("playlist-filter");
        tap({80, 548});
        tap(more.frame.center());
        if (sheet != Sheet::Sort)
            return 40;
        snap("playlist-sort");
        tap({90, 510});
        tap(back.frame.center());
        tap({128, 194});
        if (page.title != "Artists" || isVisible(more))
            return 41;
        snap("artists");
        tap(back.frame.center());
        tap({128, 299});
        if (page.title != "Songs")
            return 42;
        snap("songs");
        tap(back.frame.center());
        tap({128, 245});
        if (!libraryDetail())
            return 25;
        snap("albums");
        tap(back.frame.center());
        tab("search");
        tap(search.frame.center());
        if (!search.searchActive() || !search.showsScopeBar)
            return 43;
        snap("search-focus");
        search.setValue("jazz");
        invalidate(search);
        invalidate(feed);
        snap("search-suggestions");
        tap(search.layout().cancel.center());
        if (search.searchActive() || !search.value().empty())
            return 44;
        tap({102, 705});
        if (page.kind != PageKind::Charts)
            return 45;
        snap("charts");
        tap({300, 234});
        if (sheet != Sheet::Chart)
            return 46;
        snap("chart-actions");
        tap({172, 366});
        if (page.kind != PageKind::Artist)
            return 47;
        snap("artist");
        Vec2 feature = heldArt.center();
        point(InputEvent::MouseDown, feature);
        settle();
        if (sheet != Sheet::Preview)
            return 48;
        point(InputEvent::MouseUp, feature);
        settle();
        snap("album-preview");
        tap(feature);
        if (page.album < 0)
            return 49;
        tap({370, 687});
        if (sheet != Sheet::Album)
            return 50;
        snap("track-actions");
        tap({140, 359});
        for (int i = 0; i < 3; i++)
            tap(back.frame.center());
        if (!searching())
            return 51;
        drag({165, 460}, {165, 310});
        snap("search-scroll");
        if (!tabs.minimization.minimized())
            return 26;
        tap(tabs.layout().track.center());
        if (tabs.value() != "library")
            return 27;
        tabs.select("search");
        settle();
        tap(search.frame.center());
        search.setValue("Olivia");
        invalidate(feed);
        invalidate(search);
        snap("results");
        tap(tabs.layout().accessory.center());
        snap("live");
        if (!live || !expanded)
            return 28;
        tap({315, top + (bottom - top) * .928f});
        if (!queue)
            return 52;
        snap("live-queue");
        tap({315, top + (bottom - top) * .928f});
        if (queue)
            return 53;
        tap({353, 500});
        if (!playerMenu)
            return 29;
        snap("player-menu");
        tap({210, 414});
        if (page.album != current.album || expanded || progress > 0)
            return 30;
        snap("go-to-album");
        tap(back.frame.center());
        onInterfaceStyleChanged(true);
        tabs.select("home");
        snap("dark");
        auto mini = tabs.layout().accessory;
        drag({mini.right() - 77, mini.center().y}, {mini.right() - 77, mini.center().y - 6}, true);
        if (playing)
            return 17;
        tap({mini.right() - 77, mini.center().y});
        if (!playing || expanded)
            return 18;
        choose({2, 3});
        position = .32f;
        tap(mini.center());
        if (!expanded || progress < .999f)
            return 19;
        snap("player");
        tap({scrub.x + scrub.w * .71f, scrub.center().y});
        if (std::abs(position - .71f) > .01f)
            return 20;
        tap({305, bottom - 45});
        if (!queue)
            return 21;
        snap("queue");
        drag({180, 111}, {180, 382}, true);
        if (!expanded || progress < .999f)
            return 22;
        drag({170, 114}, {170, 433});
        if (expanded || progress > .001f)
            return 23;
        resize(320, 568, {20, 0, 0, 0});
        snap("compact");
        tap(tabs.layout().accessory.center());
        snap("compact-player");
        resize(874, 402, {0, 56, 21, 56});
        snap("landscape-player");
        openPlayer(false);
        settle();
        resize(834, 1194, {24, 0, 20, 0});
        snap("tablet");
        resize(402, 874, {54, 0, 34, 0}, true);
        tabs.select("library");
        snap("rtl");
        if (frameDelay() == 0)
            return 24;
        std::printf("Idle. %zu decoded images, %zu bytes.\n", images.stats().entries, images.stats().bytes);
        return 0;
    });
}

// Run the same gestures with or without recording. Assertions check
// intermediate geometry and gesture ownership in addition to settled state.
auto check = [&](bool value, const char *label) {
    if (!value)
        throw std::runtime_error(std::string(label) + " at frame " + std::to_string(frame));
};
auto down = [&](Vec2 pt) { point(InputEvent::MouseDown, pt); };
auto move = [&](Vec2 pt) {
    point(InputEvent::MouseMove, pt);
    frames(1);
};
auto end = [&](Vec2 pt, bool cancel = false) {
    point(cancel ? InputEvent::Cancel : InputEvent::MouseUp, pt);
    point(InputEvent::PointerLeave, {-1, -1});
};
auto press = [&](Vec2 pt, int wait = 14) {
    down(pt);
    frames(2);
    end(pt);
    frames(wait);
};
auto pan = [&](Vec2 from, Vec2 to, int duration, bool cancel = false) {
    down(from);
    frames(1);
    for (int i = 1; i <= duration; ++i) {
        float k = float(i) / duration;
        move({lerpf(from.x, to.x, k), lerpf(from.y, to.y, k)});
    }
    end(to, cancel);
};
auto select = [&](std::string id, int wait = 14) {
    auto layout = tabs.layout();
    auto slot = layout.find(id);
    check(slot && slot->opacity > .1f, "Missing active tab geometry");
    press(slot->frame.center(), wait);
    check(tabs.value() == id, "Tab handoff");
};
if (record == 6) {
    resize(402, 850, {36, 0, 0, 0});
    const auto cycle = pageCycle;
    auto home = tabs.layout().find("home")->frame.center();
    home.y += 4;
    point(InputEvent::MouseMove, home);
    frames(27);
    for (int hold : {17, 11}) {
        down(home);
        frames(hold);
        check(context().reducedMotion || !out.glassTopLens.empty(), "Home press should lift the lens");
        point(InputEvent::MouseUp, home);
        frames(14);
    }
    frames(20);
    check(pageCycle == cycle && pageReveal == 1 && tabs.value() == "home", "Home reselect restarted page");
    if (verifyOnly) {
        scrollAcross(0, 120);
        scrollBy(60);
        frames(1);
        select("home", 1);
        check(page.offset < 60 && (context().reducedMotion || page.offset > 0), "Scroll to top");
        frames(18);
        check(page.offset == 0 && page.shelves[0].x == 120 && pageCycle == cycle, "Shelf position");
        showArtist(0);
        frames(15);
        showAlbum(0);
        frames(15);
        select("home");
        check(root() && page.shelves[0].x == 120 && passage == Passage::Pop, "Return to saved root");
    }
    return 0;
}
if (record == 2) {
    frames(9);
    pan({248, 249}, {88, 249}, 9);
    frames(7);
    pan({92, 249}, {184, 249}, 6, true);
    frames(9);
    for (int amount : {100, -46, 146, -175}) {
        for (int i = 0; i < 7; ++i) {
            scrollBy(amount / 7.f);
            frames(1);
        }
    }
    frames(14);
    select("radio", 2);
    select("library", 2);
    select("home", 2);
    select("library");
    press({more.frame.right() - 20, more.frame.center().y});
    press(more.frame.center());
    press({119, 142});
    check(page.title == "Playlists", "Open playlists");
    press({alternate.frame.right() - 20, alternate.frame.center().y});
    press({111, 420}, 2);
    check(closingMenu && menuProgress > 0 && menuProgress < 1, "Menu exit has intermediate frames");
    frames(12);
    press(more.frame.center());
    press({90, 523});
    pan({3, 322}, {143, 323}, 10, true);
    check(edgeProgress > .30f && edgeProgress < .40f, "Back follows finger");
    frames(10);
    check(page.title == "Playlists", "Cancel edge back");
    pan({3, 300}, {270, 301}, 13);
    frames(13);
    check(root(), "Complete edge back");
    select("search");
    press(search.frame.center(), 3);
    press(search.layout().cancel.center());
    press(search.frame.center());
    for (auto text : {"j", "ja", "jaz", "jazz"}) {
        search.setValue(text);
        invalidate(feed);
        invalidate(search);
        frames(4);
    }
    press({search.layout().field.right() - 18, search.layout().field.center().y});
    check(search.value().empty(), "Search clear");
    press(search.layout().cancel.center());
    check(!search.searchActive(), "Search cancel");
    press({100, 704});
    press({300, 234});
    press({172, 366});
    check(page.kind == PageKind::Artist, "Menu to artist");
    press(heldArt.center());
    press({370, 687});
    press({105, 322});
    for (int i = 0; i < 3; i++)
        press(back.frame.center());
    check(searching(), "Back stack");
    frames(8);
    return 0;
}
if (record == 3) {
    frames(8);
    auto mini = tabs.layout().accessory.center();
    pan(mini, {mini.x, mini.y - 152}, 12, true);
    check(progress > .15f && progress < .25f, "Interactive mini follows finger");
    frames(15);
    check(!expanded && progress == 0, "Mini drag cancel");
    pan(mini, {mini.x, mini.y - 440}, 14);
    frames(15);
    check(expanded && progress == 1, "Mini drag finish");
    press({315, top + (bottom - top) * .928f});
    pan({198, 123}, {198, 501}, 12, true);
    check(progress > .40f && progress < .56f, "Interactive dismissal follows finger");
    frames(15);
    check(queue && expanded, "Queue preserved during cancelled dismissal");
    press({315, top + (bottom - top) * .928f}, 2);
    check(!queue && queueTransition > 0 && queueTransition < 1, "Queue reversal");
    frames(12);
    press({353, 500});
    press({210, 414}, 18);
    check(progress == 0 && page.album == current.album, "Album under closing player");
    press({117, 686});
    press(tabs.layout().accessory.center(), 18);
    check(expanded && !live, "On-demand player");
    press({305, bottom - 45});
    pan({171, 115}, {171, 414}, 10, true);
    frames(15);
    check(queue && expanded, "On-demand queue preserved");
    press({305, bottom - 45});
    press({314, scrub.center().y});
    pan({318, 211}, {72, 212}, 9);
    frames(11);
    pan({170, 125}, {170, 535}, 16);
    frames(16);
    check(!expanded && progress == 0, "Finish downward swipe");
    press(back.frame.center());
    check(root(), "Return Home");
    frames(7);
    return 0;
}
if (record == 4) {
    resize(320, 568, {20, 0, 0, 0}, true);
    frames(8);
    for (int d : {1, -1}) {
        for (int i = 0; i < 18; i++) {
            scrollBy(d * 9);
            frames(1);
        }
        frames(12);
    }
    select("library");
    press({114, 100});
    check(!root(), "Compact library");
    pan({317, 185}, {89, 184}, 11);
    frames(14);
    check(root(), "RTL pop");
    select("search");
    press(search.frame.center());
    press(search.layout().cancel.center());
    frames(8);
    return 0;
}

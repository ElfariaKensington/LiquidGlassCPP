#include "branding.hpp"
#include <thread>
#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace music {
namespace fs = std::filesystem;
fs::path artworkDirectory(const char *executable) {
#if defined(__APPLE__)
    if (auto bundle = CFBundleGetMainBundle()) {
        if (auto url = CFBundleCopyResourcesDirectoryURL(bundle)) {
            UInt8 path[4096];
            bool ok = CFURLGetFileSystemRepresentation(url, true, path, sizeof(path));
            CFRelease(url);
            if (ok)
                return fs::path(reinterpret_cast<const char *>(path)) / "art";
        }
    }
#endif
    return fs::absolute(executable).parent_path() / "art";
}

struct Hit {
    Rect rect;
    std::function<void()> tap;
};
struct Shelf {
    Rect frame;
    float x = 0, limit = 0, pitch = 0;
};
enum class PageKind { Browse, Stations, Episodes, Genres, Charts, Ranking, Artist, Cities, Daily };
struct Location {
    int album = -1;
    std::string title;
    std::vector<int> albums;
    PageKind kind = PageKind::Browse;
    int artist = -1;
    float offset = 0;
    bool compact = false;
    std::array<Shelf, 5> shelves{};
};
struct Track {
    int album, index;
};

class Music final : public GlassApp {
    std::vector<fs::path> paths;
    std::vector<Image> covers, backgrounds;
    Image gradient = shade(), avatar = avatarFill(), offer = offerFill(), note = noteMark();
    static constexpr int stationCount = 13;
    std::vector<Hit> hits, playerHits;
    Location page;
    std::vector<Location> history;
    Rect canvas{};
    float top = 0, bottom = 0, limit = 0;
    Track current{0, 1};
    bool live = true, systemDark = false, dismissOffer = false, playerMenu = false;
    std::string previousTab = "home";
    float position = .326f, volume = 1.f, progress = 0;
    bool editing = false;
    std::array<bool, 9> visibleRows{true, true, true, true};
    enum class Sheet { None, Station, Episode, Artist, Album, Chart, Preview, Filter, Sort, Genre };
    Sheet sheet = Sheet::None;
    int targetId = 0;
    Vec2 anchor{};
    float menuProgress = 0, queueTransition = 0, pageReveal = 1, searchLift = 0;
    unsigned menuCycle = 0, pageCycle = 0, playerCycle = 0, pressCycle = 0, queueCycle = 0;
    int heldAlbum = -1;
    Rect heldArt{};
    bool leftAction = false, previewHeld = false;
    std::vector<Hit> menuHits;
    bool playing = false, expanded = false, favorite = false, queue = false;
    Rect scrub{}, sound{};
    // Cache the drawing commands from each retained control so that page
    // transitions move their surfaces, labels and clip rectangles together.
    struct PageButton : ios::Button {
        DrawList commands;
        void draw(const ElementContext &c, DrawList &, Renderer *r) {
            commands.clear();
            ios::Button::draw(c, commands, r);
        }
    };
    struct PageSearch : ios::SearchBar {
        DrawList commands;
        void draw(const ElementContext &c, DrawList &, Renderer &r) {
            commands.clear();
            ios::SearchBar::draw(c, commands, r);
        }
    };
    Layer &feed = layer([this](auto &c, auto &, auto &r) {
        body.clear();
        Ink p{c, body, r};
        drawPage(p);
    });
    PageButton &back = add<PageButton>();
    PageButton &alternate = add<PageButton>();
    PageButton &more = add<PageButton>();
    PageSearch &search = add<PageSearch>();
#include "navigation.inl"
    ios::TabBar &tabs = add<ios::TabBar>();
    Layer &player = layer([this](auto &c, auto &out, auto &r) {
        if (progress <= 0)
            return;
        DrawList::ScopedOverlayGroup panel(out, DrawList::OverlayLayer::Panel);
        Ink p{c, out, r, true};
        drawPlayer(p);
    });

    Layer &popup = layer([this](auto &c, auto &out, auto &r) {
        if (sheet == Sheet::None)
            return;
        DrawList::ScopedOverlayGroup layer(out, DrawList::OverlayLayer::Menu);
        Ink p{c, out, r, true};
        drawPopup(p);
    });
    bool darkPage() const { return page.album >= 0 || page.kind == PageKind::Artist; }
    // GlassApp has one host animation callback. Keep independently timed
    // transitions alive when a menu closes the player and opens a page.
    using Step = std::function<bool(float)>;
    std::vector<Step> motions;
    bool runningMotions = false;
    void motion(Step step) {
        motions.push_back(std::move(step));
        if (runningMotions)
            return;
        runningMotions = true;
        GlassApp::animate([this](float dt) {
            auto current = std::exchange(motions, {});
            for (auto &step : current)
                if (step(dt))
                    motions.push_back(std::move(step));
            runningMotions = !motions.empty();
            return runningMotions;
        });
    }
    const Album &album() const { return catalog[current.album]; }
    const Song &song() const { return album().songs[current.index]; }
    Image &cover(int index) {
        auto &im = covers[index];
        if (!im)
            im = images.request(paths[index]);
        return im;
    }
    void onInterfaceStyleChanged(bool dark) override {
        systemDark = dark;
        setDarkMode(dark || darkPage());
    }
    bool libraryDetail() const {
        return !root() && page.kind == PageKind::Browse && page.album < 0 && page.albums.empty();
    }
    void positionTabs() {
        float f = tabs.minimization.progress();
        float w = std::min(canvas.w - 40, 490.f) - 14 * f;
        float extended = canvas.h > 520 ? 62.f : 48.f;
        float h = lerpf(extended, 48.f, f);
        tabs.height = h;
        tabs.spacing = 8 + 6 * f;
        tabs.frame = {canvas.center().x - w / 2, bottom - extended / 2 - h / 2, w, h};
    }
    void minimize(bool collapsed) {
        tabs.minimization.setMinimized(collapsed);
        if (collapsed && tabs.value() == "search")
            tabs.minimizedTabIdentifier = previousTab;
        invalidate(tabs);
    }
    bool root() const { return history.empty(); }
    bool searching() const { return root() && tabs.value() == "search"; }
    void arrange(float w, float h) {
        auto dir = rightToLeft ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
        tabs.direction = search.direction = dir;
        float usable = w - safeArea.leading - safeArea.trailing;
        float width = std::min(900.f, usable);
        canvas = {safeArea.leading + (usable - width) * .5f, 0, width, h};
        top = std::max(8.f, safeArea.top);
#if !defined(__APPLE__) || !TARGET_OS_IOS
        if (window.macOSNativeWindowButtons)
            top = std::max(top, 36.f);
#endif
        bottom = h - std::max(21.f, safeArea.bottom - 13);
        tabs.showsLabels = h > 520;
        positionTabs();
        if (pageWidth != w || pageHeight != h) {
            ++pageCycle;
            pageReveal = 1;
            edgeProgress = 0;
            returningEdge = false;
            shown.clear();
            outgoing.clear();
            for (auto &ancestor : ancestors)
                ancestor.clear();
            pageWidth = w;
            pageHeight = h;
        }
        arrangeSearch();
        back.frame = {canvas.x + 16, top, 44, 44};
        bool playlists = libraryDetail() && page.title == "Playlists";
        bool library = root() && tabs.value() == "library";
        float groupWidth = playlists || editing            ? 44
                           : page.kind == PageKind::Charts ? 149
                           : library                       ? 110
                                                           : 102;
        alternate.frame = {canvas.right() - 174, top, 102, 44};
        more.frame = {canvas.right() - 16 - groupWidth, top, groupWidth, 44};
        if (rightToLeft) {
            back.frame.x = canvas.right() - 60;
            more.frame.x = canvas.x + 16;
            alternate.frame.x = canvas.x + 72;
        }
        // The trailing action's popup should grow toward the middle.
        more.configuration.direction =
            rightToLeft ? ios::LayoutDirection::LeftToRight : ios::LayoutDirection::RightToLeft;
        back.configuration.image = rightToLeft ? "sf:chevron.right" : "sf:chevron.left";
        setVisible(search, searching());
        setVisible(back, !root());
        setVisible(alternate, playlists);
        setVisible(more, darkPage() || library || (libraryDetail() && page.title != "Artists") ||
                             page.kind == PageKind::Charts);
        more.configuration.background.tintColor =
            editing ? std::optional<Vec4>(Vec4::hex(0x007aff, 1.f)) : std::nullopt;
        invalidate(more);
    }

    void changed() {
        velocity = 0;
        clearFocus();
        minimize(page.compact);
        setDarkMode(systemDark || darkPage());
        arrange(context().vpW, context().vpH);
        invalidate();
    }
    void reset() {
        outgoing = shown;
        editing = false;
        if (search.searchActive())
            search.cancelSearch();
        ++searchCycle;
        searchLift = 0;
        search.showsScopeBar = search.showsCancelButton = false;
        searchTarget = false;
        page = {};
        history.clear();
        ancestors.clear();
        changed();
        startPassage(Passage::Switch);
    }
    void push(Location next) {
        outgoing = shown;
        ancestors.push_back(shown);
        page.compact = tabs.minimization.minimized();
        next.compact = page.compact;
        history.push_back(std::move(page));
        page = std::move(next);
        changed();
        startPassage(Passage::Push);
    }
    void openPage(PageKind kind, std::string title, int artist = -1) {
        push({.title = std::move(title), .kind = kind, .artist = artist});
    }
    void showArtist(int id) { openPage(PageKind::Artist, catalog[id].artist, id); }
    void showAlbum(int id) { push({.album = id}); }
    void showList(std::string title, std::vector<int> ids) {
        push({.title = std::move(title), .albums = std::move(ids)});
    }
    void pop(float from = 0) {
        if (root())
            return;
        if (from > 0) {
            outgoing = body;
            if (isVisible(back))
                lg::detail::appendCommands(outgoing, back.commands);
            if (isVisible(alternate))
                lg::detail::appendCommands(outgoing, alternate.commands);
            if (isVisible(more))
                lg::detail::appendCommands(outgoing, more.commands);
        } else
            outgoing = shown;
        page = std::move(history.back());
        history.pop_back();
        ancestors.pop_back();
        changed();
        startPassage(Passage::Pop, from);
    }
    unsigned searchCycle = 0;
    bool searchTarget = false;
    float searchOffset() const { return std::max(0.f, 54.f - page.offset) * (1 - searchLift); }
    void arrangeSearch() {
        search.frame = {canvas.x + 20, top + searchOffset(), canvas.w - 40, 38};
        search.reveal = searchLift;
    }
    void updateSearch() {
        if (!searching())
            return;
        bool active = search.searchActive();
        if (active == searchTarget)
            return;
        searchTarget = active;
        search.showsScopeBar = search.showsCancelButton = true;
        page.offset = 0;
        if (tabs.minimization.minimized())
            minimize(false);
        arrangeSearch();
        motion([this, active, cycle = ++searchCycle](float dt) {
            if (cycle != searchCycle)
                return false;
            float target = active ? 1.f : 0.f;
            searchLift = lerpf(searchLift, target, context().reducedMotion ? 1.f : 1 - std::exp(-18 * dt));
            if (std::abs(searchLift - target) < .004f)
                searchLift = target;
            if (!active && searchLift <= .30f)
                search.showsScopeBar = false;
            if (!active && searchLift == 0)
                search.showsScopeBar = search.showsCancelButton = false;
            arrangeSearch();
            invalidate(search);
            invalidate(feed);
            return searchLift != target;
        });
        invalidate(search);
        invalidate(feed);
    }
    float playScale = 0, trackReveal = 1, trackDirection = 1;
    unsigned playCycle = 0, trackCycle = 0;
    void animatePlaying() {
        motion([this, cycle = ++playCycle](float dt) {
            if (cycle != playCycle)
                return false;
            float target = playing ? 1.f : 0.f;
            playScale = lerpf(playScale, target, context().reducedMotion ? 1.f : 1 - std::exp(-16 * dt));
            if (std::abs(target - playScale) < .001f)
                playScale = target;
            invalidate(player);
            return playScale != target;
        });
    }
    void choose(Track t) {
        if (expanded && (current.album != t.album || current.index != t.index)) {
            trackDirection = t.index >= current.index ? 1 : -1;
            trackReveal = 0;
            motion([this, cycle = ++trackCycle](float dt) {
                if (cycle != trackCycle)
                    return false;
                trackReveal = context().reducedMotion ? 1.f : std::min(1.f, trackReveal + dt / .22f);
                invalidate(player);
                return trackReveal < 1;
            });
        }
        live = false;
        current = t;
        playing = true;
        animatePlaying();
        favorite = false;
        position = 0;
        invalidate(tabs);
        invalidate(player);
        invalidate(feed);
    }
    void skip(int step) {
        int n = int(album().songs.size());
        choose({current.album, (current.index + n + step) % n});
    }
    void toggle() {
        playing = !playing;
        animatePlaying();
        invalidate(tabs);
        invalidate(player);
        invalidate(feed);
    }

#include "actions.inl"
#include "browse.inl"
#include "input.inl"
#include "player.inl"

  public:
    explicit Music(fs::path art) : GlassApp(80u * 1024 * 1024) {
        window.title = "Music Demo";
        window.defaultWidth = 402;
        window.defaultHeight = 850;
        window.minWidth = 320;
        window.minHeight = 568;
#if !defined(__APPLE__) || !TARGET_OS_IOS
        window.titlebarHeight = 32;
        window.trafficLights.visible = window.showsApplicationMenuBar = false;
#endif
        for (const auto &item : catalog) {
            paths.push_back(art / (item.key + ".jpg"));
            covers.push_back(images.request(paths.back()));
            backgrounds.emplace_back();
        }
        for (int i = 0; i < stationCount; i++) {
            paths.push_back(art / ("station" + std::to_string(i) + ".jpg"));
            covers.push_back(images.request(paths.back()));
        }
        auto preload = [&](const std::string &key) {
            paths.push_back(art / (key + ".jpg"));
            covers.push_back(images.request(paths.back()));
        };
        for (int i = 0; i < 14; i++)
            preload("category" + std::to_string(i));
        for (int i = 0; i < 2; i++)
            preload("feature" + std::to_string(i));
        for (int i = 0; i < 6; ++i)
            preload("episode" + std::to_string(i));
        for (int i = 0; i < 8; ++i)
            preload("chart" + std::to_string(i));
        tabs.setTabs({{"home", "Home", "sf:house.fill"},
                      {"radio", "Radio", "sf:dot.radiowaves.left.and.right"},
                      {"library", "Library", "sf:music.note.square.stack.fill"},
                      {.id = "search",
                       .title = "Search",
                       .image = "sf:magnifyingglass",
                       .role = ios::Tab::Role::Search,
                       .automaticallyActivatesSearch = false}});
        tabs.minimizedProminentIdentifier = "search";
        tabs.tintColor = Vec4::hex(0x007aff);
        tabs.contentInset = 12;
        tabs.selectionInset = 4;
        tabs.selectionExpansion = 9;
        tabs.labelWeight = F::Medium;
        // Keep the broad face transmissive. A tight inward bevel folds
        // the neighboring artwork at the lip without blurring the whole card.
        auto &glass = tabs.glassStyle;
        glass.refractionHeight = 10.5f;
        glass.refractionAmount = 18.5f;
        glass.blurMix = .085f;
        glass.saturation = 1.1f;
        glass.faceBlack = .012f;
        glass.faceWhite = 1.f;
        glass.maxLuma = 1.f;
        glass.bleedAmount = 0;
        glass.rimHighlightAmount = .225f;
        glass.shadowBlur = 12;
        glass.shadowOffsetY = 3;
        glass.shadowAlpha = .042f;
        tabs.lensGlass.refractionHeight = 7.5f;
        tabs.minimumItemWidth = 44;
        tabs.imageSize = 23;
        tabs.labelSize = 10;
        tabs.onReselect = [this](const auto &) {
            if (root()) {
                scrollToTop();
                return;
            }
            // Return to the saved root in one pop, preserving its shelves.
            history.resize(1);
            ancestors.resize(1);
            pop();
        };
        tabs.onChange = [this](auto id) {
            if (id != "search")
                previousTab = id;
            reset();
        };
        tabs.setBottomAccessory(
            ios::TabAccessory{.content = [this](auto &c, auto &out, Rect r, auto, auto) { mini(c, out, r); },
                              .action = [this] { miniTap(); },
                              .height = 48,
                              .accessibilityLabel = "Now Playing"});
        back.configuration = more.configuration = ios::ButtonConfiguration::glass();
        back.configuration.background = more.configuration.background = tabs.glassStyle;
        alternate.configuration = more.configuration;
        alternate.drawLabel = [this](auto &c, auto &out, Rect r, auto) {
            auto ink = c.darkMode ? white : black;
            putTextCmd(c, out, "sf:plus", r.x + 23, r.center().y, 17, F::Regular, ink, 1, 2);
            putTextCmd(c, out, "sf:line.3.horizontal.decrease", r.right() - 24, r.center().y, 17, F::Medium,
                       ink, 1, 2);
        };
        alternate.config.onClick = [this] {
            if (!leftAction)
                showPopup(Sheet::Filter, {alternate.frame.right(), top});
        };
        more.drawLabel = [this](auto &c, auto &out, Rect r, auto) {
            auto ink = c.darkMode ? white : black;
            float y = r.center().y;
            if (editing) {
                putTextCmd(c, out, "sf:checkmark", r.center().x, y, 20, F::Medium, white, 1, 2);
                return;
            }
            if (page.kind == PageKind::Charts) {
                putTextCmd(c, out, "All Genres", r.x + 58, y, 17, F::Medium, ink, 1, 2);
                putTextCmd(c, out, "sf:chevron.down", r.right() - 30, y, 16, F::Medium, ink, 1, 2);
                return;
            }
            bool library = root() && tabs.value() == "library";
            auto left = library      ? "sf:text.badge.plus"
                        : darkPage() ? "sf:square.and.arrow.up"
                                     : "sf:line.3.horizontal.decrease";
            if (r.w > 50)
                putTextCmd(c, out, left, r.x + 24, y, 17, F::Medium, ink, 1, 2);
            putTextCmd(c, out, library ? "sf:checklist" : "sf:ellipsis", r.right() - (r.w > 50 ? 24 : 22), y,
                       17, F::Medium, ink, 1, 2);
        };
        more.config.onClick = [this] {
            auto x = more.frame.right() - 11;
            if (root() && tabs.value() == "library") {
                if (leftAction && !editing)
                    return;
                outgoing = shown;
                editing = !editing;
                changed();
                startPassage(Passage::Switch);
            } else if (darkPage()) {
                if (!leftAction)
                    showPopup(page.album >= 0 ? Sheet::Album : Sheet::Artist, {x, top});
            } else if (page.kind == PageKind::Charts)
                showPopup(Sheet::Genre, {x, top});
            else if (libraryDetail())
                showPopup(leftAction && more.frame.w > 50 ? Sheet::Filter : Sheet::Sort,
                          {x - (leftAction && more.frame.w > 50 ? 48.f : 0.f), top});
        };
        back.config.onClick = [this] { pop(); };
        search.config.placeholder = "Artists, Songs, Lyrics & More";
        search.config.fontSize = 14;
        search.config.glass.suppressOutline = true;
        search.config.glass.shadowAlpha = 0;
        search.config.glass.rimHighlightAmount = 0;
        search.config.focusRingWidth = 0;
        search.stretchesField = true;
        search.showsCancelButton = false;
        search.spacing = 10;
        search.scopes.labels = {"Apple Music", "Library"};
        search.scopes.allowsEmptySelection = false;
        search.scopes.onChange = [this](int) {
            page.offset = 0;
            invalidate(feed);
        };
        search.onChange = [this](auto) {
            page.offset = 0;
            invalidate(feed);
        };
        search.onCancel = [this] {
            clearFocus();
            updateSearch();
            page.offset = 0;
            invalidate(feed);
        };
        layout = [this](float w, float h) { arrange(w, h); };
    }
#if !defined(__APPLE__) || !TARGET_OS_IOS
#include "capture.inl"
#endif
};
} // namespace music

int main(int argc, char **argv) {
    music::Music app(music::artworkDirectory(argv[0]));
#if !defined(__APPLE__) || !TARGET_OS_IOS
    if (argc == 3) {
        std::string mode = argv[1];
        if (mode == "--reselect" || mode == "--check-reselect")
            return app.capture(argv[2], 6, mode == "--check-reselect");
        if (mode == "--drag" || mode == "--check-drag")
            return app.capture(argv[2], 5, mode == "--check-drag");
        if (mode == "--navigation")
            return app.capture(argv[2], 2);
        if (mode == "--player")
            return app.capture(argv[2], 3);
        if (mode == "--compact")
            return app.capture(argv[2], 4);
        if (mode == "--check-navigation")
            return app.capture(argv[2], 2, true);
        if (mode == "--check-player")
            return app.capture(argv[2], 3, true);
        if (mode == "--check-compact")
            return app.capture(argv[2], 4, true);
    }
    if (argc == 3 && std::string(argv[1]) == "--motion")
        return app.capture(argv[2], true);
    if (argc == 3 && std::string(argv[1]) == "--capture")
        return app.capture(argv[2]);
#endif
    return lg::runPlatformApp(app);
}

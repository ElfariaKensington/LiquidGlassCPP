// Bind DOM layout to retained GlassApp controls. JS owns attribute parsing and
// events. The controls retain their normal C++ hit testing and animation state.
#include "glass_app.hpp"
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/bind.h>
#include <sstream>
#include <cstdio>

namespace {
using namespace lg;
using emscripten::val;
GlassApp app;
Image backdrop;
struct Binding {
    std::function<void(const val&)> sync;
    std::function<void()> focus;
    std::function<void(std::optional<Vec4>)> applyInk;
    std::optional<Vec4> target;
    Animated<Vec4> ink{Vec4{}};
};
std::vector<Binding> controls;

// Retarget from the visible color without replaying layout, text editing
// or pointer tracking. Use the same clock as the glass springs.
bool advanceInk(float dt) {
    bool more = false;
    for (auto& control : controls) {
        if (!control.ink.running()) continue;
        if (app.context().reducedMotion) control.ink.snap(*control.target);
        control.applyInk(control.ink.tick(dt));
        more |= control.ink.running();
    }
    return more;
}

void emit(int id, const char* event, float value = 0) {
    val::module_property("lgEmit")(id, std::string(event), value);
}

void commit(int id, int value) {
    emit(id, "input", value);
    emit(id, "change", value);
}

// An absent optical attribute preserves the underlying style's default.
std::optional<Vec4> color(const val& data) {
    if (data.isNull()) return {};
    const auto rgba = data.as<uint32_t>();
    return Vec4::hex(rgba >> 8, float(rgba & 255) / 255.f);
}
GlassStyleOverride optics(const val& data) {
    GlassStyleOverride style;
    if (data["prism"].isTrue()) {
        // Chromatic Prism from the desktop optics collection.
        style.variant = GlassVariant::Clear;
        style.refractionAmount = 54.f;
        style.refractionHeight = 26.f;
        style.blurMix = .03f;
        style.saturation = 1.38f;
        style.rimHighlightAmount = .88f;
        style.dispersion = 4.2f;
        style.bleedAmount = .55f;
        style.shadowAlpha = .40f;
    }
    if (!data["radius"].isNull()) style.cornerRadius = data["radius"].as<float>();
    if (!data["refraction"].isNull()) style.refractionAmount = data["refraction"].as<float>();
    if (!data["dispersion"].isNull()) style.dispersion = data["dispersion"].as<float>();
    if (data["lens"].as<bool>()) style.variant = GlassVariant::LensKnob;
    if (data["raised"].as<bool>()) {
        style.shadowAlpha = .19f;
        style.shadowBlur = 22.f;
        style.shadowOffsetY = 9.f;
        style.rimHighlightAmount = .91f;
    }
    // The shared shader reserves blur below .01 for the lifted lens.
    if (!data["frost"].isNull() && style.variant != GlassVariant::LensKnob)
        style.blurMix = std::max(.01f, data["frost"].as<float>());
    if (auto tint = color(data["tint"])) style.fillColor = tint;
    if (data["matte"].as<bool>()) {
        style.rimHighlightAmount = 0.f;
        style.enableHoverHdrShine = style.enablePressHdrShine = false;
    }
    return style;
}

// A CSS width can exceed the button's intrinsic width. Center the whole
// icon and label group using the browser font metrics at the current scale.
struct DesktopButton : GlassButton {
    void draw(const ElementContext& ctx, DrawList& list, Renderer* renderer) {
        if (!config.icon.empty() && !config.label.empty()) {
            const float width = renderer->measureTextWidth(config.label, config.fontSize, config.fontWeight);
            const float icon = imageSize > 0 ? imageSize : config.fontSize;
            config.padX = std::max(0.f, (bounds().w - width - icon - imageGap) * .5f);
        }
        GlassButton::draw(ctx, list);
    }
};

// The low-level desktop checkbox and progress track predate GlassApp.
// Adapt their hit testing, keyboard and animation contracts for the host.
struct WebCheckbox : Checkbox {
    Rect bounds() const { return frame; }
    void focus() {}
    void blur() { Checkbox::input(InputEvent::signal(InputEvent::Cancel)); }
    bool needsAnimation() const { return isAnimating(); }
    bool input(const InputEvent& e) {
        if (e.type == InputEvent::KeyDown && state().enabled && !e.cmd && !e.ctrl &&
            (e.ch == ' ' || e.keyCode == KeyCode::Return)) {
            setChecked(!checked());
            if (onChange) onChange(checked());
            return true;
        }
        return Checkbox::input(e);
    }
};

struct WebProgress : ProgressTrack {
    Rect bounds() const { return frame; }
    ControlState state() const { return {}; }
    bool contains(Vec2) const { return false; }
    bool input(const InputEvent&) { return false; }
    void setEnabled(bool) {}
};

std::vector<std::string> split(const val& source) {
    std::istringstream in(source.as<std::string>());
    std::vector<std::string> parts;
    for (std::string part; std::getline(in, part, '|');) parts.push_back(std::move(part));
    return parts;
}

#include "additional_controls.inl"

template<class Bar>
void updateBar(Bar& bar, const val& data, int id, bool first) {
    constexpr bool tabs = std::is_same_v<Bar, ios::TabBar>;
    const auto names = split(data["labels"]), icons = split(data["icons"]);
    const int selected = data["value"].as<int>();
    bar.glassStyle = optics(data);
    bar.tintColor = color(data["accent"]);
    bar.selectionColor = color(data["selection"]);
    bar.material = (data["clear"].as<bool>() ? ios::Glass::clear() : ios::Glass::regular()).interactive();
    bar.direction = app.rightToLeft ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
    if constexpr (std::is_base_of_v<ios::NavigationBar,Bar>) {
        bar.controlSize = std::max(1.f,bar.frame.h);
        if constexpr (std::is_same_v<Bar,WebMenu>) {
            // Use the same single-item navigation bar as the iOS morphing menu.
            // setItems closes the presented menu, so retain it across value changes.
            bar.controlId = id;
            bar.menuPresentation = ios::MenuPresentation::Morphing;
            bar.morphingMenu.caption = data["label"].as<std::string>();
            bar.morphingMenu.style.promoteFirstItem = data["prominent"].isTrue();
            bar.imageSize = data["iconSize"].as<float>();
            if (bar.imageSize <= 0) bar.imageSize = bar.morphingMenu.style.triggerIconSize;
            ios::BarButtonItem trigger;
            trigger.id = "menu";
            trigger.width = bar.frame.w;
            trigger.image = data["icon"].as<std::string>();
            if (trigger.image.empty()) trigger.image = "sf:ellipsis";
            trigger.placement = ios::ToolbarItemPlacement::Leading;
            for (size_t i=0;i<names.size();++i) {
                auto& command = trigger.menu.emplace_back();
                command.label = names[i];
                if (i < icons.size() && !icons[i].empty()) command.symbol = "sf:" + icons[i];
                command.action = [id,i]{ commit(id,int(i)); };
            }
            const auto* old = bar.find(trigger.id);
            if (first || !old || trigger.width != old->width || trigger.image != old->image ||
                !std::equal(trigger.menu.begin(),trigger.menu.end(),old->menu.begin(),old->menu.end(),
                    [](const auto& a,const auto& b){ return a.label==b.label && a.symbol==b.symbol; }))
                bar.setItems({std::move(trigger)});
            return;
        }
        bar.groupSpacing = 4;
        bar.minimumTitleWidth = 40;
        const float room = bar.frame.w - names.size() * (std::min(42.f,bar.controlSize) + bar.groupSpacing);
        bar.title = room >= bar.minimumTitleWidth ? data["label"].as<std::string>() : std::string{};
    }
    std::vector<typename Bar::Item> entries;
    for (size_t i = 0; i < names.size(); ++i) {
        auto& entry = entries.emplace_back();
        entry.id = std::to_string(i);
        entry.title = names[i];
        if (i < icons.size() && !icons[i].empty()) entry.image = "sf:" + icons[i];
        if constexpr (!tabs) {
            if constexpr (std::is_same_v<Bar,ios::NavigationBar>) {
                entry.width = std::min(42.f,bar.controlSize);
                entry.placement = i ? ios::ToolbarItemPlacement::Trailing : ios::ToolbarItemPlacement::Leading;
            } else entry.width = std::max(1.f, std::floor(bar.frame.w / names.size() * 16.f) / 16.f);
            entry.selected = data["selectable"].as<bool>() && int(i) == selected;
            entry.action = [id,i] { commit(id, int(i)); };
        }
    }
    if constexpr (tabs) {
        // Keep travel and lift springs intact across selection changes.
        if (first || bar.tabs().size() != entries.size() ||
            !std::equal(entries.begin(), entries.end(), bar.tabs().begin(), [](const auto& a,const auto& b) {
                return a.title == b.title && a.image == b.image;
            })) bar.setTabs(std::move(entries));
        bar.height = std::max(1.f, bar.frame.h);
        const float font = data["fontSize"].as<float>();
        bar.labelSize = font > 0 ? font : 10.5f;
        bar.showsLabels = true;
        bar.lensGlass.dispersion = bar.glassStyle.dispersion;
        if (bar.value() != std::to_string(selected)) bar.setValue(std::to_string(selected), !first);
    } else {
        bar.controlSize = std::max(1.f, bar.frame.h);
        bar.setItems(std::move(entries));
    }
}

template<class T>
Binding bindControl(int id) {
    auto& item = app.add<T>();
    constexpr bool button = std::is_base_of_v<GlassButton,T>;
    constexpr bool surface = std::is_same_v<T, InteractiveGlass> || std::is_same_v<T, ios::GlassEffectView>;
    constexpr bool field = std::is_same_v<T,TextField> || std::is_base_of_v<SearchField,T> || std::is_same_v<T,WebArea>;
    constexpr bool bar = std::is_same_v<T,ios::TabBar> || std::is_base_of_v<ios::Toolbar,T>;
    if constexpr (button) {
        item.config.onClick = [id] { emit(id, "click"); };
    } else if constexpr (field) {
        item.onChange = [id](const std::string& v) { val::module_property("lgEmit")(id, std::string("input"), v); };
        item.onEndEditing = [id](const std::string& v) { val::module_property("lgEmit")(id, std::string("change"), v); };
        if constexpr (!std::is_same_v<T,WebArea>)
            item.onSubmit = [id](const std::string& v) { val::module_property("lgEmit")(id, std::string("submit"), v); };
    } else if constexpr (std::is_same_v<T,WebCheckbox>) {
        item.onChange = [id](bool value) { commit(id, value); };
    } else if constexpr (std::is_same_v<T,ios::TabBar>) {
        item.onChange = [id](const std::string& v) { commit(id, std::stoi(v)); };
    } else if constexpr (!surface && !bar && !std::is_same_v<T,WebProgress>) {
        item.onChange = [id](auto v) { emit(id, "input", v); };
        item.onCommit = [id](auto v) { emit(id, "change", v); };
    }
    auto sync = [&item, id, first = true, step = 0.f](const val& data) mutable {
        if (data.isNull()) { app.setVisible(item, false); first = true; return; }
        item.frame = {data["x"].as<float>(), data["y"].as<float>(),
                      data["width"].as<float>(), data["height"].as<float>()};
        app.setVisible(item, item.frame.w > 0 && item.frame.h > 0);
        const bool enabled = !data["disabled"].as<bool>();
        if (item.state().enabled != enabled) item.setEnabled(enabled);
        const bool clear = data["clear"].as<bool>() || data["prism"].isTrue();
        if constexpr (requires { item.overlay; }) item.overlay = data["overlay"].as<bool>();
        if constexpr (button) {
            item.config.label = data["label"].as<std::string>();
            item.config.icon = data["icon"].as<std::string>();
            const float font = data["fontSize"].as<float>(), symbol = data["iconSize"].as<float>();
            item.config.glass = optics(data);
            item.imageSize = symbol;
            item.config.fontSize = font > 0 ? font : GlassButtonConfig{}.fontSize;
            if constexpr (std::is_same_v<T,ios::Button>) {
                item.configuration.imagePlacement = data["trailing"].as<bool>() ? ios::Edge::Trailing : ios::Edge::Leading;
                item.configuration.fontScale = font > 0 ? font / 16.f : 1.f;
                item.configuration.symbolSize = symbol;
                item.configuration.background = item.config.glass;
                item.configuration.imagePadding = std::max(6.f, font * .36f);
                item.configuration.material = (clear ? ios::Glass::clear() : ios::Glass::regular()).interactive();
                item.configuration.prominent = data["prominent"].as<bool>();
            } else {
                item.imagePosition = data["trailing"].as<bool>() ? GlassButton::ImagePosition::Trailing : GlassButton::ImagePosition::Leading;
                item.imageGap = std::max(6.f, font * .36f);
                if (!item.config.glass.variant) item.config.glass.variant = clear ? GlassVariant::Clear : GlassVariant::Regular;
                item.nativeGlassCapsule = item.emphasized = data["prominent"].as<bool>();
            }
        } else if constexpr (field) {
            auto& cfg = item.config;
            cfg.glass = optics(data);
            cfg.glass.variant = clear ? GlassVariant::Clear : GlassVariant::Regular;
            cfg.fontSize = data["fontSize"].as<float>();
            if (cfg.fontSize <= 0) cfg.fontSize = 16;
            cfg.cornerRadius = cfg.glass.cornerRadius.value_or(-1.f);
            auto placeholder = data["placeholder"].as<std::string>();
            if constexpr (std::is_same_v<T,WebArea>) {
                item.placeholder = placeholder;
                cfg.showFocusRing = false;
                cfg.useGlassSurface = true;
                cfg.lineHeight = cfg.fontSize*1.42f;
                cfg.cornerRadius = 16;
                cfg.padX = 14;
                cfg.padY = 10;
            } else if constexpr (std::is_same_v<T,TextField>) {
                item.placeholder = placeholder;
                item.leadingIcon = data["icon"].as<std::string>();
                cfg.padX = 17;
                cfg.useGlassSurface = true;
                cfg.showFocusRing = false;
            } else {
                cfg.placeholder = placeholder;
                cfg.focusRingWidth = 0;
                if constexpr (std::is_same_v<T,ios::SearchBar>) item.automaticallyShowsCancelButton = false;
            }
            item.setValue(data["value"].as<std::string>());
        } else if constexpr (bar) {
            if constexpr (std::is_same_v<T,ios::TabBar>) {
                item.setSidebarAvailable(data["sidebar"].isTrue());
                item.sidebarRowHeight = 44;
                item.preferredPlacement = data["sidebar"].isTrue() ? ios::TabBarPlacement::Sidebar :
                    ios::TabBarPlacement::BottomBar;
            }
            updateBar(item,data,id,first);
        } else if constexpr (std::is_same_v<T,WebCheckbox>) {
            item.label = data["label"].as<std::string>();
            item.config.animate = true;
            item.config.size = 18;
            item.config.labelFontSize = 15;
            item.setChecked(data["value"].as<int>() != 0, first);
        } else if constexpr (std::is_same_v<T,WebProgress>) {
            item.minimum = data["min"].as<float>();
            item.maximum = data["max"].as<float>();
            item.value = data["value"].as<float>();
            item.fillColor = color(data["foreground"]);
        } else if constexpr (surface) {
            item.effect.style = optics(data);
            item.effect.overlay = data["overlay"].as<bool>();
            if constexpr (std::is_same_v<T,ios::GlassEffectView>)
                item.material = (clear ? ios::Glass::clear() : ios::Glass::regular()).interactive();
            else
                item.effect.style.variant = clear ? GlassVariant::Clear : GlassVariant::Regular;
        } else {
            float v = data["value"].as<float>();
            const auto dispersion = optics(data).dispersion;
            if constexpr (requires { item.config.lensGlass; }) item.config.lensGlass.dispersion = dispersion;
            if constexpr (std::is_base_of_v<Slider,T>) {
                const auto lo = data["min"].as<float>(), hi = data["max"].as<float>();
                const auto delta = data["step"].as<float>();
                // Reassigning the range terminates active thumb tracking.
                if (item.minimum() != lo || item.maximum() != hi || step != delta) {
                    step = delta;
                    item.setRange(lo, hi, step);
                }
                item.rightToLeft = app.rightToLeft;
            } else if constexpr (std::is_base_of_v<SegmentedControl,T>) {
                item.allowsEmptySelection = false;
                item.config.trackGlass.dispersion = dispersion;
                item.config.thumbGlass.dispersion = dispersion;
                item.labels = split(data["labels"]);
                v = std::clamp(v, 0.f, float(item.labels.size()));
            } else if constexpr (std::is_same_v<T,ios::PageControl>) {
                item.config.glass.dispersion = dispersion;
                item.currentPageIndicatorTintColor = color(data["foreground"]);
                item.pageIndicatorTintColor = color(data["selection"]);
                item.numberOfPages = data["count"].as<int>();
                v = std::clamp(v, 0.f, float(item.numberOfPages));
            }
            if ((first || item.value() != v) && !item.state().pressed) {
                if constexpr (std::is_same_v<T,ios::PageControl>) {
                    item.setValue(int(v));
                    // Show the requested dot on first paint, even for a recycled slot.
                    if (first) item.tick(1.f/60, true);
                } else item.setValue(v, !first);
            }
        }
        first = false;
        app.invalidate(item);
    };
    Binding binding{sync, [&item] { app.requestFocus(item); }};
    if constexpr (button || field || bar) {
        binding.applyInk = [&item](std::optional<Vec4> ink) {
            if constexpr (button) item.config.labelColor = ink;
            else if constexpr (bar) item.foregroundColor = ink;
            else {
                item.config.textColor = item.config.placeholderColor = ink;
                if (ink) item.config.placeholderColor->w *= .84f;
                if constexpr (std::is_base_of_v<SearchField,T>) item.config.iconColor = ink;
            }
            app.invalidate(item);
        };
    }
    return binding;
}

int addControl(const std::string& type, bool mobile) {
    const int id = int(controls.size());
    Binding binding;
    if (type == "lg-button") binding = mobile ? bindControl<ios::Button>(id) : bindControl<DesktopButton>(id);
    else if (type == "lg-switch") binding = mobile ? bindControl<ios::Switch>(id) : bindControl<Switch>(id);
    else if (type == "lg-slider") binding = mobile ? bindControl<ios::Slider>(id) : bindControl<Slider>(id);
    else if (type == "lg-segmented")
        binding = mobile ? bindControl<ios::SegmentedControl>(id) : bindControl<SegmentedControl>(id);
    else if (type == "lg-glass")
        binding = mobile ? bindControl<ios::GlassEffectView>(id) : bindControl<InteractiveGlass>(id);
    else if (type == "lg-pages") binding = bindControl<ios::PageControl>(id);
    else if (type == "lg-tabs") binding = bindControl<ios::TabBar>(id);
    else if (type == "lg-toolbar") binding = bindControl<ios::Toolbar>(id);
    else if (type == "lg-menu") binding = bindControl<WebMenu>(id);
    else if (type == "lg-sidebar") binding = bindControl<ios::TabBar>(id);
    else if (type == "lg-navigation") binding = bindControl<ios::NavigationBar>(id);
    else if (type == "lg-textarea") binding = bindControl<WebArea>(id);
    else if (type == "lg-radio") binding = extra<WebRadio>(id);
    else if (type == "lg-push") binding = extra<WebPush>(id);
    else if (type == "lg-popup") binding = extra<WebPopup>(id);
    else if (type == "lg-date" || type == "lg-time") binding = extra<WebDate>(id);
    else if (type == "lg-table") binding = extra<WebList<TableView>>(id);
    else if (type == "lg-outline") binding = extra<WebList<OutlineView>>(id);
    else if (type == "lg-sheet") binding = extra<ios::Sheet>(id);
    else if (type == "lg-cover") binding = extra<ios::FullScreenCover>(id);
    else if (type == "lg-popover") binding = extra<ios::Popover>(id);
    else if (type == "lg-alert") binding = extra<ios::Alert>(id);
    else if (type == "lg-confirm") binding = extra<ios::ConfirmationDialog>(id);
    else if (type == "lg-checkbox") binding = bindControl<WebCheckbox>(id);
    else if (type == "lg-progress") binding = bindControl<WebProgress>(id);
    else if (type == "lg-field") binding = bindControl<TextField>(id);
    else if (type == "lg-search") binding = mobile ? bindControl<ios::SearchBar>(id) : bindControl<SearchField>(id);
    else return -1;
    controls.push_back(std::move(binding));
    return id;
}

void syncElement(int id, val data) {
    auto& control = controls.at(id);
    control.sync(data);
    if (!control.applyInk) return;
    auto next = data.isNull() ? std::optional<Vec4>{} : color(data["foreground"]);
    if (control.target == next) return;
    if (next && control.target && !app.context().reducedMotion) {
        control.ink.animateTo(*next, {.16f, Animation::easeInOut()});
        app.animate(advanceInk);
    } else {
        control.ink.snap(next.value_or(Vec4{}));
        control.applyInk(next);
    }
    control.target = next;
}
float pageWidth(int count) { return ios::PageControl{}.sizeForNumberOfPages(count).x; }
void focus(int id) {
    if (id < 0) app.clearFocus();
    else controls.at(id).focus();
}
void configure(const std::string& style, const std::string& theme) {
    app.backdrop = style == "mesh" ? BackdropStyle::TahoeMesh :
                   style == "sunset" ? BackdropStyle::SunsetPhoto :
                   style == "grid" ? BackdropStyle::OpticalGrid : BackdropStyle::PureSurface;
    app.followsSystemAppearance = theme != "dark" && theme != "light";
    app.setDarkMode(app.followsSystemAppearance ?
        val::global("window").call<val>("matchMedia", std::string("(prefers-color-scheme: dark)"))["matches"].as<bool>() :
        theme == "dark");
    app.invalidate();
}

struct WebCanvasSurface : NativeImageSurface {
    GLuint tex = 0;
    int width = 0, height = 0;
    WebCanvasSurface() {
        glGenTextures(1, &tex);
        if (tex) {
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
    }
    ~WebCanvasSurface() override { if (tex) glDeleteTextures(1, &tex); }
    void* nativeHandle() const override { return reinterpret_cast<void*>(uintptr_t(tex)); }
};

bool setCanvasBackdrop(int width, int height) {
    if (!detail::validImageSize(width, height)) return false;
    std::shared_ptr<WebCanvasSurface> surface;
    if (backdrop.hasNativeSurface())
        surface = std::dynamic_pointer_cast<WebCanvasSurface>(backdrop.nativeSurface());
    if (!surface) surface = std::make_shared<WebCanvasSurface>();
    if (!surface->tex) return false;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, surface->tex);
    const int ok = EM_ASM_INT({
        const src = Module.lgBackdropSource;
        if (!src || !GLctx) return 0;
        const gl = GLctx;
        try {
            gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, true);
            try {
                gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, src);
            } finally {
                gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
            }
            return gl.getError() === gl.NO_ERROR ? 1 : 0;
        } catch {
            return 0;
        }
    });
    if (!ok) return false;
    surface->width = width;
    surface->height = height;
    if (!backdrop.updateNativeSurface(width, height, surface)) return false;
    app.invalidate();
    return true;
}

bool setPixels(int width, int height, val data) {
    if (!detail::validImageSize(width, height)) return false;
    const size_t size = size_t(width) * height * 4;
    if (data["length"].as<size_t>() != size) return false;
    static std::vector<uint8_t> pixelStaging;
    pixelStaging.resize(size);
    val(emscripten::typed_memory_view(size, pixelStaging.data())).call<void>("set", data);
    if (!backdrop.exchangeRGBA(width, height, pixelStaging)) return false;
    app.invalidate();
    return bool(backdrop);
}
bool setImage(val data) {
    if (data.isNull()) backdrop = {};
    else {
        std::vector<uint8_t> bytes(data["length"].as<size_t>());
        val(emscripten::typed_memory_view(bytes.size(), bytes.data())).call<void>("set", data);
        backdrop = loadImage(bytes);
    }
    app.invalidate();
    return data.isNull() || bool(backdrop);
}
} // namespace

EMSCRIPTEN_BINDINGS(liquid_glass_html) {
    emscripten::function("addControl", &addControl);
    emscripten::function("syncControl", &syncElement);
    emscripten::function("pageWidth", &pageWidth);
    emscripten::function("focusControl", &focus);
    emscripten::function("configureSurface", &configure);
    emscripten::function("setImage", &setImage);
    emscripten::function("setPixels", &setPixels);
    emscripten::function("setCanvasBackdrop", &setCanvasBackdrop);
}

int main() {
    app.drawsKeyboardFocus = false;
    // A page losing focus must not replace clear glass with the opaque
    // inactive-window material and its zero dispersion.
    app.setRetainInactiveGlass(true);
    app.window.titlebarHeight = 0;
    app.window.trafficLights.visible = app.window.showsApplicationMenuBar = false;
    app.window.minWidth = app.window.minHeight = 1;
    app.layer([](const auto& c, auto& out, auto&) {
        if (backdrop) out.drawImage(backdrop, {0,0,c.vpW,c.vpH},
            {.layer=ImageLayer::Backdrop, .scale=ImageScale::Fill});
    });
    return runPlatformApp(app);
}

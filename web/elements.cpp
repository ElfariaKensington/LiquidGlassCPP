// Bind DOM layout to retained GlassApp controls. JS owns attribute parsing and
// events. The controls retain their normal C++ hit testing and animation state.
#include "glass_app.hpp"
#include <emscripten/bind.h>
#include <sstream>

namespace {
using namespace lg;
using emscripten::val;
GlassApp app;
Image backdrop;
struct Binding {
    std::function<void(const val&)> sync;
    std::function<void()> focus;
};
std::vector<Binding> controls;

void emit(int id, const char* event, float value = 0) {
    val::module_property("lgEmit")(id, std::string(event), value);
}

// An absent optical attribute preserves the underlying style's default.
std::optional<Vec4> color(const val& data) {
    if (data.isNull()) return {};
    const auto rgba = data.as<uint32_t>();
    return Vec4::hex(rgba >> 8, float(rgba & 255) / 255.f);
}
GlassStyleOverride optics(const val& data) {
    GlassStyleOverride style;
    if (!data["radius"].isNull()) style.cornerRadius = data["radius"].as<float>();
    if (!data["refraction"].isNull()) {
        style.refractionAmount = data["refraction"].as<float>();
        style.refractionHeight = std::min(29.f, data["height"].as<float>() * .37f);
    }
    if (data["raised"].as<bool>()) {
        style.shadowAlpha = .19f;
        style.shadowBlur = 22.f;
        style.shadowOffsetY = 9.f;
        style.rimHighlightAmount = .91f;
    }
    if (!data["frost"].isNull()) style.blurMix = data["frost"].as<float>();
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

template<class T>
Binding bindControl(int id) {
    auto& item = app.add<T>();
    constexpr bool button = std::is_base_of_v<GlassButton,T>;
    constexpr bool surface = std::is_same_v<T, InteractiveGlass> || std::is_same_v<T, ios::GlassEffectView>;
    if constexpr (button) {
        item.config.onClick = [id] { emit(id, "click"); };
    } else if constexpr (!surface) {
        item.onChange = [id](auto v) { emit(id, "input", v); };
        item.onCommit = [id](auto v) { emit(id, "change", v); };
    }
    auto sync = [&item, first = true, step = 0.f](const val& data) mutable {
        if (data.isNull()) { app.setVisible(item, false); first = true; return; }
        item.frame = {data["x"].as<float>(), data["y"].as<float>(),
                      data["width"].as<float>(), data["height"].as<float>()};
        app.setVisible(item, item.frame.w > 0 && item.frame.h > 0);
        const bool enabled = !data["disabled"].as<bool>();
        if (item.state().enabled != enabled) item.setEnabled(enabled);
        const bool clear = data["clear"].as<bool>();
        if constexpr (requires { item.overlay; }) item.overlay = data["overlay"].as<bool>();
        if constexpr (button) {
            item.config.label = data["label"].as<std::string>();
            item.config.icon = data["icon"].as<std::string>();
            const float font = data["fontSize"].as<float>(), symbol = data["iconSize"].as<float>();
            item.config.labelColor = color(data["foreground"]);
            item.config.glass = optics(data);
            item.imageSize = symbol;
            item.config.fontSize = font > 0 ? font : GlassButtonConfig{}.fontSize;
            if constexpr (std::is_same_v<T,ios::Button>) {
                item.configuration.fontScale = font > 0 ? font / 16.f : 1.f;
                item.configuration.symbolSize = symbol;
                item.configuration.background = item.config.glass;
                item.configuration.imagePadding = std::max(6.f, font * .36f);
                item.configuration.material = (clear ? ios::Glass::clear() : ios::Glass::regular()).interactive();
                item.configuration.prominent = data["prominent"].as<bool>();
            } else {
                item.imageGap = std::max(6.f, font * .36f);
                item.config.glass.variant = clear ? GlassVariant::Clear : GlassVariant::Regular;
                item.nativeGlassCapsule = item.emphasized = data["prominent"].as<bool>();
            }
        } else if constexpr (surface) {
            item.effect.style = optics(data);
            item.effect.overlay = data["overlay"].as<bool>();
            if constexpr (std::is_same_v<T,ios::GlassEffectView>)
                item.material = (clear ? ios::Glass::clear() : ios::Glass::regular()).interactive();
            else
                item.effect.style.variant = clear ? GlassVariant::Clear : GlassVariant::Regular;
        } else {
            float v = data["value"].as<float>();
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
                item.labels.clear();
                std::istringstream parts(data["labels"].as<std::string>());
                for (std::string label; std::getline(parts, label, '|');) item.labels.push_back(label);
                v = std::clamp(v, 0.f, float(item.labels.size()));
            } else if constexpr (std::is_same_v<T,ios::PageControl>) {
                item.numberOfPages = data["count"].as<int>();
                v = std::clamp(v, 0.f, float(item.numberOfPages));
            }
            if ((first || item.value() != v) && !item.state().pressed) {
                if constexpr (std::is_same_v<T,ios::PageControl>) item.setValue(int(v));
                else item.setValue(v, !first);
            }
            first = false;
        }
        app.invalidate(item);
    };
    return {sync, [&item] { app.requestFocus(item); }};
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
    else return -1;
    controls.push_back(std::move(binding));
    return id;
}

void syncElement(int id, val data) { controls.at(id).sync(data); }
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

bool setPixels(int width, int height, val data) {
    if (!detail::validImageSize(width, height)) return false;
    const size_t size = size_t(width) * height * 4;
    if (data["length"].as<size_t>() != size) return false;
    std::vector<uint8_t> pixels(size);
    val(emscripten::typed_memory_view(size, pixels.data())).call<void>("set", data);
    backdrop = Image::fromPixels(width, height, pixels);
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
    emscripten::function("focusControl", &focus);
    emscripten::function("configureSurface", &configure);
    emscripten::function("setImage", &setImage);
    emscripten::function("setPixels", &setPixels);
}

int main() {
    app.drawsKeyboardFocus = false;
    app.window.titlebarHeight = 0;
    app.window.trafficLights.visible = app.window.showsApplicationMenuBar = false;
    app.window.minWidth = app.window.minHeight = 1;
    app.layer([](const auto& c, auto& out, auto&) {
        if (backdrop) out.drawImage(backdrop, {0,0,c.vpW,c.vpH},
            {.layer=ImageLayer::Backdrop, .scale=ImageScale::Fill});
    });
    return runPlatformApp(app);
}

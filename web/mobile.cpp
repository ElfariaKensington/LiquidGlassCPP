// Soundscapes is independent of the native iOS example. The portable iOS
// controls own tracking, activation, spring motion and glass composition.
#include "glass_app.hpp"
#include <emscripten.h>
#include <array>

namespace {
using namespace lg;
struct Scene {
    const char* title;
    const char* ambience;
    uint32_t sky, glow, sun;
    std::array<uint32_t, 6> ridges;
};
constexpr Scene scenes[] = {
    {"Pacific Drift", "Ocean swell", 0x94c2f7, 0xffad86, 0xfff2ce,
     {0xd77a72, 0xc66668, 0x874f77, 0x48477e, 0x273965, 0x111f40}},
    {"Still Peaks", "Mountain wind", 0x94dbd6, 0xffe7ad, 0xfffcdf,
     {0x91b9a2, 0x528d88, 0x2a7376, 0x225462, 0x123d4b, 0x092331}},
    {"After Rain", "Gentle rainfall", 0xa29ae8, 0xf7c2e7, 0xffeff9,
     {0xa583c4, 0x8067b4, 0x584997, 0x403879, 0x292852, 0x151633}},
};

// A small procedural landscape, cached once per scene. All coordinates are
// normalized so the horizon and the controls stay aligned across aspect ratios.
Image landscape(int index) {
    const auto& s = scenes[index];
    constexpr int w = 768, h = 1536;
    std::vector<uint8_t> pixels(w * h * 4);
    uint32_t seed = 141;
    auto noise = [&] {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / 16777216.f - .5f;
    };
    for (int i = 0; i < w; ++i) {
        const float x = float(i) / w;
        const float dx = (x - (.66f - index * .15f)) / 2;
        std::array<float, 6> edge;
        for (int k = 0; k < 6; ++k) {
            const float u = (x + index) * (4 + k * .6f) + 1.6f * k;
            float ridge = .039f * std::sin(u) + .018f * std::sin(2.1f * u + .3f);
            if (index == 1) ridge += .04f * std::abs(std::sin(3.7f*u)) + .003f * noise();
            if (index == 2) ridge += .004f * std::sin(u * 12) + .01f * noise();
            edge[k] = .39f + .065f * k + ridge;
        }
        for (int j = 0; j < h; ++j) {
            const float y = float(j) / h;
            const float dy = y - .327f;
            const float d = std::sqrt(dx * dx + dy * dy);
            Vec4 c = lerp4(Vec4::hex(s.sky), Vec4::hex(s.glow), std::min(y * 2.7f, 1.f));
            c = lerp4(c, Vec4::hex(s.sun), std::max(0.f, .6f - 2.4f*d));
            c = lerp4(c, Vec4::hex(s.sun), clampf((.082f - d) * h, 0, 1));
            for (int k = 0; k < 6; ++k) {
                const float depth = y - edge[k];
                if (depth < 0) continue;
                auto ink = lerp4(Vec4::hex(s.ridges[k]), Vec4::hex(s.ridges[5]),
                                 std::min(.8f, depth * 3.f));
                if (!index && k >= 2) {
                    float crest = std::max(0.f, 1 - std::abs(depth - .009f) * 1200);
                    ink = lerp4(ink, Vec4::hex(s.sun), .38f * crest);
                }
                c = lerp4(c, ink, std::min(depth * h, 1.f));
            }
            const float grain = noise() * .037f;
            auto byte = [&](float channel) { return uint8_t(clampf(channel + grain, 0, 1) * 255); };
            uint8_t* p = &pixels[(j*w+i)*4];
            p[0]=byte(c.x); p[1]=byte(c.y); p[2]=byte(c.z); p[3]=255;
        }
    }
    return Image::fromPixels(w,h,pixels);
}

// No audio downloads. A noise bed and a slowly moving triad share a gain node.
// Create the graph only inside a user gesture, and release it on pause.
EM_JS(bool, sound, (int index, bool playing, float volume, bool harmony), {
    const old = Module.sound;
    if (old && (!playing || old.index !== index)) {
        old.master.gain.setTargetAtTime(0, old.ctx.currentTime, .03);
        setTimeout(() => old.ctx.close(), 180);
        Module.sound = null;
    }
    if (!playing) return true;
    if (!window.AudioContext) return false;
    if (!Module.sound) {
        const ctx = new AudioContext();
        const master = ctx.createGain(), chord = ctx.createGain();
        master.gain.value = chord.gain.value = 0;
        master.connect(ctx.destination);
        chord.connect(master);
        const buf = ctx.createBuffer(1, ctx.sampleRate * 3, ctx.sampleRate);
        const samples = buf.getChannelData(0);
        for (let i = 0; i < samples.length; ++i) samples[i] = Math.random() * 2 - 1;
        const source = ctx.createBufferSource(), filter = ctx.createBiquadFilter();
        source.buffer = buf;
        source.loop = true;
        filter.type = "lowpass";
        filter.frequency.value = [720, 360, 2400][index];
        const swell = ctx.createGain();
        swell.gain.value = [.37, .34, .13][index];
        source.connect(filter).connect(swell).connect(master);
        source.start();
        function tone(hz, amplitude, destination) {
            const o = ctx.createOscillator(), level = ctx.createGain();
            o.frequency.value = hz;
            level.gain.value = amplitude;
            o.connect(level).connect(destination);
            o.start();
        }
        tone([.11, .065, .32][index], [.24, .12, .024][index], swell.gain);
        const root = [146.83, 164.81, 130.81][index];
        for (const ratio of [1, 1.5, 2.5, 3.003]) tone(root * ratio, .042 / ratio, chord);
        ctx.resume();
        Module.sound = {index, ctx, master, chord};
    }
    const graph = Module.sound;
    graph.master.gain.setTargetAtTime(volume * .8, graph.ctx.currentTime, .045);
    graph.chord.gain.setTargetAtTime(harmony ? 1 : 0, graph.ctx.currentTime, .12);
    return true;
});
} // namespace

int main() {
    GlassApp app;
    app.window.title = "Soundscapes";
    app.window.titlebarHeight = 0;
    app.window.trafficLights.visible = app.window.showsApplicationMenuBar = false;
    app.window.minWidth = 306;
    app.window.minHeight = 560;
    app.followsSystemAppearance = false;
    app.setDarkMode(true);

    int index = 0;
    bool playing = false, available = true;
    std::array<Image,3> art;
    art[0] = landscape(0);
    auto& picker = app.add<ios::SegmentedControl>();
    picker.labels = {"Ocean", "Alpine", "Rain"};
    picker.allowsEmptySelection = false;
    picker.config.textColor = picker.config.activeTextColor = Vec4::hex(0x131c35);
    picker.config.trackColor = Vec4::hex(0xffffff, .24f);
    picker.config.activeColor = Vec4::hex(0xffffff, .9f);
    picker.setValue(0, false);
    auto button = [&](const char* image, float size) -> ios::Button& {
        auto& b = app.add<ios::Button>();
        b.configuration.image = image;
        b.configuration.symbolSize = size;
        b.configuration.baseForegroundColor = Vec4::hex(0xffffff);
        return b;
    };
    auto& back = button("sf:backward.fill", 24);
    auto& play = button("sf:play.fill", 34);
    auto& next = button("sf:forward.fill", 24);
    auto& volume = app.add<ios::Slider>();
    volume.config.fillColor = Vec4::hex(0xffffff, .92f);
    volume.config.trackColor = Vec4::hex(0xffffff, .22f);
    volume.minimumValueImage = "sf:speaker.slash.fill";
    volume.maximumValueImage = "sf:speaker.wave.2.fill";
    volume.setValue(.45f, false);
    auto& harmony = app.add<ios::Switch>();
    harmony.setOn(true);
    auto& background = app.layer([&](const auto& c, auto& out, auto&) {
        out.drawImage(art[index], {0, 0, c.vpW, c.vpH},
                      {.layer=ImageLayer::Backdrop, .scale=ImageScale::Stretch});
    });
    auto& labels = app.layer([&](const auto& c, auto& out, auto&) {
        const auto white = Vec4::hex(0xffffff);
        auto text = [&](const std::string& label, float x, float y, float size,
                        FontWeight weight, Vec4 color, int align = 1) {
            putTextCmd(c, out, label, x, y, size, weight, color, align);
        };
        float mid = c.vpW/2, cy = play.frame.center().y;
        text("Soundscapes", mid, 37, 19, FontWeight::Semibold, Vec4::hex(0x131c35));
        text(scenes[index].title, mid, cy - 110, 32, FontWeight::Bold, white);
        std::string caption = available ? scenes[index].ambience : "Audio unavailable";
        if (available && harmony.isOn()) caption += "  +  Soft chords";
        text(caption, mid, cy - 78, 15, FontWeight::Medium, Vec4::hex(0xffffff,.82f));
        text("Soft chords", volume.frame.x, harmony.frame.center().y, 17, FontWeight::Medium, white, 0);
    });
    auto update = [&] {
        available = sound(index, playing, volume.value(), harmony.isOn());
        if (!available) playing = false;
        play.configuration.image = playing ? "sf:pause.fill" : "sf:play.fill";
        app.invalidate(play);
        app.invalidate(labels);
    };
    auto select = [&](int value) {
        index = (value + 3) % 3;
        if (!art[index]) art[index] = landscape(index);
        if (picker.value() != index) picker.setValue(index, true);
        app.invalidate(picker);
        app.invalidate(background);
        update();
    };
    picker.onChange = select;
    back.config.onClick = [&] { select(index - 1); };
    next.config.onClick = [&] { select(index + 1); };
    play.config.onClick = [&] { playing = !playing; update(); };
    volume.onChange = [&](float v) { if (playing) sound(index, true, v, harmony.isOn()); };
    harmony.onChange = [&](bool) { update(); };
    app.layout = [&](float w, float h) {
        const float width = std::min(w - 52, 348.f);
        const float x = (w - width)/2, mid = w/2;
        const float cy = h - clampf(h * .26f, 168, 220);
        picker.frame = {x, 68, width, 40};
        play.frame = {mid - 38, cy - 38, 76, 76};
        back.frame = {mid - 118, cy - 27, 54, 54};
        next.frame = {mid + 64, cy - 27, 54, 54};
        volume.frame = {x, (h + cy)/2 - 22, width, 30};
        harmony.frame = {x + width - 64, h - 66, 64, 28};
    };
    return runPlatformApp(app);
}

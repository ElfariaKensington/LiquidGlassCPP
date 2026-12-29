#pragma once
#include "image.hpp"
#include <array>
#include <cmath>

// Small original screen prints. Build once, then keep the same image handles
// while scrubbing light, changing the color treatment or opening a sheet.
namespace horizons {
using namespace lg;
struct Place {
    const char* name;
    const char* region;
    const char* coordinates;
    std::array<unsigned, 6> palette;
    float sunX, sunY;
    int seed;
};
inline constexpr Place places[] = {
    {"Big Sur", "California, USA", "36° 16′ N   121° 49′ W",
     {0x87b7c8,0xffd5ab,0xff9767,0xb1615c,0x327689,0x092e40}, .65f,.345f,7},
    {"Lofoten", "Nordland, Norway", "68° 12′ N   13° 36′ E",
     {0x95abce,0xeccbe0,0xffa19b,0x905785,0x495884,0x242344}, .39f,.32f,24},
    {"Lake Tekapo", "Canterbury, New Zealand", "44° 00′ S   170° 28′ E",
     {0x60b1cc,0xfff0cc,0xf5cda6,0x6daaa3,0x248493,0x06383e}, .58f,.30f,62}
};

inline float grain(unsigned x, unsigned y) {
    unsigned v = x * 1597334677u + y * 3812015801u;
    v = (v ^ (v >> 16)) * 0x7feb352du;
    v = (v ^ (v >> 15)) * 0x846ca68bu;
    return float((v ^ (v >> 16)) >> 8) * (1.f / 16777216);
}
inline float noise(float x, unsigned seed) {
    auto cell = unsigned(x);
    float t = x-cell;
    return std::lerp(grain(cell,seed),grain(cell+1,seed),t*t*(3-2*t));
}
enum class Format { Portrait, Square, Landscape };
inline Image print(int index, Format shape=Format::Portrait) {
    const int width = shape==Format::Landscape ? 1728 : shape==Format::Square ? 1440 : 864;
    const int height = shape==Format::Landscape ? 864 : shape==Format::Square ? 1440 : 1728;
    constexpr float horizon = .423f;
    const auto& p = places[index];
    auto color = [&](int n) { return Vec4::hex(p.palette[n]); };
    auto blend = [](Vec4 a, Vec4 b, float t) {
        t = std::clamp(t,0.f,1.f);
        return Vec4{std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t),1};
    };
    const auto sun = Vec4::hex(0xfff7ce);
    std::vector<uint8_t> pixels(width*height*4);
    std::vector<std::array<float,5>> peaks(width);
    for (int i=0;i<width;++i) {
        float x = float(i)/width;
        for (int k=0;k<5;++k) {
            unsigned seed = p.seed + 11*k;
            float side = (k+index)%2 ? x : 1-x;
            float rock = .44f*noise(x*5,seed)+.26f*noise(x*12,seed+7)+.16f*noise(x*32,seed+6)
                        +.07f*noise(x*78,seed)+.04f*noise(x*204,seed)+.03f*noise(x*560,seed);
            float slope = side-.24f*k;
            float rise = .019f + (.048f+.051f*k)*slope + (rock-.5f)*(.072f+.026f*k);
            if (index==1) rise += .06f*rock-.026f;
            peaks[i][k] = horizon + .009f*k*k - rise;
        }
    }
    for (int j=0;j<height;++j) {
        float y = float(j)/height;
        float depth = std::max(0.f,y-horizon);
        auto sky = y<.27f ? blend(color(0),color(1),y/.27f) : blend(color(1),color(2),(y-.27f)/.14f);
        auto water = blend(blend(color(2),color(4),std::sqrt(depth)*2.65f),color(5),depth*2.15f);
        float cloud = noise(135*y,p.seed)*noise(32*y,p.seed+5);
        for (int i=0;i<width;++i) {
            float x = float(i)/width, u = (x-p.sunX)*.5f, v = y-p.sunY;
            float paper = grain(i,j)-.5f;
            Vec4 ink;
            if (y<horizon) {
                float haze = cloud*noise(x*3, unsigned(80*y))*.3f;
                ink = blend(sky,sun,haze);
                float d = std::hypot(u*(2.f*width/height),v);
                ink = blend(ink,sun,.026f/(.045f+d));
                ink = blend(ink,sun,(.051f-d)*height);
            } else {
                float ripples = noise(x*48, j/2)-.5f;
                float waves = noise(x*17, j/4)-.5f;
                float sparkle = .045f+depth*.21f-std::abs(u+waves*.049f+ripples*.096f);
                ink = blend(water,color(1),(.025f+waves*.071f+ripples*.11f)*(1-1.6f*depth));
                ink = blend(ink,sun,std::max(0.f,sparkle*14)*(1-3.1f*depth)*(.86f+waves*1.6f));
            }
            for (int k=0;k<5;++k) {
                float shore = horizon + .009f*k*k;
                float ridge = peaks[i][k];
                if (y<ridge || y>shore+.001f*paper) continue;
                float t = k*.243f + .038f*paper + (shore-y)*.51f;
                ink = blend(color(3),color(5),t);
                if (index==1 && y<ridge+.008f*grain(i/5,j/3) && y<.385f)
                    ink = blend(ink,sun,.55f);
            }
            // Foreground headlands.
            float shelf = index==1 ? 1-x : x;
            float coast = .45f + .24f*std::sin(3.14159f*shelf) + .09f*shelf;
            if (y>coast+.052f*noise(7*x,p.seed)+.013f*noise(180*x,1))
                ink = blend(color(5),Vec4::hex(0x051b2b),.45f+paper*.06f);
            auto byte = [&](float f) { return uint8_t(std::clamp(255*f+paper*8,0.f,255.f)); };
            uint8_t* dst = &pixels[4*(j*width+i)];
            dst[0]=byte(ink.x); dst[1]=byte(ink.y); dst[2]=byte(ink.z); dst[3]=255;
        }
    }
    return Image::fromPixels(width,height,pixels);
}
} // namespace horizons

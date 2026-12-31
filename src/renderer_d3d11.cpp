#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <dwrite.h>
#include <dwrite_3.h>
#include <wrl/client.h>

#include "renderer.hpp"
#include "behind_window_tint.hpp"
#include "text_metrics.hpp"
#include "image_renderer.inl"
#include "frame_history.hpp"
#include "frame_pacing_win32.hpp"
#include <wincodec.h>
#include "sf_icons.hpp"
#include "png_writer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace lg {

Image loadImage(std::span<const uint8_t> encoded) {
    if (encoded.empty() || encoded.size() > 128u*1024*1024) return {};
    const HRESULT hr = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return {};
    struct Apartment { bool owned; ~Apartment() { if (owned) CoUninitialize(); } } apartment{SUCCEEDED(hr)};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(encoded.data()),DWORD(encoded.size()))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) ||
        !detail::validImageSize(w,h) || FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPRGBA,WICBitmapDitherTypeNone,
                                     nullptr,0,WICBitmapPaletteTypeCustom))) return {};
    Image image;
    image.data_ = std::make_shared<detail::ImageData>();
    auto& dst = *image.data_;
    dst.width = int(w);
    dst.height = int(h);
    dst.pixels.resize(w*h*4);
    if (FAILED(converter->CopyPixels(nullptr,w*4,UINT(dst.pixels.size()),dst.pixels.data()))) return {};
    dst.revision = detail::nextImageRevision();
    return image;
}

namespace {

float halfToFloat(uint16_t h) {
    uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
    uint32_t exp  = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits = 0;
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 127 - 14;
            while ((mant & 0x0400u) == 0) { mant <<= 1; --exp; }
            mant &= 0x03FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
    }
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(out));
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// Minimal DirectWrite glyph-run renderer drawing white text onto a black GDI-backed bitmap target.
class DWriteAtlasTextRenderer final : public IDWriteTextRenderer {
public:
    explicit DWriteAtlasTextRenderer(IDWriteRenderingParams* params) : params_(params) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWritePixelSnapping) ||
            riid == __uuidof(IDWriteTextRenderer)) {
            *ppv = this;
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* isDisabled) override {
        *isDisabled = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void* ctx, DWRITE_MATRIX* m) override {
        auto* rt = static_cast<IDWriteBitmapRenderTarget*>(ctx);
        return rt->GetCurrentTransform(m);
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void* ctx, FLOAT* ppd) override {
        auto* rt = static_cast<IDWriteBitmapRenderTarget*>(ctx);
        *ppd = rt->GetPixelsPerDip();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void* ctx, FLOAT bx, FLOAT by, DWRITE_MEASURING_MODE mode,
                                           const DWRITE_GLYPH_RUN* run,
                                           const DWRITE_GLYPH_RUN_DESCRIPTION*,
                                           IUnknown*) override {
        auto* rt = static_cast<IDWriteBitmapRenderTarget*>(ctx);
        return rt->DrawGlyphRun(bx, by, mode, run, params_, RGB(255, 255, 255), nullptr);
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

private:
    IDWriteRenderingParams* params_;
};

struct RenderTarget2D {
    ComPtr<ID3D11Texture2D>          tex;
    ComPtr<ID3D11RenderTargetView>   rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    int w = 0;
    int h = 0;
};

struct TextRunKey {
    std::string text;
    int size10;
    uint8_t weight;
    bool operator==(const TextRunKey& o) const {
        return size10 == o.size10 && weight == o.weight && text == o.text;
    }
};

struct TextRunKeyHash {
    size_t operator()(const TextRunKey& k) const {
        size_t h = std::hash<std::string>{}(k.text);
        h ^= (size_t)k.size10 * 2654435761u;
        h ^= (size_t)k.weight * 40503u;
        return h;
    }
};

struct CachedTextRun {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float widthPt = 0, heightPt = 0;
    float advancePt = 0;
};

struct BlurParamsCB {
    float texelSizeX, texelSizeY;
    float offset;
    float pad0;
};

struct TextUniformsCB {
    float viewportW, viewportH, pad0, pad1;
};

struct TextTintCB {
    Vec4 frame, color, parameters;
};

struct PresentParamsCB {
    float hdrEnabled, sdrWhiteScale, pad0, pad1;
};

static_assert(sizeof(GlassCmdGPU) % 16 == 0, "GlassCmdGPU must be 16-byte aligned");
static_assert(sizeof(UIRectCmdGPU) % 16 == 0, "UIRectCmdGPU must be 16-byte aligned");

float queryWindowsSdrWhiteScale(HWND hwnd) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
    if (!mon) return 1.0f;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return 1.0f;

    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) return 1.0f;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) {
        return 1.0f;
    }
    for (UINT32 i = 0; i < pathCount; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME srcName{};
        srcName.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        srcName.header.size = sizeof(srcName);
        srcName.header.adapterId = paths[i].sourceInfo.adapterId;
        srcName.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&srcName.header) == ERROR_SUCCESS &&
            wcscmp(srcName.viewGdiDeviceName, mi.szDevice) == 0) {
            DISPLAYCONFIG_SDR_WHITE_LEVEL sdr{};
            sdr.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
            sdr.header.size = sizeof(sdr);
            sdr.header.adapterId = paths[i].targetInfo.adapterId;
            sdr.header.id = paths[i].targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&sdr.header) == ERROR_SUCCESS && sdr.SDRWhiteLevel > 0) {
                return std::clamp((float)sdr.SDRWhiteLevel / 1000.0f, 1.0f, 6.0f);
            }
        }
    }
    return 1.0f;
}

struct WindowsHDRDisplay {
    bool enabled = false;
    float whiteScale = 1.0f;
    float headroom = 1.0f;
};

WindowsHDRDisplay queryWindowsHDRDisplay(HWND hwnd) {
    WindowsHDRDisplay result;
    HMONITOR monitor = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
    if (!monitor) return result;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return result;
    for (UINT ai = 0; ; ++ai) {
        ComPtr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(ai,&adapter))) break;
        for (UINT oi = 0; ; ++oi) {
            ComPtr<IDXGIOutput> output;
            if (FAILED(adapter->EnumOutputs(oi,&output))) break;
            ComPtr<IDXGIOutput6> advanced;
            DXGI_OUTPUT_DESC1 desc{};
            if (FAILED(output.As(&advanced)) || FAILED(advanced->GetDesc1(&desc)) || desc.Monitor != monitor) continue;
            result.enabled = desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            if (result.enabled) {
                result.whiteScale = queryWindowsSdrWhiteScale(hwnd);
                // Windows scRGB reference white is 80 nits. Express the output's
                // reported peak relative to the user's configured SDR reference white.
                if (std::isfinite(desc.MaxLuminance) && desc.MaxLuminance > 0)
                    result.headroom = std::max(1.f,desc.MaxLuminance / (80.f * result.whiteScale));
            }
            return result;
        }
    }
    return result;
}

std::string loadShaderSource() {
    wchar_t exeBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    std::filesystem::path exeDir = std::filesystem::path(exeBuf).parent_path();
    std::vector<std::filesystem::path> candidates = {
        exeDir / "shaders.hlsl",
        exeDir / "src" / "shaders.hlsl",
        exeDir.parent_path() / "src" / "shaders.hlsl",
        exeDir.parent_path().parent_path() / "src" / "shaders.hlsl",
        std::filesystem::path("src/shaders.hlsl"),
        std::filesystem::path("shaders.hlsl"),
    };
    for (const auto& p : candidates) {
        std::ifstream ifs(p, std::ios::binary);
        if (ifs) {
            std::ostringstream oss;
            oss << ifs.rdbuf();
            return oss.str();
        }
    }
    return {};
}

} // namespace

struct MetalRenderer::Impl {
    detail::FrameHistory history;
    detail::GlassInputCache inputCache;
    HWND hwnd = nullptr;
    bool hdrSwapchain = false;
    float sdrWhiteScale = 1.0f;
    float displayHeadroom = 1.0f;
    HMONITOR displayMonitor = nullptr;
    std::chrono::steady_clock::time_point lastDisplayQuery{};

    ComPtr<ID3D11Device>        device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain3>     swapchain;
    ComPtr<ID3D11RenderTargetView> backbufferRTV;

    ComPtr<ID3D11VertexShader> vsFullscreen;
    ComPtr<ID3D11VertexShader> vsText;
    ComPtr<ID3D11PixelShader>  psBackdrop;
    ComPtr<ID3D11PixelShader>  psKawaseDown;
    ComPtr<ID3D11PixelShader>  psKawaseUp;
    ComPtr<ID3D11PixelShader>  psGlass;
    ComPtr<ID3D11PixelShader>  psUIRect;
    ComPtr<ID3D11PixelShader>  psText;
    ComPtr<ID3D11PixelShader>  psBlit;
    ComPtr<ID3D11PixelShader>  psPresent;
    ComPtr<ID3D11InputLayout>  textInputLayout;

    ComPtr<ID3D11SamplerState>    samplerLinear;
    ComPtr<ID3D11BlendState>      blendAlpha;
    ComPtr<ID3D11BlendState>      blendOpaque;
    ComPtr<ID3D11RasterizerState> rastScissor;

    ComPtr<ID3D11Buffer> cbBackdrop;
    ComPtr<ID3D11Buffer> cbBlur;
    ComPtr<ID3D11Buffer> cbGlass;
    ComPtr<ID3D11Buffer> cbUIRect;
    ComPtr<ID3D11Buffer> cbText;
    ComPtr<ID3D11Buffer> cbTextTint;
    ComPtr<ID3D11Buffer> cbPresent;
    ComPtr<ID3D11Buffer> vbText;
    size_t vbTextCap = 0;

    RenderTarget2D sceneTex, midSceneTex, chromeSceneTex, finalTex;
    RenderTarget2D blurHalfA, blurHalfB, blurQuarterA, blurQuarterB;
    RenderTarget2D blurEighthA, blurEighthB, blurSixteenthA, blurSixteenthB;
    RenderTarget2D popupTarget, popupSource;
    RenderTarget2D popupBlurHalfA, popupBlurHalfB, popupBlurQuarterA, popupBlurQuarterB;
    RenderTarget2D popupBlurEighthA, popupBlurEighthB, popupBlurSixteenthA, popupBlurSixteenthB;
    ComPtr<ID3D11Texture2D> popupStaging;
    int popupStagingW = 0, popupStagingH = 0;
    HDC popupMemDC = nullptr;
    HBITMAP popupDib = nullptr;
    HBITMAP popupOldBmp = nullptr;
    void* popupDibBits = nullptr;
    int popupDibW = 0, popupDibH = 0;

    ~Impl() {
        if (detail::Win32FramePacer::forWindow(hwnd) == &framePacer)
            RemovePropW(hwnd, detail::Win32FramePacer::property);
        if (framePacer.event) CloseHandle(framePacer.event);
        if (popupMemDC && popupOldBmp) SelectObject(popupMemDC, popupOldBmp);
        if (popupDib) DeleteObject(popupDib);
        if (popupMemDC) DeleteDC(popupMemDC);
        embeddedFallback.Reset();
        embeddedCollection.Reset();
        if (embeddedLoader) dwFactory->UnregisterFontFileLoader(embeddedLoader.Get());
    }

    static constexpr int kAtlasSize = 2048;
    ComPtr<ID3D11Texture2D>          atlasTex;
    ComPtr<ID3D11ShaderResourceView> atlasSRV;
    int atlasX = 2, atlasY = 2, atlasRowH = 0;
    std::unordered_map<TextRunKey, CachedTextRun, TextRunKeyHash> textCache;
    detail::TextMetricsCache textMetrics;

    ComPtr<IDWriteFactory>         dwFactory;
    ComPtr<IDWriteGdiInterop>      dwGdiInterop;
    ComPtr<IDWriteRenderingParams> dwParams;
    std::wstring uiFontFamily = L"Segoe UI";
    ComPtr<IDWriteInMemoryFontFileLoader> embeddedLoader;
    ComPtr<IDWriteFontCollection1> embeddedCollection;
    ComPtr<IDWriteFontFallback> embeddedFallback;

    bool loadEmbeddedFonts(const EmbeddedFonts& fonts) {
        ComPtr<IDWriteFactory5> factory;
        if (FAILED(dwFactory.As(&factory))) return false;
        ComPtr<IDWriteInMemoryFontFileLoader> loader;
        if (FAILED(factory->CreateInMemoryFontFileLoader(&loader)) ||
            FAILED(factory->RegisterFontFileLoader(loader.Get()))) return false;
        embeddedLoader = std::move(loader);
        ComPtr<IDWriteFontSetBuilder1> builder;
        if (FAILED(factory->CreateFontSetBuilder(&builder))) return false;
        for (size_t i = 0; i <= fonts.weights.size(); ++i) {
            const auto font = i == fonts.weights.size() ? fonts.symbols : fonts.weights[i];
            ComPtr<IDWriteFontFile> file;
            if (FAILED(embeddedLoader->CreateInMemoryFontFileReference(factory.Get(), font.data(),
                    static_cast<UINT32>(font.size()), nullptr, &file)) ||
                FAILED(builder->AddFontFile(file.Get()))) return false;
        }
        ComPtr<IDWriteFontSet> set;
        if (FAILED(builder->CreateFontSet(&set)) ||
            FAILED(factory->CreateFontCollectionFromFontSet(set.Get(), &embeddedCollection))) return false;
        ComPtr<IDWriteFontFallbackBuilder> fallback;
        DWRITE_UNICODE_RANGE all{0, 0x10ffff};
        const wchar_t* symbols[] = {fonts.symbolFamily.c_str()};
        if (FAILED(factory->CreateFontFallbackBuilder(&fallback)) ||
            FAILED(fallback->AddMapping(&all, 1, symbols, 1, embeddedCollection.Get())) ||
            FAILED(fallback->CreateFontFallback(&embeddedFallback))) return false;
        uiFontFamily = fonts.family;
        return true;
    }

    int pixelW = 0;
    int pixelH = 0;
    float scale = 2.0f;
    std::string pendingCapturePath;
    Vec4 behindWindowTint{0.0f, 0.0f, 0.0f, 0.0f};
    Vec4 activeListAmbientRimTint{0.0f, 0.0f, 0.0f, 0.0f};
    bool nextPresentImmediate = true;
    bool nextPresentCanSkip = false;
    UINT swapchainFlags = 0;
    detail::Win32FramePacer framePacer;
    HDRFrameCompletion pendingHDRCompletion;

    ComPtr<ID3D11Buffer> makeCB(size_t bytes) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = (UINT)((bytes + 15) & ~size_t(15));
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Buffer> buf;
        device->CreateBuffer(&bd, nullptr, &buf);
        return buf;
    }

    void updateCB(ID3D11Buffer* cb, const void* data, size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE ms{};
        if (SUCCEEDED(ctx->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
            std::memcpy(ms.pData, data, bytes);
            ctx->Unmap(cb, 0);
        }
    }

    RenderTarget2D makeRT(int w, int h) {
        RenderTarget2D rt;
        rt.w = std::max(1, w);
        rt.h = std::max(1, h);
        D3D11_TEXTURE2D_DESC td{};
        td.Width = (UINT)rt.w;
        td.Height = (UINT)rt.h;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        device->CreateTexture2D(&td, nullptr, &rt.tex);
        if (rt.tex) {
            device->CreateRenderTargetView(rt.tex.Get(), nullptr, &rt.rtv);
            device->CreateShaderResourceView(rt.tex.Get(), nullptr, &rt.srv);
        }
        return rt;
    }

    bool configureSwapchain(bool requestedHDR) {
        if (!swapchain) return false;
        backbufferRTV.Reset();
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        unbindSRVs();
        bool wantHDR = requestedHDR;
        bool configured = false;
        for (int attempt = 0; attempt < 2; ++attempt) {
            DXGI_FORMAT format = wantHDR ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
            HRESULT hr = swapchain->ResizeBuffers(2,(UINT)pixelW,(UINT)pixelH,format,swapchainFlags);
            if (SUCCEEDED(hr)) {
                framePacer.ready = false;
                auto colorSpace = wantHDR ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
                configured = SUCCEEDED(swapchain->SetColorSpace1(colorSpace));
                if (configured || !wantHDR) { hdrSwapchain = wantHDR; break; }
            }
            if (!wantHDR) break;
            wantHDR = false; // Recover to an SDR swapchain if HDR is unsupported.
        }
        ComPtr<ID3D11Texture2D> backbuffer;
        if (SUCCEEDED(swapchain->GetBuffer(0,IID_PPV_ARGS(&backbuffer))))
            device->CreateRenderTargetView(backbuffer.Get(),nullptr,&backbufferRTV);
        return configured && hdrSwapchain == requestedHDR;
    }

    void rebuildTargets(int pw, int ph) {
        pixelW = std::max(2, pw);
        pixelH = std::max(2, ph);
        sceneTex       = makeRT(pixelW, pixelH);
        midSceneTex    = makeRT(pixelW, pixelH);
        chromeSceneTex = makeRT(pixelW, pixelH);
        finalTex       = makeRT(pixelW, pixelH);
        blurHalfA      = makeRT(pixelW / 2, pixelH / 2);
        blurHalfB      = makeRT(pixelW / 2, pixelH / 2);
        blurQuarterA   = makeRT(pixelW / 4, pixelH / 4);
        blurQuarterB   = makeRT(pixelW / 4, pixelH / 4);
        blurEighthA    = makeRT(pixelW / 8, pixelH / 8);
        blurEighthB    = makeRT(pixelW / 8, pixelH / 8);
        blurSixteenthA = makeRT(pixelW / 16, pixelH / 16);
        blurSixteenthB = makeRT(pixelW / 16, pixelH / 16);

        if (swapchain) configureSwapchain(hdrSwapchain);
    }

    void bindFullViewport(int w, int h) {
        D3D11_VIEWPORT vp{};
        vp.Width = (float)w;
        vp.Height = (float)h;
        vp.MaxDepth = 1.0f;
        ctx->RSSetViewports(1, &vp);
        D3D11_RECT sc{0, 0, w, h};
        ctx->RSSetScissorRects(1, &sc);
    }

    void unbindSRVs() {
        ID3D11ShaderResourceView* nulls[4] = {};
        ctx->PSSetShaderResources(0, 4, nulls);
    }

    void blitTex(ID3D11ShaderResourceView* src, ID3D11RenderTargetView* dst, int w, int h) {
        unbindSRVs();
        ctx->OMSetRenderTargets(1, &dst, nullptr);
        ctx->OMSetBlendState(blendOpaque.Get(), nullptr, 0xFFFFFFFFu);
        bindFullViewport(w, h);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vsFullscreen.Get(), nullptr, 0);
        ctx->PSSetShader(psBlit.Get(), nullptr, 0);
        ctx->PSSetShaderResources(0, 1, &src);
        ctx->PSSetSamplers(0, 1, samplerLinear.GetAddressOf());
        ctx->Draw(3, 0);
        unbindSRVs();
    }

    void runBlurPyramid(const RenderTarget2D& src, detail::BlurRegion region, bool popover) {
        const detail::BlurPlan plan(pixelW, pixelH, scale, region, popover, false);
        const RenderTarget2D* textures[] = {&src, &blurHalfA, &blurHalfB, &blurQuarterA, &blurQuarterB,
                                  &blurEighthA, &blurEighthB, &blurSixteenthA, &blurSixteenthB};
        unbindSRVs();
        ctx->OMSetBlendState(blendOpaque.Get(), nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vsFullscreen.Get(), nullptr, 0);
        ctx->PSSetConstantBuffers(0, 1, cbBlur.GetAddressOf());
        ctx->PSSetSamplers(0, 1, samplerLinear.GetAddressOf());
        for (const auto& p : plan.steps()) {
            const auto& inRT = *textures[p.src];
            const auto& outRT = *textures[p.dst];
            ID3D11RenderTargetView* rtv = outRT.rtv.Get();
            ctx->OMSetRenderTargets(1, &rtv, nullptr);
            D3D11_VIEWPORT vp{0, 0, float(outRT.w), float(outRT.h), 0, 1};
            ctx->RSSetViewports(1, &vp);
            BlurParamsCB bp{1.f / inRT.w, 1.f / inRT.h, p.offset, 0.f};
            updateCB(cbBlur.Get(), &bp, sizeof(bp));
            ctx->PSSetShader(p.up ? psKawaseUp.Get() : psKawaseDown.Get(), nullptr, 0);
            ID3D11ShaderResourceView* srv = inRT.srv.Get();
            ctx->PSSetShaderResources(0, 1, &srv);
            p.drawRegions([&](int x0, int y0, int x1, int y1) {
                D3D11_RECT sc{x0, y0, x1, y1};
                ctx->RSSetScissorRects(1, &sc);
                ctx->Draw(3, 0);
            });
            srv = nullptr;
            ctx->PSSetShaderResources(0, 1, &srv);
        }
    }

    void runPopupBlurPyramid(const RenderTarget2D& src) {
        auto pass = [&](ID3D11PixelShader* ps, const RenderTarget2D& inRT, const RenderTarget2D& outRT, float offset) {
            unbindSRVs();
            ID3D11RenderTargetView* rtv = outRT.rtv.Get();
            ctx->OMSetRenderTargets(1, &rtv, nullptr);
            ctx->OMSetBlendState(blendOpaque.Get(), nullptr, 0xFFFFFFFFu);
            bindFullViewport(outRT.w, outRT.h);
            BlurParamsCB bp{1.0f / (float)inRT.w, 1.0f / (float)inRT.h, offset, 0.0f};
            updateCB(cbBlur.Get(), &bp, sizeof(bp));
            ctx->IASetInputLayout(nullptr);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(vsFullscreen.Get(), nullptr, 0);
            ctx->PSSetShader(ps, nullptr, 0);
            ctx->PSSetConstantBuffers(0, 1, cbBlur.GetAddressOf());
            ID3D11ShaderResourceView* srv = inRT.srv.Get();
            ctx->PSSetShaderResources(0, 1, &srv);
            ctx->PSSetSamplers(0, 1, samplerLinear.GetAddressOf());
            ctx->Draw(3, 0);
            unbindSRVs();
        };
        pass(psKawaseDown.Get(), src,                 popupBlurHalfA,      1.0f);
        pass(psKawaseDown.Get(), popupBlurHalfA,      popupBlurQuarterA,   1.0f);
        pass(psKawaseDown.Get(), popupBlurQuarterA,   popupBlurEighthA,    1.25f);
        pass(psKawaseDown.Get(), popupBlurEighthA,    popupBlurSixteenthA, 1.25f);
        pass(psKawaseUp.Get(),   popupBlurSixteenthA, popupBlurEighthB,    1.25f);
        pass(psKawaseUp.Get(),   popupBlurEighthB,    popupBlurQuarterB,   1.25f);
        pass(psKawaseUp.Get(),   popupBlurQuarterA,   popupBlurHalfB,      1.0f);
    }

    bool ensurePopupTargets(int pw, int ph) {
        pw = std::max(2, pw);
        ph = std::max(2, ph);
        if (popupTarget.w != pw || popupTarget.h != ph || !popupTarget.tex) {
            popupTarget         = makeRT(pw, ph);
            popupSource         = makeRT(pw, ph);
            popupBlurHalfA      = makeRT(pw / 2, ph / 2);
            popupBlurHalfB      = makeRT(pw / 2, ph / 2);
            popupBlurQuarterA   = makeRT(pw / 4, ph / 4);
            popupBlurQuarterB   = makeRT(pw / 4, ph / 4);
            popupBlurEighthA    = makeRT(pw / 8, ph / 8);
            popupBlurEighthB    = makeRT(pw / 8, ph / 8);
            popupBlurSixteenthA = makeRT(pw / 16, ph / 16);
            popupBlurSixteenthB = makeRT(pw / 16, ph / 16);
        }
        if (popupStagingW != pw || popupStagingH != ph || !popupStaging) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = (UINT)pw;
            td.Height = (UINT)ph;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_STAGING;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            popupStaging.Reset();
            if (FAILED(device->CreateTexture2D(&td, nullptr, &popupStaging))) return false;
            popupStagingW = pw;
            popupStagingH = ph;
        }
        if (popupDibW != pw || popupDibH != ph || !popupDib || !popupDibBits) {
            if (!popupMemDC) popupMemDC = CreateCompatibleDC(nullptr);
            if (!popupMemDC) return false;
            if (popupOldBmp) { SelectObject(popupMemDC, popupOldBmp); popupOldBmp = nullptr; }
            if (popupDib) { DeleteObject(popupDib); popupDib = nullptr; }
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = pw;
            bmi.bmiHeader.biHeight = -ph; // top-down DIB
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            popupDibBits = nullptr;
            popupDib = CreateDIBSection(popupMemDC, &bmi, DIB_RGB_COLORS, &popupDibBits, nullptr, 0);
            if (!popupDib || !popupDibBits) return false;
            popupOldBmp = (HBITMAP)SelectObject(popupMemDC, popupDib);
            popupDibW = pw;
            popupDibH = ph;
        }
        return popupTarget.tex && popupSource.tex && popupStaging && popupDib && popupDibBits;
    }

    bool setScissorBounds(float x0, float y0, float x1, float y1, const Vec4& clipRect) {
        if (clipRect.z > 0.0f && clipRect.w > 0.0f) {
            x0 = std::max(x0, clipRect.x);
            y0 = std::max(y0, clipRect.y);
            x1 = std::min(x1, clipRect.x + clipRect.z);
            y1 = std::min(y1, clipRect.y + clipRect.w);
        }
        int sx0 = std::clamp((int)std::floor(x0 * scale), 0, pixelW);
        int sy0 = std::clamp((int)std::floor(y0 * scale), 0, pixelH);
        int sx1 = std::clamp((int)std::ceil(x1 * scale), 0, pixelW);
        int sy1 = std::clamp((int)std::ceil(y1 * scale), 0, pixelH);
        if (sx1 <= sx0 || sy1 <= sy0) return false;
        D3D11_RECT rc{sx0, sy0, sx1, sy1};
        ctx->RSSetScissorRects(1, &rc);
        return true;
    }

    struct ImageTexture {
        ComPtr<ID3D11Texture2D> tex;
        ComPtr<ID3D11ShaderResourceView> srv;
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    };
    detail::ImageCache<ImageTexture> imageCache;
    ComPtr<ID3D11PixelShader> psImage;
    ComPtr<ID3D11Buffer> cbImage;

    void drawImage(const Image& image, const detail::ImageUniforms& u) {
        auto r = u.frame;
        if (!setScissorBounds(r.x,r.y,r.x+r.z,r.y+r.w,u.clipRect)) return;
        auto texture = imageCache.get(image,[&](ImageTexture& t, const detail::ImageData& data) {
            const DXGI_FORMAT format = data.bgraStorage ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
            if (t.format != format) {
                t.srv.Reset();
                t.tex.Reset();
                t.format = format;
            }
            if (!t.tex) {
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = data.width;
                desc.Height = data.height;
                desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
                desc.Format = format;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                if (FAILED(device->CreateTexture2D(&desc,nullptr,&t.tex))) return false;
            }
            if (!t.srv && FAILED(device->CreateShaderResourceView(t.tex.Get(),nullptr,&t.srv))) return false;
            ctx->UpdateSubresource(t.tex.Get(),0,nullptr,data.pixels.data(),data.width*4,0);
            return true;
        });
        if (texture) {
            ctx->OMSetBlendState(blendAlpha.Get(),nullptr,0xFFFFFFFFu);
            ctx->IASetInputLayout(nullptr);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(vsFullscreen.Get(),nullptr,0);
            ctx->PSSetShader(psImage.Get(),nullptr,0);
            updateCB(cbImage.Get(),&u,sizeof(u));
            ctx->PSSetConstantBuffers(0,1,cbImage.GetAddressOf());
            ctx->PSSetSamplers(0,1,samplerLinear.GetAddressOf());
            ctx->PSSetShaderResources(0,1,texture->srv.GetAddressOf());
            ctx->Draw(3,0);
            ID3D11ShaderResourceView* empty = nullptr;
            ctx->PSSetShaderResources(0,1,&empty);
        }
        D3D11_RECT full{0,0,pixelW,pixelH};
        ctx->RSSetScissorRects(1,&full);
    }

    void drawLayer(std::span<const UIRectCmdGPU> rects,
                   std::span<const ImageCall> images, ImageLayer layer, Rect viewport, size_t rectOffset = 0) {
        detail::drawLayer(rects,images,layer,viewport,
            [&](auto batch) { drawUIRectsCulled(batch); },
            [&](const Image& image, const detail::ImageUniforms& u) { drawImage(image,u); }, rectOffset);
    }

    void drawUIRectsCulled(std::span<const UIRectCmdGPU> rects) {
        if (rects.empty()) return;
        ctx->OMSetBlendState(blendAlpha.Get(), nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vsFullscreen.Get(), nullptr, 0);
        ctx->PSSetShader(psUIRect.Get(), nullptr, 0);
        ctx->PSSetConstantBuffers(0, 1, cbUIRect.GetAddressOf());
        for (const auto& u : rects) {
            float pad = std::max({u.shadowBlur * 2.1f + std::fabs(u.shadowOffsetY) + 6.0f, u.borderWidth + 5.0f, 6.0f});
            if (!setScissorBounds(u.x - pad, u.y - pad, u.x + u.w + pad, u.y + u.h + pad, u.clipRect)) continue;
            updateCB(cbUIRect.Get(), &u, sizeof(u));
            ctx->Draw(3, 0);
        }
        D3D11_RECT full{0, 0, pixelW, pixelH};
        ctx->RSSetScissorRects(1, &full);
    }

    void drawGlassCulled(const std::vector<GlassCmdGPU>& cmds,
                         const RenderTarget2D& sharp, const RenderTarget2D& blurMed, const RenderTarget2D& blurHeavy,
                         const RenderTarget2D* localFrost = nullptr) {
        if (cmds.empty()) return;
        ctx->OMSetBlendState(blendAlpha.Get(), nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vsFullscreen.Get(), nullptr, 0);
        ctx->PSSetShader(psGlass.Get(), nullptr, 0);
        ctx->PSSetConstantBuffers(0, 1, cbGlass.GetAddressOf());
        ID3D11ShaderResourceView* srvs[4] = {sharp.srv.Get(), blurMed.srv.Get(), blurHeavy.srv.Get(),
                                               localFrost ? localFrost->srv.Get() : blurHeavy.srv.Get()};
        ctx->PSSetShaderResources(0, 4, srvs);
        ctx->PSSetSamplers(0, 1, samplerLinear.GetAddressOf());
        for (const auto& g : cmds) {
            const auto b = detail::rasterBounds(g);
            if (!setScissorBounds(b.x0, b.y0, b.x1, b.y1, g.clipRect)) continue;
            GlassCmdGPU resolved = g;
            resolved.ambientRimTint = detail::resolveGlassAmbientRimTint(g, activeListAmbientRimTint, behindWindowTint);
            updateCB(cbGlass.Get(), &resolved, sizeof(resolved));
            ctx->Draw(3, 0);
        }
        D3D11_RECT full{0, 0, pixelW, pixelH};
        ctx->RSSetScissorRects(1, &full);
        unbindSRVs();
    }

    CachedTextRun uploadAtlasBitmap(const uint8_t* alpha, int pw, int ph, float advancePt) {
        if (atlasX + pw + 2 >= kAtlasSize) {
            atlasX = 2;
            atlasY += atlasRowH + 2;
            atlasRowH = 0;
        }
        if (atlasY + ph + 2 >= kAtlasSize) {
            textCache.clear();
            textMetrics.clear();
            atlasX = 2; atlasY = 2; atlasRowH = 0;
        }
        D3D11_BOX box{(UINT)atlasX, (UINT)atlasY, 0, (UINT)(atlasX + pw), (UINT)(atlasY + ph), 1};
        ctx->UpdateSubresource(atlasTex.Get(), 0, &box, alpha, (UINT)pw, 0);

        CachedTextRun run{};
        run.u0 = (float)atlasX / (float)kAtlasSize;
        run.v0 = (float)atlasY / (float)kAtlasSize;
        run.u1 = (float)(atlasX + pw) / (float)kAtlasSize;
        run.v1 = (float)(atlasY + ph) / (float)kAtlasSize;
        run.widthPt = (float)pw / scale;
        run.heightPt = (float)ph / scale;
        run.advancePt = advancePt;

        atlasX += pw + 2;
        atlasRowH = std::max(atlasRowH, ph);
        return run;
    }

    const CachedTextRun& getOrRasterizeText(const std::string& text, float sizePt, FontWeight weight) {
        TextRunKey key{text, (int)std::round(sizePt * 10.0f), (uint8_t)weight};
        auto it = textCache.find(key);
        if (it != textCache.end()) return it->second;

        // Crisp analytic vector SF Symbol rasterizer (`sf:*`)
        if (text.size() > 3 && (text.compare(0, 3, "sf:") == 0 || text.compare(0, 3, "lg:") == 0)) {
            std::vector<uint8_t> alpha;
            int pw = 0, ph = 0;
            sficons::rasterizeSymbol(text.substr(3), sizePt, scale, alpha, pw, ph, text.compare(0, 3, "sf:") == 0);
            CachedTextRun run = uploadAtlasBitmap(alpha.data(), pw, ph, (float)pw / scale);
            return textCache.emplace(key, run).first->second;
        }

        // DirectWrite typography rasterization
        std::wstring wtext = utf8ToWide(text);
        if (wtext.empty()) {
            CachedTextRun empty{};
            return textCache.emplace(key, empty).first->second;
        }

        DWRITE_FONT_WEIGHT dwWeight = DWRITE_FONT_WEIGHT_REGULAR;
        switch (weight) {
            case FontWeight::Regular:  dwWeight = DWRITE_FONT_WEIGHT_REGULAR;   break;
            case FontWeight::Medium:   dwWeight = DWRITE_FONT_WEIGHT_MEDIUM;    break;
            case FontWeight::Semibold: dwWeight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
            case FontWeight::Bold:     dwWeight = DWRITE_FONT_WEIGHT_BOLD;      break;
        }

        ComPtr<IDWriteTextFormat> fmt;
        IDWriteFontCollection* collection = embeddedCollection.Get();
        dwFactory->CreateTextFormat(uiFontFamily.c_str(), collection, dwWeight,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    sizePt * scale, L"en-us", &fmt);
        if (!fmt) {
            CachedTextRun empty{};
            return textCache.emplace(key, empty).first->second;
        }
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

        ComPtr<IDWriteTextLayout> layout;
        dwFactory->CreateTextLayout(wtext.c_str(), (UINT32)wtext.size(), fmt.Get(), 4096.0f, 1024.0f, &layout);
        if (!layout) return textCache.emplace(key, CachedTextRun{}).first->second;
        ComPtr<IDWriteTextLayout2> layout2;
        if (embeddedFallback && SUCCEEDED(layout.As(&layout2))) layout2->SetFontFallback(embeddedFallback.Get());
        DWRITE_TEXT_METRICS tm{};
        DWRITE_OVERHANG_METRICS ohm{};
        layout->GetMetrics(&tm);
        layout->GetOverhangMetrics(&ohm);

        int pad = 2;
        int pw = std::clamp((int)std::ceil(tm.widthIncludingTrailingWhitespace + std::max(0.0f, ohm.right)) + pad * 2, 4, kAtlasSize - 8);
        int ph = std::clamp((int)std::ceil(tm.height) + pad * 2, 4, 512);

        ComPtr<IDWriteBitmapRenderTarget> rt;
        dwGdiInterop->CreateBitmapRenderTarget(nullptr, (UINT32)pw, (UINT32)ph, &rt);
        std::vector<uint8_t> alpha((size_t)pw * ph, 0);
        if (rt) {
            rt->SetPixelsPerDip(1.0f);
            HDC hdc = rt->GetMemoryDC();
            RECT fillRc{0, 0, pw, ph};
            FillRect(hdc, &fillRc, (HBRUSH)GetStockObject(BLACK_BRUSH));
            DWriteAtlasTextRenderer tr(dwParams.Get());
            layout->Draw(rt.Get(), &tr, (FLOAT)pad, (FLOAT)pad);

            GdiFlush();
            HBITMAP hbm = (HBITMAP)GetCurrentObject(hdc, OBJ_BITMAP);
            DIBSECTION ds{};
            if (hbm && GetObjectW(hbm, sizeof(ds), &ds) && ds.dsBm.bmBits) {
                // IDWriteBitmapRenderTarget always backs its memory DC with a top-down 32bpp DIB
                // (even when GetObjectW reports a positive biHeight).
                const uint8_t* bits = (const uint8_t*)ds.dsBm.bmBits;
                int stride = ds.dsBm.bmWidthBytes;
                for (int y = 0; y < ph; ++y) {
                    const uint8_t* row = bits + (size_t)y * stride;
                    for (int x = 0; x < pw; ++x) {
                        uint8_t b = row[x * 4 + 0];
                        uint8_t g = row[x * 4 + 1];
                        uint8_t r = row[x * 4 + 2];
                        uint32_t lum = (r * 77u + g * 150u + b * 29u) >> 8;
                        alpha[(size_t)y * pw + x] = (uint8_t)std::min<uint32_t>(255u, lum);
                    }
                }
            }
        }
        CachedTextRun run = uploadAtlasBitmap(alpha.data(), pw, ph, tm.widthIncludingTrailingWhitespace / scale);
        return textCache.emplace(key, run).first->second;
    }

    void encodeTexts(std::span<const DrawList::TextCall> texts,
                     std::span<const DrawList::TextTint> tints,
                     int tier, float vpW, float vpH, Vec2 tintOffset = {}) {
        std::vector<const DrawList::TextCall*> filtered;
        for (const auto& t : texts) if (t.tier == tier && !t.text.empty()) filtered.push_back(&t);
        if (filtered.empty()) return;

        ctx->OMSetBlendState(blendAlpha.Get(), nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(textInputLayout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vsText.Get(), nullptr, 0);
        ctx->PSSetShader(psText.Get(), nullptr, 0);
        TextUniformsCB tu{vpW, vpH, 0.0f, 0.0f};
        updateCB(cbText.Get(), &tu, sizeof(tu));
        ctx->VSSetConstantBuffers(0, 1, cbText.GetAddressOf());
        ctx->PSSetConstantBuffers(0, 1, cbTextTint.GetAddressOf());
        ctx->PSSetShaderResources(0, 1, atlasSRV.GetAddressOf());
        ctx->PSSetSamplers(0, 1, samplerLinear.GetAddressOf());

        std::vector<TextVertexGPU> verts;
        verts.reserve(filtered.size() * 6);
        auto flushVerts = [&]() {
            if (verts.empty()) return;
            if (verts.size() > vbTextCap) {
                vbTextCap = std::max<size_t>(verts.size() * 2, 1024);
                D3D11_BUFFER_DESC bd{};
                bd.ByteWidth = (UINT)(vbTextCap * sizeof(TextVertexGPU));
                bd.Usage = D3D11_USAGE_DYNAMIC;
                bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                device->CreateBuffer(&bd, nullptr, &vbText);
            }
            D3D11_MAPPED_SUBRESOURCE ms{};
            if (SUCCEEDED(ctx->Map(vbText.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
                std::memcpy(ms.pData, verts.data(), verts.size() * sizeof(TextVertexGPU));
                ctx->Unmap(vbText.Get(), 0);
            }
            UINT stride = sizeof(TextVertexGPU), offset = 0;
            ctx->IASetVertexBuffers(0, 1, vbText.GetAddressOf(), &stride, &offset);
            ctx->Draw((UINT)verts.size(), 0);
            verts.clear();
        };
        auto uploadTint = [&](uint16_t tintIdx) {
            TextTintCB tt{};
            if (tintIdx > 0 && tintIdx <= tints.size()) {
                const auto& m = tints[tintIdx - 1];
                tt.frame = {m.frame.x - tintOffset.x, m.frame.y - tintOffset.y, m.frame.w, m.frame.h};
                tt.color = m.color;
                tt.parameters = {m.radius, 0.0f, 0.0f, 0.0f};
            }
            updateCB(cbTextTint.Get(), &tt, sizeof(tt));
        };
        auto sameClip = [](const Vec4& a, const Vec4& b) {
            bool aOn = (a.z > 0.0f && a.w > 0.0f);
            bool bOn = (b.z > 0.0f && b.w > 0.0f);
            if (!aOn && !bOn) return true;
            if (aOn != bOn) return false;
            return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
        };

        bool stateInit = false;
        uint16_t activeTint = 0;
        Vec4 activeClip{0, 0, 0, 0};
        bool clipValid = true;
        for (const auto* tc : filtered) {
            if (!stateInit || tc->tint != activeTint || !sameClip(tc->clipRect, activeClip)) {
                flushVerts();
                if (!stateInit || tc->tint != activeTint) {
                    activeTint = tc->tint;
                    uploadTint(activeTint);
                }
                if (!stateInit || !sameClip(tc->clipRect, activeClip)) {
                    activeClip = tc->clipRect;
                    D3D11_RECT sc{0, 0, pixelW, pixelH};
                    clipValid = true;
                    if (activeClip.z > 0.0f && activeClip.w > 0.0f) {
                        int sx = std::clamp((int)std::floor(activeClip.x * scale), 0, pixelW);
                        int sy = std::clamp((int)std::floor(activeClip.y * scale), 0, pixelH);
                        int ex = std::clamp((int)std::ceil((activeClip.x + activeClip.z) * scale), 0, pixelW);
                        int ey = std::clamp((int)std::ceil((activeClip.y + activeClip.w) * scale), 0, pixelH);
                        if (ex <= sx || ey <= sy) clipValid = false;
                        else sc = {sx, sy, ex, ey};
                    }
                    if (clipValid) ctx->RSSetScissorRects(1, &sc);
                }
                stateInit = true;
            }
            if (!clipValid) continue;
            const auto& r = getOrRasterizeText(tc->text, tc->sizePt, tc->weight);
            float scDrawX = (tc->drawScale > 0.01f) ? tc->drawScale : 1.0f;
            float scDrawY = (tc->drawScaleY > 0.01f) ? tc->drawScaleY : scDrawX;
            float w = r.widthPt * scDrawX;
            float h = r.heightPt * scDrawY;
            float x0 = tc->x;
            if (tc->align == 1) x0 -= w * 0.5f;
            else if (tc->align == 2) x0 -= w;
            float y0 = tc->y - h * 0.5f;
            float x1 = x0 + w, y1 = y0 + h;
            float cr = tc->color.x, cg = tc->color.y, cb = tc->color.z, ca = tc->color.w;
            verts.push_back({x0, y0, r.u0, r.v0, cr, cg, cb, ca});
            verts.push_back({x1, y0, r.u1, r.v0, cr, cg, cb, ca});
            verts.push_back({x0, y1, r.u0, r.v1, cr, cg, cb, ca});
            verts.push_back({x1, y0, r.u1, r.v0, cr, cg, cb, ca});
            verts.push_back({x1, y1, r.u1, r.v1, cr, cg, cb, ca});
            verts.push_back({x0, y1, r.u0, r.v1, cr, cg, cb, ca});
        }
        flushVerts();
        D3D11_RECT full{0, 0, pixelW, pixelH};
        ctx->RSSetScissorRects(1, &full);
        unbindSRVs();
    }

    HDRFrameStats captureTexture(ID3D11Texture2D* tex, const std::string& path) {
        if (!tex) return {};
        D3D11_TEXTURE2D_DESC td{};
        tex->GetDesc(&td);
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &staging))) return {};
        ctx->CopyResource(staging.Get(), tex);

        D3D11_MAPPED_SUBRESOURCE ms{};
        if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &ms))) return {};
        int w = (int)td.Width, h = (int)td.Height;
        std::vector<uint8_t> rgba((size_t)w * h * 4);
        HDRFrameStats stats{w,h,0,0,true};
        for (int y = 0; y < h; ++y) {
            const uint16_t* srcRow = (const uint16_t*)((const uint8_t*)ms.pData + (size_t)y * ms.RowPitch);
            uint8_t* dstRow = rgba.data() + (size_t)y * w * 4;
            for (int x = 0; x < w; ++x) {
                float r = halfToFloat(srcRow[x * 4 + 0]);
                float g = halfToFloat(srcRow[x * 4 + 1]);
                float b = halfToFloat(srcRow[x * 4 + 2]);
                const float peak = std::max(r, std::max(g, b));
                stats.maxRGB = std::max(stats.maxRGB, peak);
                if (peak > 1.0f) ++stats.pixelsAboveSDR;
                dstRow[x * 4 + 0] = (uint8_t)std::clamp(r * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 1] = (uint8_t)std::clamp(g * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 2] = (uint8_t)std::clamp(b * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 3] = 255;
            }
        }
        ctx->Unmap(staging.Get(), 0);
        if (std::getenv("LG_LOG_HDR")) {
            fprintf(stderr, "[LG_HDR] %s maxRGB=%.3f\n", path.c_str(), stats.maxRGB);
        }
        if (!path.empty()) writeRGBA8PNG(path, w, h, rgba.data());
        return stats;
    }
};

MetalRenderer::MetalRenderer() : impl_(new Impl()) {}
MetalRenderer::~MetalRenderer() { delete impl_; }

bool MetalRenderer::init(void* nativeWindowHandle, float scaleFactor) {
    impl_->hwnd = static_cast<HWND>(nativeWindowHandle);
    impl_->scale = (scaleFactor > 0.0f) ? scaleFactor : 1.0f;
    impl_->textCache.clear();
    impl_->textMetrics.clear();

    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   &fl, 1, D3D11_SDK_VERSION, &impl_->device, nullptr, &impl_->ctx);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               &fl, 1, D3D11_SDK_VERSION, &impl_->device, nullptr, &impl_->ctx);
    }
    if (FAILED(hr)) {
        fprintf(stderr, "D3D11CreateDevice failed (0x%08lx)\n", (unsigned long)hr);
        return false;
    }

    // Create DXGI swapchain if windowed (detects Windows HDR automatically)
    if (impl_->hwnd) {
        ComPtr<IDXGIDevice> dxgiDev;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory4> factory;
        if (SUCCEEDED(impl_->device.As(&dxgiDev)) && SUCCEEDED(dxgiDev->GetAdapter(&adapter)) &&
            SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
            auto display = queryWindowsHDRDisplay(impl_->hwnd);
            impl_->hdrSwapchain = display.enabled;
            impl_->sdrWhiteScale = display.whiteScale;
            impl_->displayHeadroom = display.headroom;

            RECT rc{};
            GetClientRect(impl_->hwnd, &rc);
            UINT sw = std::max<UINT>(2, (UINT)(rc.right - rc.left));
            UINT sh = std::max<UINT>(2, (UINT)(rc.bottom - rc.top));
            DXGI_SWAP_CHAIN_DESC1 sd{};
            sd.Width = sw;
            sd.Height = sh;
            sd.Format = impl_->hdrSwapchain ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
            sd.SampleDesc.Count = 1;
            sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            sd.BufferCount = 2;
            sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            sd.Scaling = DXGI_SCALING_NONE;
            sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

            ComPtr<IDXGISwapChain1> sc1;
            auto createSwapchain = [&] {
                sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
                HRESULT hr = factory->CreateSwapChainForHwnd(impl_->device.Get(), impl_->hwnd, &sd, nullptr, nullptr, &sc1);
                if (FAILED(hr)) {
                    sd.Flags = 0;
                    hr = factory->CreateSwapChainForHwnd(impl_->device.Get(), impl_->hwnd, &sd, nullptr, nullptr, &sc1);
                }
                return SUCCEEDED(hr);
            };
            if (!createSwapchain()) {
                impl_->hdrSwapchain = false;
                sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                if (!createSwapchain()) return false;
            }
            impl_->swapchainFlags = sd.Flags;
            ComPtr<IDXGISwapChain2> latencySwapchain;
            if (sd.Flags && SUCCEEDED(sc1.As(&latencySwapchain)) &&
                SUCCEEDED(latencySwapchain->SetMaximumFrameLatency(1))) {
                impl_->framePacer.event = latencySwapchain->GetFrameLatencyWaitableObject();
                if (impl_->framePacer.event)
                    SetPropW(impl_->hwnd, detail::Win32FramePacer::property, &impl_->framePacer);
            }
            factory->MakeWindowAssociation(impl_->hwnd, DXGI_MWA_NO_ALT_ENTER);
            sc1.As(&impl_->swapchain);
            if (impl_->hdrSwapchain && impl_->swapchain) {
                if (FAILED(impl_->swapchain->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709))) {
                    impl_->hdrSwapchain = false;
                } else {
                    impl_->sdrWhiteScale = queryWindowsSdrWhiteScale(impl_->hwnd);
                }
            }
        }
    }

    // Compile shaders.hlsl
    std::string hlsl = loadShaderSource();
    if (hlsl.empty()) {
        fprintf(stderr, "Failed to find shaders.hlsl\n");
        return false;
    }
    auto compile = [&](const char* entry, const char* target) -> ComPtr<ID3DBlob> {
        ComPtr<ID3DBlob> blob, err;
        HRESULT chr = D3DCompile(hlsl.data(), hlsl.size(), "shaders.hlsl", nullptr, nullptr,
                                 entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
        if (FAILED(chr)) {
            fprintf(stderr, "HLSL compile error (%s): %s\n", entry,
                    err ? (const char*)err->GetBufferPointer() : "unknown");
            return nullptr;
        }
        return blob;
    };

    auto vsFullBlob = compile("fullscreen_vert", "vs_5_0");
    auto vsTextBlob = compile("text_vert",       "vs_5_0");
    auto psBgBlob   = compile("backdrop_frag",   "ps_5_0");
    auto psKdBlob   = compile("kawase_down_frag","ps_5_0");
    auto psKuBlob   = compile("kawase_up_frag",  "ps_5_0");
    auto psGlBlob   = compile("glass_frag",      "ps_5_0");
    auto psImgBlob  = compile("image_frag",      "ps_5_0");
    auto psUrBlob   = compile("ui_rect_frag",    "ps_5_0");
    auto psTxBlob   = compile("text_frag",       "ps_5_0");
    auto psBlBlob   = compile("blit_frag",       "ps_5_0");
    auto psPrBlob   = compile("present_frag",    "ps_5_0");
    if (!vsFullBlob || !vsTextBlob || !psBgBlob || !psKdBlob || !psKuBlob ||
        !psImgBlob || !psGlBlob || !psUrBlob || !psTxBlob || !psBlBlob || !psPrBlob) {
        return false;
    }

    impl_->device->CreateVertexShader(vsFullBlob->GetBufferPointer(), vsFullBlob->GetBufferSize(), nullptr, &impl_->vsFullscreen);
    impl_->device->CreateVertexShader(vsTextBlob->GetBufferPointer(), vsTextBlob->GetBufferSize(), nullptr, &impl_->vsText);
    impl_->device->CreatePixelShader(psBgBlob->GetBufferPointer(), psBgBlob->GetBufferSize(), nullptr, &impl_->psBackdrop);
    impl_->device->CreatePixelShader(psKdBlob->GetBufferPointer(), psKdBlob->GetBufferSize(), nullptr, &impl_->psKawaseDown);
    impl_->device->CreatePixelShader(psKuBlob->GetBufferPointer(), psKuBlob->GetBufferSize(), nullptr, &impl_->psKawaseUp);
    impl_->device->CreatePixelShader(psGlBlob->GetBufferPointer(), psGlBlob->GetBufferSize(), nullptr, &impl_->psGlass);
    if (FAILED(impl_->device->CreatePixelShader(psImgBlob->GetBufferPointer(), psImgBlob->GetBufferSize(),
                                               nullptr, &impl_->psImage))) return false;
    impl_->device->CreatePixelShader(psUrBlob->GetBufferPointer(), psUrBlob->GetBufferSize(), nullptr, &impl_->psUIRect);
    impl_->device->CreatePixelShader(psTxBlob->GetBufferPointer(), psTxBlob->GetBufferSize(), nullptr, &impl_->psText);
    impl_->device->CreatePixelShader(psBlBlob->GetBufferPointer(), psBlBlob->GetBufferSize(), nullptr, &impl_->psBlit);
    impl_->device->CreatePixelShader(psPrBlob->GetBufferPointer(), psPrBlob->GetBufferSize(), nullptr, &impl_->psPresent);

    D3D11_INPUT_ELEMENT_DESC ied[3] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    impl_->device->CreateInputLayout(ied, 3, vsTextBlob->GetBufferPointer(), vsTextBlob->GetBufferSize(), &impl_->textInputLayout);

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    impl_->device->CreateSamplerState(&samp, &impl_->samplerLinear);

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    impl_->device->CreateBlendState(&bd, &impl_->blendAlpha);
    bd.RenderTarget[0].BlendEnable = FALSE;
    impl_->device->CreateBlendState(&bd, &impl_->blendOpaque);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.ScissorEnable = TRUE;
    impl_->device->CreateRasterizerState(&rd, &impl_->rastScissor);
    impl_->ctx->RSSetState(impl_->rastScissor.Get());

    impl_->cbBackdrop = impl_->makeCB(sizeof(BackdropUniforms));
    impl_->cbBlur     = impl_->makeCB(sizeof(BlurParamsCB));
    impl_->cbGlass    = impl_->makeCB(sizeof(GlassCmdGPU));
    impl_->cbImage    = impl_->makeCB(sizeof(detail::ImageUniforms));
    if (!impl_->cbImage) return false;
    impl_->cbUIRect   = impl_->makeCB(sizeof(UIRectCmdGPU));
    impl_->cbText     = impl_->makeCB(sizeof(TextUniformsCB));
    impl_->cbTextTint = impl_->makeCB(sizeof(TextTintCB));
    impl_->cbPresent  = impl_->makeCB(sizeof(PresentParamsCB));

    // Dynamic R8 text/icon atlas
    D3D11_TEXTURE2D_DESC ad{};
    ad.Width = Impl::kAtlasSize;
    ad.Height = Impl::kAtlasSize;
    ad.MipLevels = 1;
    ad.ArraySize = 1;
    ad.Format = DXGI_FORMAT_R8_UNORM;
    ad.SampleDesc.Count = 1;
    ad.Usage = D3D11_USAGE_DEFAULT;
    ad.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    impl_->device->CreateTexture2D(&ad, nullptr, &impl_->atlasTex);
    impl_->device->CreateShaderResourceView(impl_->atlasTex.Get(), nullptr, &impl_->atlasSRV);

    // DirectWrite setup.
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        reinterpret_cast<IUnknown**>(impl_->dwFactory.GetAddressOf()));
    if (impl_->dwFactory) {
        impl_->dwFactory->GetGdiInterop(&impl_->dwGdiInterop);
        impl_->dwFactory->CreateRenderingParams(&impl_->dwParams);
        if (const auto* fonts = embeddedFonts()) {
            if (!impl_->loadEmbeddedFonts(*fonts)) return false;
        } else {
            ComPtr<IDWriteFontCollection> sysFonts;
            if (SUCCEEDED(impl_->dwFactory->GetSystemFontCollection(&sysFonts))) {
                UINT32 idx = 0; BOOL exists = FALSE;
                if (SUCCEEDED(sysFonts->FindFamilyName(L"Segoe UI Variable Text", &idx, &exists)) && exists) {
                    impl_->uiFontFamily = L"Segoe UI Variable Text";
                }
            }
        }
    }

    return true;
}

void MetalRenderer::resize(int pixelW, int pixelH, float scaleFactor) {
    invalidateFrame();
    if (std::fabs(impl_->scale - scaleFactor) > 0.05f && scaleFactor > 0.0f) {
        impl_->scale = scaleFactor;
        impl_->textCache.clear();
        impl_->textMetrics.clear();
        impl_->atlasX = 2; impl_->atlasY = 2; impl_->atlasRowH = 0;
    }
    impl_->rebuildTargets(pixelW, pixelH);
}

float MetalRenderer::refreshDisplayHeadroom() {
    if (!impl_->hwnd || !impl_->swapchain) return 1.0f;
    auto now = std::chrono::steady_clock::now();
    HMONITOR monitor = MonitorFromWindow(impl_->hwnd,MONITOR_DEFAULTTONEAREST);
    const bool monitorChanged = monitor != impl_->displayMonitor;
    if (monitorChanged || now - impl_->lastDisplayQuery >= std::chrono::milliseconds(750)) {
        impl_->displayMonitor = monitor;
        impl_->lastDisplayQuery = now;
        auto display = queryWindowsHDRDisplay(impl_->hwnd);
        if (display.enabled != impl_->hdrSwapchain || display.whiteScale != impl_->sdrWhiteScale ||
            monitorChanged) invalidateFrame();
        if (display.enabled != impl_->hdrSwapchain) impl_->configureSwapchain(display.enabled);
        impl_->sdrWhiteScale = display.whiteScale;
        impl_->displayHeadroom = display.enabled && impl_->hdrSwapchain ? display.headroom : 1.0f;
    }
    return impl_->displayHeadroom;
}

bool MetalRenderer::measureNextFrameHDR(HDRFrameCompletion completion) {
    if (!completion || impl_->pendingHDRCompletion) return false;
    impl_->pendingHDRCompletion = std::move(completion);
    return true;
}

bool MetalRenderer::captureNextFrameToPNG(const std::string& path) {
    impl_->pendingCapturePath = path;
    return true;
}

float MetalRenderer::measureTextWidth(const std::string& text, float sizePt, FontWeight weight) {
    return impl_->textMetrics.measure(text, sizePt, weight, [&] {
        if (!impl_->device || !impl_->ctx) return float(text.size()) * sizePt * 0.52f;
        return impl_->getOrRasterizeText(text, sizePt, weight).advancePt;
    });
}

std::string MetalRenderer::fitText(const std::string& text, float width, float sizePt, FontWeight weight) {
    return impl_->textMetrics.fit(text, width, sizePt, weight, [&](const std::string& label) {
        return measureTextWidth(label, sizePt, weight);
    });
}

TextMetricsStats MetalRenderer::textMetricsStats() const {
    return impl_->textMetrics.stats();
}

void MetalRenderer::invalidateFrame() { impl_->history.invalidate(); }

void MetalRenderer::setBehindWindowTint(Vec4 tint) {
    if (!std::isfinite(tint.x) || !std::isfinite(tint.y) || !std::isfinite(tint.z) || !std::isfinite(tint.w))
        tint = {0.0f, 0.0f, 0.0f, 0.0f};
    if (std::fabs(tint.x - impl_->behindWindowTint.x) < 0.002f &&
        std::fabs(tint.y - impl_->behindWindowTint.y) < 0.002f &&
        std::fabs(tint.z - impl_->behindWindowTint.z) < 0.002f &&
        std::fabs(tint.w - impl_->behindWindowTint.w) < 0.002f) return;
    impl_->behindWindowTint = tint;
    impl_->history.invalidate();
}

Vec4 MetalRenderer::behindWindowTint() const {
    return impl_->behindWindowTint;
}

bool MetalRenderer::hasPendingCapture() const {
    return !impl_->pendingCapturePath.empty() || bool(impl_->pendingHDRCompletion);
}

bool MetalRenderer::canReuseFrame() const {
    return impl_->history.valid() && !hasPendingCapture();
}

bool MetalRenderer::renderIfChanged(const DrawList& list) {
    // Overflow panels use intermediate targets left by this exact frame.
    const bool reusable = !hasPendingCapture() && !(list.popupTarget && list.popupTarget->popupFrame.w > 0);
    if (reusable && impl_->history.matches(list)) return false;
    impl_->inputCache.ready = reusable && impl_->history.matchesInput(list, impl_->inputCache.source);
    impl_->nextPresentImmediate = false;
    impl_->nextPresentCanSkip = !hasPendingCapture() && impl_->framePacer.event;
    if (!renderImmediate(list, false, {})) return false;
    if (reusable) impl_->history.remember(list);
    return true;
}

void MetalRenderer::render(const DrawList& list) {
    impl_->nextPresentImmediate = false;
    renderImmediate(list, false, {});
}

bool MetalRenderer::renderImmediate(const DrawList& list,
                                    bool waitForCompletion,
                                    std::function<void(bool completed)> onCompleted) {
    const bool reuseInput = std::exchange(impl_->inputCache.ready, false);
    impl_->activeListAmbientRimTint = list.ambientRimTint;
    invalidateFrame();
    bool immediatePresent = std::exchange(impl_->nextPresentImmediate, true);
    const bool canSkip = std::exchange(impl_->nextPresentCanSkip, false);
    impl_->imageCache.prune();
    if (!impl_->device || !impl_->ctx || impl_->pixelW < 2 || impl_->pixelH < 2) {
        if (onCompleted) onCompleted(false);
        return false;
    }
    float vpW = list.backdrop.viewportW;
    float vpH = list.backdrop.viewportH;
    impl_->ctx->RSSetState(impl_->rastScissor.Get());

    // In SDR the swapchain already clamps RGB to [0, 1]. Composite the
    // final layer there during normal frames to skip the full-window copy.
    RenderTarget2D displayTarget;
    if (!immediatePresent && !impl_->hdrSwapchain && impl_->backbufferRTV && !hasPendingCapture() &&
        !(list.popupTarget && list.popupTarget->popupFrame.w > 0)) {
        displayTarget.rtv = impl_->backbufferRTV;
        displayTarget.w = impl_->pixelW;
        displayTarget.h = impl_->pixelH;
    }
    auto* finalTarget = displayTarget.rtv ? &displayTarget : &impl_->finalTex;
    RenderTarget2D* current = nullptr;
    auto ui = [&](std::span<const UIRectCmdGPU> rects, std::span<const ImageCall> images,
                  std::span<const DrawList::TextCall> texts, ImageLayer level, int tier, size_t offset) {
        impl_->drawLayer(rects, images, level, {0,0,vpW,vpH}, offset);
        impl_->encodeTexts(texts, list.textTints, tier, vpW, vpH);
    };
    auto backdrop = [&](bool last, detail::GlassInput input) {
        // Overflow windows sample the unadorned backdrop, even without main glass.
        const bool preserve = list.popupTarget && list.popupTarget->popupFrame.w > 0 && list.glassMain.empty();
        current = last && !preserve ? finalTarget : &impl_->sceneTex;
        if (impl_->inputCache.begin(input, reuseInput)) return true;
        impl_->unbindSRVs();
        ID3D11RenderTargetView* rtv = current->rtv.Get();
        impl_->ctx->OMSetRenderTargets(1, &rtv, nullptr);
        impl_->ctx->OMSetBlendState(impl_->blendOpaque.Get(), nullptr, 0xFFFFFFFFu);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        impl_->updateCB(impl_->cbBackdrop.Get(), &list.backdrop, sizeof(list.backdrop));
        impl_->ctx->IASetInputLayout(nullptr);
        impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        impl_->ctx->VSSetShader(impl_->vsFullscreen.Get(), nullptr, 0);
        impl_->ctx->PSSetShader(impl_->psBackdrop.Get(), nullptr, 0);
        impl_->ctx->PSSetConstantBuffers(0, 1, impl_->cbBackdrop.GetAddressOf());
        impl_->ctx->Draw(3, 0);

        ui(list.backdropRects, list.images, list.texts, ImageLayer::Backdrop, 0, 0);
        if (preserve) {
            auto target = last ? finalTarget : &impl_->midSceneTex;
            impl_->blitTex(current->srv.Get(), target->rtv.Get(), impl_->pixelW, impl_->pixelH);
            current = target;
        }
        return false;
    };
    auto glass = [&](const std::vector<GlassCmdGPU>& layer, const detail::ToolbarFrost* frost,
                     bool popover, bool last) {
        const auto region = detail::BlurRegion::forLayer(layer, impl_->pixelW, impl_->pixelH, impl_->scale);
        if (impl_->inputCache.needsBlur(region, popover)) impl_->runBlurPyramid(*current, region, popover);
        auto other = current == &impl_->midSceneTex ? &impl_->chromeSceneTex : &impl_->midSceneTex;
        auto target = last ? finalTarget : other;
        auto scratch = last ? other : &impl_->finalTex;
        if (frost && !frost->horizontal.empty() && impl_->inputCache.needsHorizontal(frost->horizontal)) {
            ID3D11RenderTargetView* rtv = scratch->rtv.Get();
            impl_->ctx->OMSetRenderTargets(1, &rtv, nullptr);
            impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
            impl_->drawGlassCulled(frost->horizontal, *current, *current, *current);
        }
        impl_->blitTex(current->srv.Get(), target->rtv.Get(), impl_->pixelW, impl_->pixelH);
        const auto& medium = region.empty() ? *current : impl_->blurHalfB;
        const bool deep = region.deep && !region.empty();
        impl_->drawGlassCulled(layer, *current, medium, deep ? impl_->blurQuarterB : medium,
                               deep ? &impl_->blurEighthB : nullptr);
        if (frost) impl_->drawGlassCulled(frost->vertical, *current, *scratch, *current);
        current = target;
    };
    detail::compositeScene(list, backdrop, glass, ui);

    // --- Present to Swapchain (with scRGB HDR conversion when Windows HDR is active) ---
    if (impl_->swapchain && impl_->backbufferRTV) {
        impl_->unbindSRVs();
        if (!displayTarget.rtv) {
            ID3D11RenderTargetView* bbRtv = impl_->backbufferRTV.Get();
            impl_->ctx->OMSetRenderTargets(1, &bbRtv, nullptr);
            impl_->ctx->OMSetBlendState(impl_->blendOpaque.Get(), nullptr, 0xFFFFFFFFu);
            impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
            PresentParamsCB pp{impl_->hdrSwapchain ? 1.0f : 0.0f, impl_->sdrWhiteScale, 0.0f, 0.0f};
            impl_->updateCB(impl_->cbPresent.Get(), &pp, sizeof(pp));
            impl_->ctx->IASetInputLayout(nullptr);
            impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            impl_->ctx->VSSetShader(impl_->vsFullscreen.Get(), nullptr, 0);
            impl_->ctx->PSSetShader(impl_->psPresent.Get(), nullptr, 0);
            impl_->ctx->PSSetConstantBuffers(0, 1, impl_->cbPresent.GetAddressOf());
            ID3D11ShaderResourceView* finalSRV = impl_->finalTex.srv.Get();
            impl_->ctx->PSSetShaderResources(0, 1, &finalSRV);
            impl_->ctx->PSSetSamplers(0, 1, impl_->samplerLinear.GetAddressOf());
            impl_->ctx->Draw(3, 0);
            impl_->unbindSRVs();
        }
        UINT syncInterval = immediatePresent ? 0u : 1u;
        HRESULT hr = impl_->swapchain->Present(syncInterval, canSkip ? DXGI_PRESENT_DO_NOT_WAIT : 0);
        impl_->framePacer.ready = false;
        if (hr == DXGI_STATUS_OCCLUDED && !immediatePresent && !hasPendingCapture()) return false;
        if (FAILED(hr)) {
            if (onCompleted) onCompleted(false);
            return false;
        }
        if (immediatePresent) {
            impl_->ctx->Flush();
            if (waitForCompletion && impl_->hwnd && IsWindowVisible(impl_->hwnd) && !IsIconic(impl_->hwnd)) {
                DwmFlush();
            }
        }
    }

    if (!impl_->pendingCapturePath.empty() || impl_->pendingHDRCompletion) {
        auto path = std::exchange(impl_->pendingCapturePath, {});
        auto stats = impl_->captureTexture(impl_->finalTex.tex.Get(),path);
        auto complete = std::exchange(impl_->pendingHDRCompletion, {});
        if (complete) complete(stats);
    }
    if (onCompleted) onCompleted(true);
    return true;
}

void MetalRenderer::renderPopup(void* handle, const DrawList& popup) {
    HWND popupHwnd = static_cast<HWND>(handle);
    const Rect b = popup.popupFrame;
    if (!popupHwnd || !impl_->device || !impl_->ctx || b.w <= 0.0f || b.h <= 0.0f || !impl_->sceneTex.tex) return;
    int pw = std::max(2, (int)std::round(b.w * impl_->scale));
    int ph = std::max(2, (int)std::round(b.h * impl_->scale));
    if (!impl_->ensurePopupTargets(pw, ph)) return;
    impl_->activeListAmbientRimTint = popup.ambientRimTint;

    int oldW = impl_->pixelW;
    int oldH = impl_->pixelH;
    impl_->pixelW = pw;
    impl_->pixelH = ph;
    impl_->ctx->RSSetState(impl_->rastScissor.Get());

    const float clearTransparent[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    impl_->unbindSRVs();
    impl_->ctx->ClearRenderTargetView(impl_->popupTarget.rtv.Get(), clearTransparent);

    auto clip = [&](Vec4& r) {
        if (r.z > 0.0f && r.w > 0.0f) { r.x -= b.x; r.y -= b.y; }
    };
    auto translateRects = [&](std::span<const UIRectCmdGPU> src) {
        std::vector<UIRectCmdGPU> out(src.begin(), src.end());
        for (auto& r : out) {
            r.x -= b.x; r.y -= b.y;
            r.viewportW = b.w; r.viewportH = b.h;
            clip(r.clipRect);
        }
        return out;
    };
    auto translateImages = [&](std::span<const ImageCall> src) {
        std::vector<ImageCall> out(src.begin(), src.end());
        for (auto& img : out) {
            img.frame.x -= b.x; img.frame.y -= b.y;
            clip(img.style.clipRect);
        }
        return out;
    };
    auto translateTexts = [&](std::span<const DrawList::TextCall> src) {
        std::vector<DrawList::TextCall> out(src.begin(), src.end());
        for (auto& t : out) {
            t.x -= b.x; t.y -= b.y;
            clip(t.clipRect);
        }
        return out;
    };

    const int ox = (int)std::round(b.x * impl_->scale);
    const int oy = (int)std::round(b.y * impl_->scale);
    auto snapshot = [&]() {
        const float neutral = popup.backdrop.darkMode > 0.5f ? 0.14f : 0.96f;
        const float baseColor[4] = {neutral, neutral, neutral, 1.0f};
        impl_->unbindSRVs();
        impl_->ctx->ClearRenderTargetView(impl_->popupSource.rtv.Get(), baseColor);
        // Copy overlapping region from main sceneTex for live refraction/blur.
        int srcX0 = std::max(0, ox);
        int srcY0 = std::max(0, oy);
        int srcX1 = std::min(oldW, ox + pw);
        int srcY1 = std::min(oldH, oy + ph);
        if (srcX1 > srcX0 && srcY1 > srcY0) {
            D3D11_BOX box{};
            box.left = (UINT)srcX0;
            box.top = (UINT)srcY0;
            box.right = (UINT)srcX1;
            box.bottom = (UINT)srcY1;
            box.front = 0;
            box.back = 1;
            impl_->ctx->CopySubresourceRegion(impl_->popupSource.tex.Get(), 0,
                                              (UINT)(srcX0 - ox), (UINT)(srcY0 - oy), 0,
                                              impl_->sceneTex.tex.Get(), 0, &box);
        }
        // Alpha-blend current popupTarget content onto popupSource for stacked glass layers.
        ID3D11RenderTargetView* srcRtv = impl_->popupSource.rtv.Get();
        impl_->ctx->OMSetRenderTargets(1, &srcRtv, nullptr);
        impl_->ctx->OMSetBlendState(impl_->blendAlpha.Get(), nullptr, 0xFFFFFFFFu);
        impl_->bindFullViewport(pw, ph);
        impl_->ctx->IASetInputLayout(nullptr);
        impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        impl_->ctx->VSSetShader(impl_->vsFullscreen.Get(), nullptr, 0);
        impl_->ctx->PSSetShader(impl_->psBlit.Get(), nullptr, 0);
        ID3D11ShaderResourceView* targetSrv = impl_->popupTarget.srv.Get();
        impl_->ctx->PSSetShaderResources(0, 1, &targetSrv);
        impl_->ctx->PSSetSamplers(0, 1, impl_->samplerLinear.GetAddressOf());
        impl_->ctx->Draw(3, 0);
        impl_->unbindSRVs();
        impl_->runPopupBlurPyramid(impl_->popupSource);
        ID3D11RenderTargetView* dstRtv = impl_->popupTarget.rtv.Get();
        impl_->ctx->OMSetRenderTargets(1, &dstRtv, nullptr);
        impl_->bindFullViewport(pw, ph);
    };

    auto drawGlassSpan = [&](std::span<const GlassCmdGPU> commands) {
        if (commands.empty()) return;
        for (auto& batch : detail::splitIntoDepthLayers(commands)) {
            snapshot();
            for (auto& g : batch) {
                g.viewportW = b.w; g.viewportH = b.h;
                g.pointerX -= b.x; g.pointerY -= b.y;
                clip(g.clipRect);
                uint32_t count = std::min<uint32_t>(g.shapeCount, kMaxShapesPerGroup);
                for (uint32_t j = 0; j < count; ++j) {
                    g.shapes[j].cx -= b.x;
                    g.shapes[j].cy -= b.y;
                }
            }
            impl_->drawGlassCulled(batch, impl_->popupSource, impl_->popupBlurHalfB, impl_->popupBlurQuarterB);
        }
    };

    auto allImages = translateImages(popup.images);
    auto allTexts = translateTexts(popup.texts);

    ID3D11RenderTargetView* targetRtv = impl_->popupTarget.rtv.Get();
    impl_->ctx->OMSetRenderTargets(1, &targetRtv, nullptr);
    impl_->bindFullViewport(pw, ph);

    drawGlassSpan(popup.glassMain);
    auto mainRects = translateRects(popup.uiMainRects);
    if (!mainRects.empty() || !allImages.empty()) {
        impl_->ctx->OMSetRenderTargets(1, &targetRtv, nullptr);
        impl_->bindFullViewport(pw, ph);
        impl_->drawLayer(mainRects, allImages, ImageLayer::Main, {0, 0, b.w, b.h});
    }
    impl_->encodeTexts(allTexts, popup.textTints, 1, b.w, b.h, {b.x, b.y});

    auto passes = detail::overlayPasses(popup, detail::splitIntoDepthLayers);
    for (const auto& pass : passes) {
        if (!pass.glass.empty()) {
            snapshot();
            std::vector<GlassCmdGPU> shifted = pass.glass;
            for (auto& g : shifted) {
                g.viewportW = b.w; g.viewportH = b.h;
                g.pointerX -= b.x; g.pointerY -= b.y;
                clip(g.clipRect);
                uint32_t count = std::min<uint32_t>(g.shapeCount, kMaxShapesPerGroup);
                for (uint32_t j = 0; j < count; ++j) {
                    g.shapes[j].cx -= b.x;
                    g.shapes[j].cy -= b.y;
                }
            }
            impl_->drawGlassCulled(shifted, impl_->popupSource, impl_->popupBlurHalfB, impl_->popupBlurQuarterB);
        }
        auto ovRects = translateRects(pass.rects);
        auto ovImages = translateImages(pass.images);
        auto ovTexts = translateTexts(pass.texts);
        impl_->ctx->OMSetRenderTargets(1, &targetRtv, nullptr);
        impl_->bindFullViewport(pw, ph);
        if (!ovRects.empty() || !ovImages.empty())
            impl_->drawLayer(ovRects, ovImages, ImageLayer::Overlay, {0, 0, b.w, b.h}, pass.rectOffset);
        impl_->encodeTexts(ovTexts, popup.textTints, 2, b.w, b.h, {b.x, b.y});
    }

    impl_->unbindSRVs();
    impl_->ctx->CopyResource(impl_->popupStaging.Get(), impl_->popupTarget.tex.Get());
    D3D11_MAPPED_SUBRESOURCE ms{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->popupStaging.Get(), 0, D3D11_MAP_READ, 0, &ms))) {
        uint8_t* dstBase = static_cast<uint8_t*>(impl_->popupDibBits);
        for (int y = 0; y < ph; ++y) {
            const uint16_t* srcRow = (const uint16_t*)((const uint8_t*)ms.pData + (size_t)y * ms.RowPitch);
            uint8_t* dstRow = dstBase + (size_t)y * pw * 4;
            for (int x = 0; x < pw; ++x) {
                float r = std::clamp(halfToFloat(srcRow[x * 4 + 0]), 0.0f, 1.0f);
                float g = std::clamp(halfToFloat(srcRow[x * 4 + 1]), 0.0f, 1.0f);
                float bl = std::clamp(halfToFloat(srcRow[x * 4 + 2]), 0.0f, 1.0f);
                float a = std::clamp(halfToFloat(srcRow[x * 4 + 3]), 0.0f, 1.0f);
                // UpdateLayeredWindow requires premultiplied BGRA8.
                dstRow[x * 4 + 0] = (uint8_t)std::clamp(bl * a * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 1] = (uint8_t)std::clamp(g  * a * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 2] = (uint8_t)std::clamp(r  * a * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 3] = (uint8_t)std::clamp(a * 255.0f + 0.5f, 0.0f, 255.0f);
            }
        }
        impl_->ctx->Unmap(impl_->popupStaging.Get(), 0);

        RECT wr{};
        GetWindowRect(popupHwnd, &wr);
        POINT ptDst{wr.left, wr.top};
        SIZE sz{pw, ph};
        POINT ptSrc{0, 0};
        BLENDFUNCTION blend{};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;
        HDC screenDC = GetDC(nullptr);
        UpdateLayeredWindow(popupHwnd, screenDC, &ptDst, &sz, impl_->popupMemDC, &ptSrc, 0, &blend, ULW_ALPHA);
        if (screenDC) ReleaseDC(nullptr, screenDC);
    }

    impl_->pixelW = oldW;
    impl_->pixelH = oldH;
}

} // namespace lg
#endif

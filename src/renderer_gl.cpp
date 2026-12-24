#if defined(__linux__)
#include "renderer.hpp"
#include "text_metrics.hpp"
#include "image_renderer.inl"
#include "frame_history.hpp"
#include <png.h>
#ifdef LG_USE_LIBJPEG
#include <jpeglib.h>
#include <csetjmp>
#endif
#ifdef LG_USE_LIBWEBP
#include <webp/decode.h>
#endif
#ifdef LG_USE_GDK_PIXBUF
#include <gdk-pixbuf/gdk-pixbuf.h>
#endif
#include "sf_icons.hpp"
#include "png_writer.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glx.h>
// X11/X.h (pulled in by glx.h) defines None/Success/Status/Bool as macros; undefine them so C++ enums compile cleanly.
#ifdef None
#undef None
#endif

#include <ft2build.h>
#ifdef LG_EMBED_SAFARIUM_FONTS
#include "safarium_ui_fonts.hpp"
#endif
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace lg {

namespace {

#ifdef LG_USE_LIBJPEG
struct JpegErrorMgr {
    jpeg_error_mgr pub;
    jmp_buf env;
};
void jpegErrorExit(j_common_ptr cinfo) {
    auto* err = reinterpret_cast<JpegErrorMgr*>(cinfo->err);
    longjmp(err->env, 1);
}
Image loadJPEG(std::span<const uint8_t> encoded) {
    jpeg_decompress_struct cinfo{};
    JpegErrorMgr jerr{};
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpegErrorExit;
    if (setjmp(jerr.env)) {
        jpeg_destroy_decompress(&cinfo);
        return {};
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, encoded.data(), static_cast<unsigned long>(encoded.size()));
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return {};
    }
#ifdef JCS_EXT_RGBA
    cinfo.out_color_space = JCS_EXT_RGBA;
    const int wantComp = 4;
#else
    cinfo.out_color_space = JCS_RGB;
    const int wantComp = 3;
#endif
    jpeg_start_decompress(&cinfo);
    const size_t w = cinfo.output_width;
    const size_t h = cinfo.output_height;
    if (!detail::validImageSize(w, h)) {
        jpeg_destroy_decompress(&cinfo);
        return {};
    }
    std::vector<uint8_t> rgba(w * h * 4u);
    if (wantComp == 4) {
        while (cinfo.output_scanline < cinfo.output_height) {
            JSAMPROW row = rgba.data() + static_cast<size_t>(cinfo.output_scanline) * w * 4u;
            jpeg_read_scanlines(&cinfo, &row, 1);
        }
    } else {
        std::vector<uint8_t> rowBuf(w * 3u);
        while (cinfo.output_scanline < cinfo.output_height) {
            const size_t y = cinfo.output_scanline;
            JSAMPROW row = rowBuf.data();
            jpeg_read_scanlines(&cinfo, &row, 1);
            uint8_t* dst = rgba.data() + y * w * 4u;
            for (size_t x = 0; x < w; ++x) {
                dst[x * 4 + 0] = rowBuf[x * 3 + 0];
                dst[x * 4 + 1] = rowBuf[x * 3 + 1];
                dst[x * 4 + 2] = rowBuf[x * 3 + 2];
                dst[x * 4 + 3] = 255;
            }
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    return Image::fromPixels(static_cast<int>(w), static_cast<int>(h), rgba, PixelFormat::PremultipliedRGBA8);
}
#endif

#ifdef LG_USE_LIBWEBP
Image loadWebP(std::span<const uint8_t> encoded) {
    int w = 0, h = 0;
    if (!WebPGetInfo(encoded.data(), encoded.size(), &w, &h) ||
        !detail::validImageSize(static_cast<size_t>(w), static_cast<size_t>(h))) {
        return {};
    }
    std::vector<uint8_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    if (!WebPDecodeRGBAInto(encoded.data(), encoded.size(), rgba.data(), rgba.size(), w * 4)) {
        return {};
    }
    return Image::fromPixels(w, h, rgba, PixelFormat::RGBA8);
}
#endif

#ifdef LG_USE_GDK_PIXBUF
Image loadWithPixbuf(std::span<const uint8_t> encoded) {
    GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
    if (!loader) return {};
    GError* err = nullptr;
    gboolean ok = gdk_pixbuf_loader_write(loader, encoded.data(), encoded.size(), &err);
    if (err) { g_error_free(err); err = nullptr; }
    gboolean closed = gdk_pixbuf_loader_close(loader, &err);
    if (err) { g_error_free(err); err = nullptr; }
    Image result;
    if (ok && closed) {
        if (GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(loader)) {
            const int w = gdk_pixbuf_get_width(pb);
            const int h = gdk_pixbuf_get_height(pb);
            const int ch = gdk_pixbuf_get_n_channels(pb);
            const int stride = gdk_pixbuf_get_rowstride(pb);
            const guchar* src = gdk_pixbuf_get_pixels(pb);
            if (src && (ch == 3 || ch == 4) && detail::validImageSize(static_cast<size_t>(w), static_cast<size_t>(h))) {
                std::vector<uint8_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
                for (int y = 0; y < h; ++y) {
                    const uint8_t* srow = src + static_cast<size_t>(y) * static_cast<size_t>(stride);
                    uint8_t* drow = rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
                    if (ch == 4) {
                        std::memcpy(drow, srow, static_cast<size_t>(w) * 4u);
                    } else {
                        for (int x = 0; x < w; ++x) {
                            drow[x * 4 + 0] = srow[x * 3 + 0];
                            drow[x * 4 + 1] = srow[x * 3 + 1];
                            drow[x * 4 + 2] = srow[x * 3 + 2];
                            drow[x * 4 + 3] = 255;
                        }
                    }
                }
                result = Image::fromPixels(w, h, rgba, ch == 4 ? PixelFormat::RGBA8 : PixelFormat::PremultipliedRGBA8);
            }
        }
    }
    g_object_unref(loader);
    return result;
}
#endif

} // namespace

Image loadImage(std::span<const uint8_t> encoded) {
    if (encoded.empty() || encoded.size() > 128u * 1024 * 1024) return {};

    // Fast path: PNG
    if (encoded.size() >= 8 && encoded[0] == 0x89 && encoded[1] == 0x50 &&
        encoded[2] == 0x4E && encoded[3] == 0x47) {
        png_image info{};
        info.version = PNG_IMAGE_VERSION;
        struct Free { png_image* image; ~Free() { png_image_free(image); } } cleanup{&info};
        if (png_image_begin_read_from_memory(&info, encoded.data(), encoded.size()) &&
            detail::validImageSize(info.width, info.height)) {
            info.format = PNG_FORMAT_RGBA;
            std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(info));
            if (png_image_finish_read(&info, nullptr, pixels.data(), 0, nullptr)) {
                return Image::fromPixels(info.width, info.height, pixels);
            }
        }
    }

#ifdef LG_USE_LIBJPEG
    if (encoded.size() >= 3 && encoded[0] == 0xFF && encoded[1] == 0xD8 && encoded[2] == 0xFF) {
        if (Image img = loadJPEG(encoded)) return img;
    }
#endif

#ifdef LG_USE_LIBWEBP
    if (encoded.size() >= 12 && std::memcmp(encoded.data(), "RIFF", 4) == 0 &&
        std::memcmp(encoded.data() + 8, "WEBP", 4) == 0) {
        if (Image img = loadWebP(encoded)) return img;
    }
#endif

#ifdef LG_USE_GDK_PIXBUF
    if (Image img = loadWithPixbuf(encoded)) return img;
#endif

    // Final PNG fallback for non-standard headers
    png_image info{};
    info.version = PNG_IMAGE_VERSION;
    struct Free { png_image* image; ~Free() { png_image_free(image); } } cleanup{&info};
    if (!png_image_begin_read_from_memory(&info, encoded.data(), encoded.size()) ||
        !detail::validImageSize(info.width, info.height)) return {};
    info.format = PNG_FORMAT_RGBA;
    std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(info));
    if (!png_image_finish_read(&info, nullptr, pixels.data(), 0, nullptr)) return {};
    return Image::fromPixels(info.width, info.height, pixels);
}

namespace {

// Minimal GL 3.3 Core function table loaded dynamically via glXGetProcAddressARB (zero external loader deps)
struct GLProcs {
    PFNGLGENFRAMEBUFFERSPROC         GenFramebuffers = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC      DeleteFramebuffers = nullptr;
    PFNGLBINDFRAMEBUFFERPROC         BindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC    FramebufferTexture2D = nullptr;
    PFNGLBLITFRAMEBUFFERPROC         BlitFramebuffer = nullptr;
    PFNGLGENVERTEXARRAYSPROC         GenVertexArrays = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC      DeleteVertexArrays = nullptr;
    PFNGLBINDVERTEXARRAYPROC         BindVertexArray = nullptr;
    PFNGLGENBUFFERSPROC              GenBuffers = nullptr;
    PFNGLDELETEBUFFERSPROC           DeleteBuffers = nullptr;
    PFNGLBINDBUFFERPROC              BindBuffer = nullptr;
    PFNGLBUFFERDATAPROC              BufferData = nullptr;
    PFNGLBUFFERSUBDATAPROC           BufferSubData = nullptr;
    PFNGLBINDBUFFERBASEPROC          BindBufferBase = nullptr;
    PFNGLBINDBUFFERRANGEPROC         BindBufferRange = nullptr;
    PFNGLMAPBUFFERRANGEPROC          MapBufferRange = nullptr;
    PFNGLUNMAPBUFFERPROC             UnmapBuffer = nullptr;
    PFNGLCREATESHADERPROC            CreateShader = nullptr;
    PFNGLDELETESHADERPROC            DeleteShader = nullptr;
    PFNGLSHADERSOURCEPROC            ShaderSource = nullptr;
    PFNGLCOMPILESHADERPROC           CompileShader = nullptr;
    PFNGLGETSHADERIVPROC             GetShaderiv = nullptr;
    PFNGLGETSHADERINFOLOGPROC        GetShaderInfoLog = nullptr;
    PFNGLCREATEPROGRAMPROC           CreateProgram = nullptr;
    PFNGLDELETEPROGRAMPROC           DeleteProgram = nullptr;
    PFNGLATTACHSHADERPROC            AttachShader = nullptr;
    PFNGLLINKPROGRAMPROC             LinkProgram = nullptr;
    PFNGLGETPROGRAMIVPROC            GetProgramiv = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC       GetProgramInfoLog = nullptr;
    PFNGLUSEPROGRAMPROC              UseProgram = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC      GetUniformLocation = nullptr;
    PFNGLGETUNIFORMBLOCKINDEXPROC    GetUniformBlockIndex = nullptr;
    PFNGLUNIFORMBLOCKBINDINGPROC     UniformBlockBinding = nullptr;
    PFNGLUNIFORM1IPROC               Uniform1i = nullptr;
    PFNGLUNIFORM4FPROC               Uniform4f = nullptr;
    PFNGLACTIVETEXTUREPROC           ActiveTexture = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC     VertexAttribPointer = nullptr;
    PFNGLBLENDFUNCSEPARATEPROC       BlendFuncSeparate = nullptr;

    template <typename T>
    static bool loadOne(T& fn, const char* name) {
        fn = reinterpret_cast<T>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name)));
        return fn != nullptr;
    }

    bool load() {
        bool ok = true;
        ok &= loadOne(GenFramebuffers,         "glGenFramebuffers");
        ok &= loadOne(DeleteFramebuffers,      "glDeleteFramebuffers");
        ok &= loadOne(BindFramebuffer,         "glBindFramebuffer");
        ok &= loadOne(FramebufferTexture2D,    "glFramebufferTexture2D");
        loadOne(BlitFramebuffer,               "glBlitFramebuffer");
        ok &= loadOne(GenVertexArrays,         "glGenVertexArrays");
        ok &= loadOne(DeleteVertexArrays,      "glDeleteVertexArrays");
        ok &= loadOne(BindVertexArray,         "glBindVertexArray");
        ok &= loadOne(GenBuffers,              "glGenBuffers");
        ok &= loadOne(DeleteBuffers,           "glDeleteBuffers");
        ok &= loadOne(BindBuffer,              "glBindBuffer");
        ok &= loadOne(BufferData,              "glBufferData");
        ok &= loadOne(BufferSubData,           "glBufferSubData");
        ok &= loadOne(BindBufferBase,          "glBindBufferBase");
        ok &= loadOne(BindBufferRange,         "glBindBufferRange");
        loadOne(MapBufferRange,                "glMapBufferRange");
        loadOne(UnmapBuffer,                   "glUnmapBuffer");
        ok &= loadOne(CreateShader,            "glCreateShader");
        ok &= loadOne(DeleteShader,            "glDeleteShader");
        ok &= loadOne(ShaderSource,            "glShaderSource");
        ok &= loadOne(CompileShader,           "glCompileShader");
        ok &= loadOne(GetShaderiv,             "glGetShaderiv");
        ok &= loadOne(GetShaderInfoLog,        "glGetShaderInfoLog");
        ok &= loadOne(CreateProgram,           "glCreateProgram");
        ok &= loadOne(DeleteProgram,           "glDeleteProgram");
        ok &= loadOne(AttachShader,            "glAttachShader");
        ok &= loadOne(LinkProgram,             "glLinkProgram");
        ok &= loadOne(GetProgramiv,            "glGetProgramiv");
        ok &= loadOne(GetProgramInfoLog,       "glGetProgramInfoLog");
        ok &= loadOne(UseProgram,              "glUseProgram");
        ok &= loadOne(GetUniformLocation,      "glGetUniformLocation");
        ok &= loadOne(GetUniformBlockIndex,    "glGetUniformBlockIndex");
        ok &= loadOne(UniformBlockBinding,     "glUniformBlockBinding");
        ok &= loadOne(Uniform1i,               "glUniform1i");
        ok &= loadOne(Uniform4f,               "glUniform4f");
        ok &= loadOne(ActiveTexture,           "glActiveTexture");
        ok &= loadOne(EnableVertexAttribArray, "glEnableVertexAttribArray");
        ok &= loadOne(VertexAttribPointer,     "glVertexAttribPointer");
        ok &= loadOne(BlendFuncSeparate,       "glBlendFuncSeparate");
        return ok;
    }
};

std::unordered_map<std::string, std::string> loadShaderSections() {
    char exeBuf[4096]{};
    ssize_t n = readlink("/proc/self/exe", exeBuf, sizeof(exeBuf) - 1);
    std::filesystem::path exeDir = (n > 0) ? std::filesystem::path(std::string(exeBuf, (size_t)n)).parent_path()
                                           : std::filesystem::current_path();
    std::vector<std::filesystem::path> candidates = {
        exeDir / "shaders.glsl",
        exeDir / "src" / "shaders.glsl",
        exeDir.parent_path() / "src" / "shaders.glsl",
        std::filesystem::path("src/shaders.glsl"),
        std::filesystem::path("shaders.glsl"),
    };
    std::string raw;
    for (const auto& p : candidates) {
        std::ifstream ifs(p);
        if (ifs) {
            std::ostringstream oss;
            oss << ifs.rdbuf();
            raw = oss.str();
            break;
        }
    }
    std::unordered_map<std::string, std::string> map;
    if (raw.empty()) return map;

    std::istringstream iss(raw);
    std::string line, curName, curBuf;
    const std::string prefix = "// === SHADER: ";
    while (std::getline(iss, line)) {
        if (line.rfind(prefix, 0) == 0) {
            if (!curName.empty()) map[curName] = curBuf;
            size_t endPos = line.find(" ===", prefix.size());
            curName = (endPos != std::string::npos) ? line.substr(prefix.size(), endPos - prefix.size()) : "";
            curBuf.clear();
        } else if (!curName.empty()) {
            curBuf += line;
            curBuf.push_back('\n');
        }
    }
    if (!curName.empty()) map[curName] = curBuf;
    return map;
}

#ifndef LG_EMBED_SAFARIUM_FONTS
std::string findFontPath(int fcWeight) {
    FcPattern* pat = FcPatternCreate();
    FcPatternAddString(pat, FC_FAMILY, reinterpret_cast<const FcChar8*>("sans-serif"));
    FcPatternAddInteger(pat, FC_WEIGHT, fcWeight);
    FcConfigSubstitute(nullptr, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res = FcResultNoMatch;
    FcPattern* match = FcFontMatch(nullptr, pat, &res);
    std::string path;
    if (match) {
        FcChar8* file = nullptr;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            path = reinterpret_cast<const char*>(file);
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    return path;
}
#endif

std::vector<uint32_t> decodeUTF8(const std::string& s) {
    std::vector<uint32_t> cps;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { cps.push_back(c); i += 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cps.push_back(((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F));
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cps.push_back(((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F));
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cps.push_back(((c & 0x07) << 18) | (((unsigned char)s[i + 1] & 0x3F) << 12) |
                          (((unsigned char)s[i + 2] & 0x3F) << 6) | ((unsigned char)s[i + 3] & 0x3F));
            i += 4;
        } else {
            ++i;
        }
    }
    return cps;
}

struct FBO2D {
    GLuint fbo = 0;
    GLuint tex = 0;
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

struct BlurParamsUBO { float texelSizeX, texelSizeY, offset, pad0; };
struct TextUniformsUBO { float viewportW, viewportH, pad0, pad1; };
struct alignas(16) WindowPresentUBO {
    float winW, winH;
    float contentX, contentY;
    float contentW, contentH;
    float cornerRadius, hasShadow;
    float windowActive, darkMode;
    float pad0, pad1;
};

} // namespace

struct MetalRenderer::Impl {
    GLProcs gl;
    bool headless = false;

    GLuint vaoEmpty = 0;
    GLuint vaoText = 0;

    // Stall-free per-frame streaming UBO arena and streaming text VBO
    GLuint uboStream = 0;
    size_t uboCap = 0;
    size_t uboCursor = 0;
    size_t uboAlign = 256;

    GLuint vboText = 0;
    size_t vboTextCap = 0;
    size_t vboTextCursor = 0;

    GLuint progBackdrop = 0;
    GLuint progKawaseDown = 0;
    GLuint progKawaseUp = 0;
    GLuint progGlass = 0;
    GLuint progUIRect = 0;
    GLuint progText = 0;
    GLuint progBlit = 0;
    GLuint progWindowPresent = 0;

    GLint locBgDesktopRect = -1;
    GLint locBgDesktopCrop = -1;
    GLint locBgHasDesktop  = -1;

    FBO2D sceneRT, midSceneRT, chromeSceneRT, finalRT;
    FBO2D blurHalfA, blurHalfB, blurQuarterA, blurQuarterB;
    FBO2D blurEighthA, blurEighthB, blurSixteenthA, blurSixteenthB;
    FBO2D popupTargetRT, popupSourceRT;
    FBO2D popupBlurHalfA, popupBlurHalfB, popupBlurQuarterA, popupBlurQuarterB;
    FBO2D popupBlurEighthA, popupBlurEighthB, popupBlurSixteenthA, popupBlurSixteenthB;

    // Pre-blurred desktop wallpaper for Start Page BehindWindowBlur backdrop
    GLuint desktopRawTex = 0;
    FBO2D desktopBlurA, desktopBlurB, desktopBlurC, desktopBlurD;
    int desktopImgW = 0, desktopImgH = 0;
    uint64_t desktopImgRev = 0;
    Vec4 desktopUVRect{0.0f, 0.0f, 1.0f, 1.0f};
    bool hasDesktopBlur = false;
    bool lastUsedBehindWindowBlur = false;

    detail::FrameHistory history;
    detail::GlassInputCache inputCache;
    detail::GlassSlice lastSlice{};
    detail::FrameHistory popupHistory;
    Rect lastPopupFrame{};
    uint64_t sceneVersion = 0;
    uint64_t lastPopupSceneVersion = 0;
    bool hasRenderedFinal = false;

    MetalRenderer::WindowFrameVisual frameVisual{};
    bool presentDirty = true;

    static constexpr int kAtlasSize = 2048;
    GLuint atlasTex = 0;
    int atlasX = 2, atlasY = 2, atlasRowH = 0;
    std::unordered_map<TextRunKey, CachedTextRun, TextRunKeyHash> textCache;
    detail::TextMetricsCache textMetrics;

    FT_Library ftLib = nullptr;
    FT_Face ftFaces[4]{nullptr, nullptr, nullptr, nullptr};
    FT_Face symbolFace = nullptr;

    int pixelW = 0;
    int pixelH = 0;
    float scale = 2.0f;
    std::string pendingCapturePath;
    HDRFrameCompletion pendingHDRCompletion;

    size_t alignUp(size_t n) const {
        return (n + uboAlign - 1) & ~(uboAlign - 1);
    }

    void beginFrameStreams() {
        // Orphan the entire streaming UBO & VBO once per frame so GPU draws never stall on previous frames.
        if (uboStream) {
            if (uboCap < 512 * 1024) uboCap = 512 * 1024;
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboStream);
            gl.BufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)uboCap, nullptr, GL_STREAM_DRAW);
            uboCursor = 0;
        }
        if (vboText) {
            if (vboTextCap < 256 * 1024) vboTextCap = 256 * 1024;
            gl.BindBuffer(GL_ARRAY_BUFFER, vboText);
            gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vboTextCap, nullptr, GL_STREAM_DRAW);
            vboTextCursor = 0;
        }
    }

    size_t allocUniformBytes(size_t bytes) {
        size_t stride = alignUp(bytes);
        if (uboCursor + stride > uboCap) {
            uboCap = std::max(uboCap * 2, std::max<size_t>(512 * 1024, stride * 64));
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboStream);
            gl.BufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)uboCap, nullptr, GL_STREAM_DRAW);
            uboCursor = 0;
        }
        size_t off = uboCursor;
        uboCursor += stride;
        return off;
    }

    void bindUniformData(const void* data, size_t size) {
        gl.BindBuffer(GL_UNIFORM_BUFFER, uboStream);
        size_t off = allocUniformBytes(size);
        if (gl.MapBufferRange && gl.UnmapBuffer) {
            if (void* dst = gl.MapBufferRange(GL_UNIFORM_BUFFER, (GLintptr)off, (GLsizeiptr)size,
                                              GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) {
                std::memcpy(dst, data, size);
                gl.UnmapBuffer(GL_UNIFORM_BUFFER);
            } else {
                gl.BufferSubData(GL_UNIFORM_BUFFER, (GLintptr)off, (GLsizeiptr)size, data);
            }
        } else {
            gl.BufferSubData(GL_UNIFORM_BUFFER, (GLintptr)off, (GLsizeiptr)size, data);
        }
        gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, uboStream, (GLintptr)off, (GLsizeiptr)size);
    }

    template <typename T>
    size_t uploadUniformArray(std::span<const T> items, size_t& outStride) {
        outStride = alignUp(sizeof(T));
        const size_t total = items.size() * outStride;
        gl.BindBuffer(GL_UNIFORM_BUFFER, uboStream);
        size_t baseOff = allocUniformBytes(total);
        if (gl.MapBufferRange && gl.UnmapBuffer) {
            if (void* dst = gl.MapBufferRange(GL_UNIFORM_BUFFER, (GLintptr)baseOff, (GLsizeiptr)total,
                                              GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) {
                auto* out = static_cast<uint8_t*>(dst);
                for (size_t i = 0; i < items.size(); ++i) {
                    std::memcpy(out + i * outStride, &items[i], sizeof(T));
                }
                gl.UnmapBuffer(GL_UNIFORM_BUFFER);
                return baseOff;
            }
        }
        std::vector<uint8_t> tmp(total, 0);
        for (size_t i = 0; i < items.size(); ++i) {
            std::memcpy(tmp.data() + i * outStride, &items[i], sizeof(T));
        }
        gl.BufferSubData(GL_UNIFORM_BUFFER, (GLintptr)baseOff, (GLsizeiptr)total, tmp.data());
        return baseOff;
    }

    void destroyFBO(FBO2D& r) {
        if (r.fbo) { gl.DeleteFramebuffers(1, &r.fbo); r.fbo = 0; }
        if (r.tex) { glDeleteTextures(1, &r.tex); r.tex = 0; }
        r.w = r.h = 0;
    }

    FBO2D makeFBO(int w, int h, GLenum internalFmt = GL_RGBA16F, GLenum type = GL_HALF_FLOAT) {
        FBO2D r;
        r.w = std::max(1, w);
        r.h = std::max(1, h);
        glGenTextures(1, &r.tex);
        glBindTexture(GL_TEXTURE_2D, r.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internalFmt, r.w, r.h, 0, GL_RGBA, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.GenFramebuffers(1, &r.fbo);
        gl.BindFramebuffer(GL_FRAMEBUFFER, r.fbo);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r.tex, 0);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        return r;
    }

    void destroyDesktopTargets() {
        if (desktopRawTex) { glDeleteTextures(1, &desktopRawTex); desktopRawTex = 0; }
        destroyFBO(desktopBlurA);
        destroyFBO(desktopBlurB);
        destroyFBO(desktopBlurC);
        destroyFBO(desktopBlurD);
        hasDesktopBlur = false;
        desktopImgW = desktopImgH = 0;
        desktopImgRev = 0;
    }

    void destroyPopupTargets() {
        destroyFBO(popupTargetRT); destroyFBO(popupSourceRT);
        destroyFBO(popupBlurHalfA); destroyFBO(popupBlurHalfB);
        destroyFBO(popupBlurQuarterA); destroyFBO(popupBlurQuarterB);
        destroyFBO(popupBlurEighthA); destroyFBO(popupBlurEighthB);
        destroyFBO(popupBlurSixteenthA); destroyFBO(popupBlurSixteenthB);
        popupHistory.invalidate();
    }

    void destroyAllTargets() {
        destroyFBO(sceneRT); destroyFBO(midSceneRT); destroyFBO(chromeSceneRT); destroyFBO(finalRT);
        destroyFBO(blurHalfA); destroyFBO(blurHalfB); destroyFBO(blurQuarterA); destroyFBO(blurQuarterB);
        destroyFBO(blurEighthA); destroyFBO(blurEighthB); destroyFBO(blurSixteenthA); destroyFBO(blurSixteenthB);
        destroyPopupTargets();
        history.invalidate();
        inputCache = {};
        hasRenderedFinal = false;
        presentDirty = true;
    }

    bool ensurePopupTargets(int pw, int ph) {
        pw = std::max(2, pw);
        ph = std::max(2, ph);
        if (popupTargetRT.w != pw || popupTargetRT.h != ph || !popupTargetRT.fbo) {
            destroyPopupTargets();
            popupTargetRT       = makeFBO(pw, ph);
            popupSourceRT       = makeFBO(pw, ph);
            popupBlurHalfA      = makeFBO(pw / 2, ph / 2);
            popupBlurHalfB      = makeFBO(pw / 2, ph / 2);
            popupBlurQuarterA   = makeFBO(pw / 4, ph / 4);
            popupBlurQuarterB   = makeFBO(pw / 4, ph / 4);
            popupBlurEighthA    = makeFBO(pw / 8, ph / 8);
            popupBlurEighthB    = makeFBO(pw / 8, ph / 8);
            popupBlurSixteenthA = makeFBO(pw / 16, ph / 16);
            popupBlurSixteenthB = makeFBO(pw / 16, ph / 16);
        }
        return popupTargetRT.fbo != 0 && popupSourceRT.fbo != 0;
    }

    void rebuildTargets(int pw, int ph) {
        if (pixelW == std::max(2, pw) && pixelH == std::max(2, ph) && finalRT.fbo != 0) return;
        destroyAllTargets();
        pixelW = std::max(2, pw);
        pixelH = std::max(2, ph);
        sceneRT        = makeFBO(pixelW, pixelH);
        midSceneRT     = makeFBO(pixelW, pixelH);
        chromeSceneRT  = makeFBO(pixelW, pixelH);
        finalRT        = makeFBO(pixelW, pixelH);
        blurHalfA      = makeFBO(pixelW / 2, pixelH / 2);
        blurHalfB      = makeFBO(pixelW / 2, pixelH / 2);
        blurQuarterA   = makeFBO(pixelW / 4, pixelH / 4);
        blurQuarterB   = makeFBO(pixelW / 4, pixelH / 4);
        blurEighthA    = makeFBO(pixelW / 8, pixelH / 8);
        blurEighthB    = makeFBO(pixelW / 8, pixelH / 8);
        blurSixteenthA = makeFBO(pixelW / 16, pixelH / 16);
        blurSixteenthB = makeFBO(pixelW / 16, pixelH / 16);
    }

    GLuint compileShader(GLenum type, const std::string& src, const char* name) {
        GLuint s = gl.CreateShader(type);
        const char* ptr = src.c_str();
        gl.ShaderSource(s, 1, &ptr, nullptr);
        gl.CompileShader(s);
        GLint ok = 0;
        gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048]{};
            gl.GetShaderInfoLog(s, sizeof(log), nullptr, log);
            fprintf(stderr, "GLSL compile error (%s): %s\n", name, log);
            gl.DeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint linkProgram(GLuint vs, GLuint fs, const char* name) {
        if (!vs || !fs) return 0;
        GLuint p = gl.CreateProgram();
        gl.AttachShader(p, vs);
        gl.AttachShader(p, fs);
        gl.LinkProgram(p);
        GLint ok = 0;
        gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048]{};
            gl.GetProgramInfoLog(p, sizeof(log), nullptr, log);
            fprintf(stderr, "GLSL link error (%s): %s\n", name, log);
            gl.DeleteProgram(p);
            return 0;
        }
        return p;
    }

    void bindFullViewport(int w, int h) {
        glViewport(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
    }

    void blitRT(const FBO2D& src, GLuint dstFBO, int w, int h) {
        if (dstFBO != 0 && gl.BlitFramebuffer && src.w == w && src.h == h) {
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, src.fbo);
            gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFBO);
            glDisable(GL_SCISSOR_TEST);
            gl.BlitFramebuffer(0, 0, src.w, src.h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            gl.BindFramebuffer(GL_FRAMEBUFFER, dstFBO);
            glViewport(0, 0, w, h);
            return;
        }
        gl.BindFramebuffer(GL_FRAMEBUFFER, dstFBO);
        glDisable(GL_BLEND);
        bindFullViewport(w, h);
        gl.UseProgram(progBlit);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src.tex);
        gl.BindVertexArray(vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    void presentFinalToScreen() {
        if (headless || !finalRT.tex || pixelW < 2 || pixelH < 2) return;
        const int totalW = pixelW + frameVisual.padLeftPx + frameVisual.padRightPx;
        const int totalH = pixelH + frameVisual.padTopPx + frameVisual.padBottomPx;
        const bool useWindowShader = progWindowPresent != 0 &&
            (frameVisual.hasShadow || frameVisual.cornerRadiusPt > 0.5f ||
             frameVisual.padLeftPx > 0 || frameVisual.padRightPx > 0 ||
             frameVisual.padTopPx > 0 || frameVisual.padBottomPx > 0);
        if (!useWindowShader) {
            blitRT(finalRT, 0, totalW, totalH);
            presentDirty = false;
            return;
        }
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_BLEND);
        bindFullViewport(totalW, totalH);
        gl.UseProgram(progWindowPresent);
        WindowPresentUBO u{};
        u.winW = (float)totalW / scale;
        u.winH = (float)totalH / scale;
        u.contentX = (float)frameVisual.padLeftPx / scale;
        u.contentY = (float)frameVisual.padTopPx / scale;
        u.contentW = (float)pixelW / scale;
        u.contentH = (float)pixelH / scale;
        u.cornerRadius = frameVisual.cornerRadiusPt;
        u.hasShadow = frameVisual.hasShadow ? 1.0f : 0.0f;
        u.windowActive = frameVisual.windowActive ? 1.0f : 0.0f;
        u.darkMode = frameVisual.darkMode ? 1.0f : 0.0f;
        bindUniformData(&u, sizeof(u));
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, finalRT.tex);
        gl.BindVertexArray(vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        presentDirty = false;
    }

    void rebuildDesktopBlur(const Image& wallpaper) {
        if (!wallpaper || wallpaper.width() < 2 || wallpaper.height() < 2) {
            destroyDesktopTargets();
            return;
        }
        if (hasDesktopBlur && desktopImgRev == wallpaper.revision() &&
            desktopImgW == wallpaper.width() && desktopImgH == wallpaper.height()) {
            return;
        }
        const bool bgra = wallpaper.hasNativeBGRAStorage();
        const auto px = bgra ? wallpaper.bgraPixels() : wallpaper.pixels();
        if (px.empty()) return;

        const int iw = wallpaper.width();
        const int ih = wallpaper.height();
        if (!desktopRawTex) glGenTextures(1, &desktopRawTex);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, desktopRawTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, iw, ih, 0, bgra ? GL_BGRA : GL_RGBA, GL_UNSIGNED_BYTE, px.data());

        // Pre-blur ONCE into a compact 4-stage Kawase pyramid (smooth macOS BehindWindowBlur equivalent).
        const int maxDim = 512;
        const float ratio = std::min(1.0f, float(maxDim) / float(std::max(iw, ih)));
        const int bw = std::max(32, (int)std::round(iw * ratio));
        const int bh = std::max(32, (int)std::round(ih * ratio));
        destroyFBO(desktopBlurA);
        destroyFBO(desktopBlurB);
        destroyFBO(desktopBlurC);
        destroyFBO(desktopBlurD);
        desktopBlurA = makeFBO(bw, bh, GL_RGBA8, GL_UNSIGNED_BYTE);
        desktopBlurB = makeFBO(std::max(16, bw / 2), std::max(16, bh / 2), GL_RGBA8, GL_UNSIGNED_BYTE);
        desktopBlurC = makeFBO(std::max(8, bw / 4), std::max(8, bh / 4), GL_RGBA8, GL_UNSIGNED_BYTE);
        desktopBlurD = makeFBO(std::max(16, bw / 2), std::max(16, bh / 2), GL_RGBA8, GL_UNSIGNED_BYTE);

        auto blurPass = [&](GLuint prog, GLuint srcTex, int srcW, int srcH, const FBO2D& dst, float offset) {
            gl.BindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
            glDisable(GL_BLEND);
            bindFullViewport(dst.w, dst.h);
            gl.UseProgram(prog);
            BlurParamsUBO bp{1.0f / (float)srcW, 1.0f / (float)srcH, offset, 0.0f};
            bindUniformData(&bp, sizeof(bp));
            gl.ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, srcTex);
            gl.BindVertexArray(vaoEmpty);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        };

        blurPass(progKawaseDown, desktopRawTex,     iw,             ih,             desktopBlurA, 2.0f);
        blurPass(progKawaseDown, desktopBlurA.tex,  desktopBlurA.w, desktopBlurA.h, desktopBlurB, 2.5f);
        blurPass(progKawaseDown, desktopBlurB.tex,  desktopBlurB.w, desktopBlurB.h, desktopBlurC, 3.0f);
        blurPass(progKawaseUp,   desktopBlurC.tex,  desktopBlurC.w, desktopBlurC.h, desktopBlurD, 2.5f);
        blurPass(progKawaseDown, desktopBlurD.tex,  desktopBlurD.w, desktopBlurD.h, desktopBlurC, 2.5f);
        blurPass(progKawaseUp,   desktopBlurC.tex,  desktopBlurC.w, desktopBlurC.h, desktopBlurD, 2.2f);
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);

        desktopImgW = iw;
        desktopImgH = ih;
        desktopImgRev = wallpaper.revision();
        hasDesktopBlur = (desktopBlurD.tex != 0);
        if (lastUsedBehindWindowBlur) {
            history.invalidate();
            inputCache = {};
        }
    }

    void runBlurPyramid(const FBO2D& src, detail::BlurRegion region, bool popover) {
        const detail::BlurPlan plan(pixelW, pixelH, scale, region, popover, false);
        const auto steps = plan.steps();
        if (steps.empty()) return;
        const FBO2D* textures[] = {&src, &blurHalfA, &blurHalfB, &blurQuarterA, &blurQuarterB,
                                  &blurEighthA, &blurEighthB, &blurSixteenthA, &blurSixteenthB};
        std::vector<BlurParamsUBO> params;
        params.reserve(steps.size());
        for (const auto& p : steps) {
            const auto& inRT = *textures[p.src];
            params.push_back({1.f / inRT.w, 1.f / inRT.h, p.offset, 0.f});
        }
        size_t stride = 0;
        const size_t baseOff = uploadUniformArray<BlurParamsUBO>(params, stride);

        glDisable(GL_BLEND);
        glEnable(GL_SCISSOR_TEST);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.BindVertexArray(vaoEmpty);
        for (size_t i = 0; i < steps.size(); ++i) {
            const auto& p = steps[i];
            const auto& inRT = *textures[p.src];
            const auto& outRT = *textures[p.dst];
            gl.BindFramebuffer(GL_FRAMEBUFFER, outRT.fbo);
            glViewport(0, 0, outRT.w, outRT.h);
            gl.UseProgram(p.up ? progKawaseUp : progKawaseDown);
            gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, uboStream, (GLintptr)(baseOff + i * stride), sizeof(BlurParamsUBO));
            glBindTexture(GL_TEXTURE_2D, inRT.tex);
            p.drawRegions([&](int x0, int y0, int x1, int y1) {
                glScissor(x0, outRT.h - y1, x1 - x0, y1 - y0);
                glDrawArrays(GL_TRIANGLES, 0, 3);
            });
        }
        glDisable(GL_SCISSOR_TEST);
    }

    void runPopupBlurPyramid(const FBO2D& src, detail::BlurRegion region, bool popover) {
        const detail::BlurPlan plan(src.w, src.h, scale, region, popover, false);
        const auto steps = plan.steps();
        if (steps.empty()) return;
        const FBO2D* textures[] = {&src, &popupBlurHalfA, &popupBlurHalfB, &popupBlurQuarterA, &popupBlurQuarterB,
                                   &popupBlurEighthA, &popupBlurEighthB, &popupBlurSixteenthA, &popupBlurSixteenthB};
        std::vector<BlurParamsUBO> params;
        params.reserve(steps.size());
        for (const auto& p : steps) {
            const auto& inRT = *textures[p.src];
            params.push_back({1.f / inRT.w, 1.f / inRT.h, p.offset, 0.f});
        }
        size_t stride = 0;
        const size_t baseOff = uploadUniformArray<BlurParamsUBO>(params, stride);

        glDisable(GL_BLEND);
        glEnable(GL_SCISSOR_TEST);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.BindVertexArray(vaoEmpty);
        for (size_t i = 0; i < steps.size(); ++i) {
            const auto& p = steps[i];
            const auto& inRT = *textures[p.src];
            const auto& outRT = *textures[p.dst];
            gl.BindFramebuffer(GL_FRAMEBUFFER, outRT.fbo);
            glViewport(0, 0, outRT.w, outRT.h);
            gl.UseProgram(p.up ? progKawaseUp : progKawaseDown);
            gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, uboStream, (GLintptr)(baseOff + i * stride), sizeof(BlurParamsUBO));
            glBindTexture(GL_TEXTURE_2D, inRT.tex);
            p.drawRegions([&](int x0, int y0, int x1, int y1) {
                glScissor(x0, outRT.h - y1, x1 - x0, y1 - y0);
                glDrawArrays(GL_TRIANGLES, 0, 3);
            });
        }
        glDisable(GL_SCISSOR_TEST);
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
        glEnable(GL_SCISSOR_TEST);
        glScissor(sx0, pixelH - sy1, sx1 - sx0, sy1 - sy0);
        return true;
    }

    struct ImageTexture {
        GLuint id = 0;
        int w = 0, h = 0;
        ~ImageTexture() { if (id) glDeleteTextures(1, &id); }
    };
    detail::ImageCache<ImageTexture> imageCache;
    GLuint progImage = 0;

    void drawImage(const Image& image, const detail::ImageUniforms& u) {
        auto r = u.frame;
        if (!setScissorBounds(r.x, r.y, r.x + r.z, r.y + r.w, u.clipRect)) return;
        gl.ActiveTexture(GL_TEXTURE0);
        auto texture = imageCache.get(image, [&](ImageTexture& tex, const detail::ImageData& data) {
            const GLenum srcFmt = data.bgraStorage ? GL_BGRA : GL_RGBA;
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            if (!tex.id || tex.w != data.width || tex.h != data.height) {
                if (!tex.id) {
                    glGenTextures(1, &tex.id);
                    if (!tex.id) return false;
                }
                glBindTexture(GL_TEXTURE_2D, tex.id);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, data.width, data.height, 0, srcFmt, GL_UNSIGNED_BYTE, data.pixels.data());
                tex.w = data.width;
                tex.h = data.height;
            } else {
                glBindTexture(GL_TEXTURE_2D, tex.id);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, data.width, data.height, srcFmt, GL_UNSIGNED_BYTE, data.pixels.data());
            }
            return true;
        });
        if (texture) {
            glEnable(GL_BLEND);
            gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            gl.UseProgram(progImage);
            glBindTexture(GL_TEXTURE_2D, texture->id);
            bindUniformData(&u, sizeof(u));
            gl.BindVertexArray(vaoEmpty);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    void drawLayer(std::span<const UIRectCmdGPU> rects,
                   std::span<const ImageCall> images, ImageLayer layer, Rect viewport, size_t rectOffset = 0) {
        detail::drawLayer(rects, images, layer, viewport,
            [&](auto batch) { drawUIRectsCulled(batch); },
            [&](const Image& image, const detail::ImageUniforms& u) { drawImage(image, u); }, rectOffset);
    }

    void drawUIRectsCulled(std::span<const UIRectCmdGPU> rects) {
        if (rects.empty()) return;
        size_t stride = 0;
        const size_t baseOff = uploadUniformArray<UIRectCmdGPU>(rects, stride);
        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progUIRect);
        gl.BindVertexArray(vaoEmpty);
        for (size_t i = 0; i < rects.size(); ++i) {
            const auto& u = rects[i];
            float pad = std::max({u.shadowBlur * 2.1f + std::fabs(u.shadowOffsetY) + 6.0f, u.borderWidth + 5.0f, 6.0f});
            if (!setScissorBounds(u.x - pad, u.y - pad, u.x + u.w + pad, u.y + u.h + pad, u.clipRect)) continue;
            gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, uboStream, (GLintptr)(baseOff + i * stride), sizeof(UIRectCmdGPU));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    void drawGlassCulled(const std::vector<GlassCmdGPU>& cmds,
                         const FBO2D& sharp, const FBO2D& blurMed, const FBO2D& blurHeavy) {
        if (cmds.empty()) return;
        size_t stride = 0;
        const size_t baseOff = uploadUniformArray<GlassCmdGPU>(cmds, stride);
        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progGlass);
        gl.ActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sharp.tex);
        gl.ActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, blurMed.tex);
        gl.ActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, blurHeavy.tex);
        gl.BindVertexArray(vaoEmpty);
        for (size_t i = 0; i < cmds.size(); ++i) {
            const auto& g = cmds[i];
            const auto b = detail::metalRasterBounds(g, pixelW, pixelH, scale);
            if (!setScissorBounds(b.x0, b.y0, b.x1, b.y1, g.clipRect)) continue;
            gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, uboStream, (GLintptr)(baseOff + i * stride), sizeof(GlassCmdGPU));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_SCISSOR_TEST);
    }


    void clearAtlasTexture() {
        if (!atlasTex) return;
        std::vector<uint8_t> zeros((size_t)kAtlasSize * kAtlasSize, 0);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlasTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kAtlasSize, kAtlasSize, GL_RED, GL_UNSIGNED_BYTE, zeros.data());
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
            clearAtlasTexture();
        }
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlasTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, atlasX, atlasY, pw, ph, GL_RED, GL_UNSIGNED_BYTE, alpha);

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

        if (text.size() > 3 && (text.compare(0, 3, "sf:") == 0 || text.compare(0, 3, "lg:") == 0)) {
            std::vector<uint8_t> alpha;
            int pw = 0, ph = 0;
            sficons::rasterizeSymbol(text.substr(3), sizePt, scale, alpha, pw, ph, text.compare(0, 3, "sf:") == 0);
            CachedTextRun run = uploadAtlasBitmap(alpha.data(), pw, ph, (float)pw / scale);
            return textCache.emplace(key, run).first->second;
        }

        FT_Face primary = ftFaces[(int)weight] ? ftFaces[(int)weight] : ftFaces[0];
        if (!primary) {
            CachedTextRun empty{};
            return textCache.emplace(key, empty).first->second;
        }

        int pxSize = std::max(8, (int)std::round(sizePt * scale));
        FT_Set_Pixel_Sizes(primary, 0, (FT_UInt)pxSize);
        if (symbolFace) FT_Set_Pixel_Sizes(symbolFace, 0, (FT_UInt)pxSize);

        auto cps = decodeUTF8(text);
        int ascPx = (int)(primary->size->metrics.ascender >> 6);
        int descPx = (int)(-(primary->size->metrics.descender >> 6));
        if (ascPx <= 0) ascPx = pxSize;
        if (descPx <= 0) descPx = std::max(2, pxSize / 4);

        int penX = 0;
        int minX = 0, maxX = 0;
        FT_UInt prevGlyph = 0;
        FT_Face previousFace = nullptr;
        auto loadGlyph = [&](uint32_t cp) {
            FT_Face face = primary;
            FT_UInt gi = FT_Get_Char_Index(primary, cp);
            if (!gi && symbolFace) {
                gi = FT_Get_Char_Index(symbolFace, cp);
                if (gi) face = symbolFace;
            }
            if (face == previousFace && prevGlyph && gi && FT_HAS_KERNING(face)) {
                FT_Vector kern{};
                FT_Get_Kerning(face, prevGlyph, gi, FT_KERNING_DEFAULT, &kern);
                penX += (int)(kern.x >> 6);
            }
            previousFace = face;
            prevGlyph = gi;
            return FT_Load_Glyph(face, gi, FT_LOAD_RENDER) == 0 ? face : nullptr;
        };
        for (uint32_t cp : cps) {
            if (auto face = loadGlyph(cp)) {
                int gx0 = penX + face->glyph->bitmap_left;
                int gx1 = gx0 + (int)face->glyph->bitmap.width;
                minX = std::min(minX, gx0);
                maxX = std::max(maxX, gx1);
                penX += (int)(face->glyph->advance.x >> 6);
            }
        }

        int pad = 2;
        int pw = std::clamp(std::max(penX, maxX) - std::min(0, minX) + pad * 2, 4, kAtlasSize - 8);
        int ph = std::clamp(ascPx + descPx + pad * 2, 4, 512);
        std::vector<uint8_t> alpha((size_t)pw * ph, 0);

        penX = pad - std::min(0, minX);
        int baseY = pad + ascPx;
        prevGlyph = 0;
        previousFace = nullptr;
        for (uint32_t cp : cps) {
            if (auto face = loadGlyph(cp)) {
                const FT_Bitmap& bm = face->glyph->bitmap;
                int dstX0 = penX + face->glyph->bitmap_left;
                int dstY0 = baseY - face->glyph->bitmap_top;
                for (unsigned int by = 0; by < bm.rows; ++by) {
                    int dy = dstY0 + (int)by;
                    if (dy < 0 || dy >= ph) continue;
                    const uint8_t* srcRow = bm.buffer + (size_t)by * std::abs(bm.pitch);
                    for (unsigned int bx = 0; bx < bm.width; ++bx) {
                        int dx = dstX0 + (int)bx;
                        if (dx < 0 || dx >= pw) continue;
                        uint8_t& d = alpha[(size_t)dy * pw + dx];
                        d = std::max(d, srcRow[bx]);
                    }
                }
                penX += (int)(face->glyph->advance.x >> 6);
            }
        }
        CachedTextRun run = uploadAtlasBitmap(alpha.data(), pw, ph, (float)std::max(penX - pad, 0) / scale);
        return textCache.emplace(key, run).first->second;
    }

    void encodeTexts(std::span<const DrawList::TextCall> texts, int tier, float vpW, float vpH) {
        struct Run {
            Vec4 clip;
            size_t firstVert;
            size_t vertCount;
        };
        std::vector<TextVertexGPU> verts;
        std::vector<Run> runs;
        verts.reserve(texts.size() * 6);

        auto sameClip = [](const Vec4& a, const Vec4& b) {
            const bool aClip = a.z > 0.0f && a.w > 0.0f;
            const bool bClip = b.z > 0.0f && b.w > 0.0f;
            if (!aClip && !bClip) return true;
            if (aClip != bClip) return false;
            return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
        };

        for (const auto& tc : texts) {
            if (tc.tier != tier || tc.text.empty()) continue;
            const auto& r = getOrRasterizeText(tc.text, tc.sizePt, tc.weight);
            float scDraw = (tc.drawScale > 0.01f) ? tc.drawScale : 1.0f;
            float w = r.widthPt * scDraw;
            float h = r.heightPt * scDraw;
            float x0 = tc.x;
            if (tc.align == 1) x0 -= w * 0.5f;
            else if (tc.align == 2) x0 -= w;
            float y0 = tc.y - h * 0.5f;
            if (tc.snapToPixels && std::fabs(scDraw - 1.0f) < 0.001f && scale > 0.0f) {
                x0 = std::round(x0 * scale) / scale;
                y0 = std::round(y0 * scale) / scale;
            }
            float x1 = x0 + w, y1 = y0 + h;
            float cr = tc.color.x, cg = tc.color.y, cb = tc.color.z, ca = tc.color.w;

            const Vec4 clip = (tc.clipRect.z > 0.0f && tc.clipRect.w > 0.0f) ? tc.clipRect : Vec4{0, 0, 0, 0};
            if (runs.empty() || !sameClip(runs.back().clip, clip)) {
                runs.push_back({clip, verts.size(), 0});
            }
            verts.push_back({x0, y0, r.u0, r.v0, cr, cg, cb, ca});
            verts.push_back({x1, y0, r.u1, r.v0, cr, cg, cb, ca});
            verts.push_back({x0, y1, r.u0, r.v1, cr, cg, cb, ca});
            verts.push_back({x1, y0, r.u1, r.v0, cr, cg, cb, ca});
            verts.push_back({x1, y1, r.u1, r.v1, cr, cg, cb, ca});
            verts.push_back({x0, y1, r.u0, r.v1, cr, cg, cb, ca});
            runs.back().vertCount += 6;
        }
        if (verts.empty()) return;

        // Upload entire tier vertex array into streaming VBO in one unsynchronized write.
        const size_t bytes = verts.size() * sizeof(TextVertexGPU);
        const size_t stride = sizeof(TextVertexGPU);
        gl.BindBuffer(GL_ARRAY_BUFFER, vboText);
        if (vboTextCursor + bytes > vboTextCap) {
            vboTextCap = std::max(vboTextCap * 2, std::max<size_t>(256 * 1024, bytes * 2));
            gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vboTextCap, nullptr, GL_STREAM_DRAW);
            vboTextCursor = 0;
        }
        const size_t baseByte = vboTextCursor;
        const GLint baseVert = (GLint)(baseByte / stride);
        vboTextCursor += bytes;
        if (gl.MapBufferRange && gl.UnmapBuffer) {
            if (void* dst = gl.MapBufferRange(GL_ARRAY_BUFFER, (GLintptr)baseByte, (GLsizeiptr)bytes,
                                              GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) {
                std::memcpy(dst, verts.data(), bytes);
                gl.UnmapBuffer(GL_ARRAY_BUFFER);
            } else {
                gl.BufferSubData(GL_ARRAY_BUFFER, (GLintptr)baseByte, (GLsizeiptr)bytes, verts.data());
            }
        } else {
            gl.BufferSubData(GL_ARRAY_BUFFER, (GLintptr)baseByte, (GLsizeiptr)bytes, verts.data());
        }

        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progText);
        TextUniformsUBO tu{vpW, vpH, 0.0f, 0.0f};
        bindUniformData(&tu, sizeof(tu));
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlasTex);
        gl.BindVertexArray(vaoText);

        for (const auto& run : runs) {
            if (run.clip.z > 0.0f && run.clip.w > 0.0f) {
                if (!setScissorBounds(run.clip.x, run.clip.y, run.clip.x + run.clip.z, run.clip.y + run.clip.w, {0, 0, 0, 0}))
                    continue;
            } else {
                glDisable(GL_SCISSOR_TEST);
            }
            glDrawArrays(GL_TRIANGLES, baseVert + (GLint)run.firstVert, (GLsizei)run.vertCount);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    HDRFrameStats captureFinal(const std::string& path) {
        if (!finalRT.fbo || pixelW <= 0 || pixelH <= 0) return {};
        gl.BindFramebuffer(GL_FRAMEBUFFER, finalRT.fbo);
        std::vector<float> fp((size_t)pixelW * pixelH * 4);
        glReadPixels(0, 0, pixelW, pixelH, GL_RGBA, GL_FLOAT, fp.data());
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);

        std::vector<uint8_t> rgba((size_t)pixelW * pixelH * 4);
        HDRFrameStats stats{pixelW, pixelH, 0, 0, true};
        for (int y = 0; y < pixelH; ++y) {
            const float* srcRow = fp.data() + (size_t)(pixelH - 1 - y) * pixelW * 4;
            uint8_t* dstRow = rgba.data() + (size_t)y * pixelW * 4;
            for (int x = 0; x < pixelW; ++x) {
                float r = srcRow[x * 4 + 0];
                float g = srcRow[x * 4 + 1];
                float b = srcRow[x * 4 + 2];
                const float peak = std::max(r, std::max(g, b));
                stats.maxRGB = std::max(stats.maxRGB, peak);
                if (peak > 1.0f) ++stats.pixelsAboveSDR;
                dstRow[x * 4 + 0] = (uint8_t)std::clamp(r * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 1] = (uint8_t)std::clamp(g * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 2] = (uint8_t)std::clamp(b * 255.0f + 0.5f, 0.0f, 255.0f);
                dstRow[x * 4 + 3] = 255;
            }
        }
        if (std::getenv("LG_LOG_HDR")) {
            fprintf(stderr, "[LG_HDR] %s maxRGB=%.3f\n", path.c_str(), stats.maxRGB);
        }
        if (!path.empty()) writeRGBA8PNG(path, pixelW, pixelH, rgba.data());
        return stats;
    }

    ~Impl() {
        if (uboStream) gl.DeleteBuffers(1, &uboStream);
        if (vboText) gl.DeleteBuffers(1, &vboText);
        if (vaoEmpty) gl.DeleteVertexArrays(1, &vaoEmpty);
        if (vaoText) gl.DeleteVertexArrays(1, &vaoText);
        for (GLuint p : {progBackdrop, progKawaseDown, progKawaseUp, progGlass,
                         progImage, progUIRect, progText, progBlit, progWindowPresent}) {
            if (p) gl.DeleteProgram(p);
        }
        destroyDesktopTargets();
        destroyAllTargets();
        if (atlasTex) glDeleteTextures(1, &atlasTex);
        for (int i = 0; i < 4; ++i) if (ftFaces[i]) FT_Done_Face(ftFaces[i]);
        if (symbolFace) FT_Done_Face(symbolFace);
        if (ftLib) FT_Done_FreeType(ftLib);
    }
};

MetalRenderer::MetalRenderer() : impl_(new Impl()) {}
MetalRenderer::~MetalRenderer() { delete impl_; }

bool MetalRenderer::init(void* nativeContextFlag, float scaleFactor) {
    impl_->headless = (nativeContextFlag == nullptr);
    impl_->scale = (scaleFactor > 0.0f) ? scaleFactor : 1.0f;
    impl_->textCache.clear();
    impl_->textMetrics.clear();
    if (!impl_->gl.load()) {
        fprintf(stderr, "Failed to load OpenGL 3.3 Core functions\n");
        return false;
    }

    GLint align = 256;
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &align);
    impl_->uboAlign = std::max<size_t>(16, (size_t)align);

    auto sections = loadShaderSections();
    if (sections.empty()) {
        fprintf(stderr, "Failed to find shaders.glsl\n");
        return false;
    }

    auto& gl = impl_->gl;
    GLuint vsFull = impl_->compileShader(GL_VERTEX_SHADER,   sections["fullscreen_vert"],  "fullscreen_vert");
    GLuint vsText = impl_->compileShader(GL_VERTEX_SHADER,   sections["text_vert"],        "text_vert");
    GLuint fsBg   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["backdrop_frag"],    "backdrop_frag");
    GLuint fsKd   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["kawase_down_frag"], "kawase_down_frag");
    GLuint fsKu   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["kawase_up_frag"],   "kawase_up_frag");
    GLuint fsGl   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["glass_frag"],       "glass_frag");
    GLuint fsImg  = impl_->compileShader(GL_FRAGMENT_SHADER, sections["image_frag"],       "image_frag");
    GLuint fsUr   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["ui_rect_frag"],     "ui_rect_frag");
    GLuint fsTx   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["text_frag"],        "text_frag");
    GLuint fsBl   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["blit_frag"],        "blit_frag");
    GLuint fsWp   = sections.count("window_present_frag")
                  ? impl_->compileShader(GL_FRAGMENT_SHADER, sections["window_present_frag"], "window_present_frag") : 0;

    impl_->progBackdrop          = impl_->linkProgram(vsFull, fsBg, "backdrop");
    impl_->progKawaseDown        = impl_->linkProgram(vsFull, fsKd, "kawase_down");
    impl_->progKawaseUp          = impl_->linkProgram(vsFull, fsKu, "kawase_up");
    impl_->progGlass             = impl_->linkProgram(vsFull, fsGl, "glass");
    impl_->progImage             = impl_->linkProgram(vsFull, fsImg, "image");
    impl_->progUIRect            = impl_->linkProgram(vsFull, fsUr, "ui_rect");
    impl_->progText              = impl_->linkProgram(vsText, fsTx, "text");
    impl_->progBlit              = impl_->linkProgram(vsFull, fsBl, "blit");
    if (fsWp) impl_->progWindowPresent     = impl_->linkProgram(vsFull, fsWp, "window_present");

    GLuint shaders[] = {vsFull, vsText, fsBg, fsKd, fsKu, fsGl, fsImg, fsUr, fsTx, fsBl, fsWp};
    for (GLuint s : shaders) if (s) gl.DeleteShader(s);

    if (!impl_->progBackdrop || !impl_->progKawaseDown || !impl_->progKawaseUp ||
        !impl_->progGlass || !impl_->progImage || !impl_->progUIRect || !impl_->progText || !impl_->progBlit) {
        return false;
    }

    auto bindUBO = [&](GLuint prog, const char* blockName) {
        if (!prog) return;
        GLuint idx = gl.GetUniformBlockIndex(prog, blockName);
        if (idx != GL_INVALID_INDEX) gl.UniformBlockBinding(prog, idx, 0);
    };
    bindUBO(impl_->progBackdrop,          "BackdropUniforms");
    bindUBO(impl_->progKawaseDown,        "BlurParams");
    bindUBO(impl_->progKawaseUp,          "BlurParams");
    bindUBO(impl_->progGlass,             "GlassCmdGPU");
    bindUBO(impl_->progImage,             "ImageUniforms");
    bindUBO(impl_->progUIRect,            "UIRectCmdGPU");
    bindUBO(impl_->progText,              "TextUniforms");
    bindUBO(impl_->progWindowPresent,     "WindowPresentUniforms");

    auto setTexUnit = [&](GLuint prog, const char* name, int unit) {
        if (!prog) return;
        gl.UseProgram(prog);
        GLint loc = gl.GetUniformLocation(prog, name);
        if (loc >= 0) gl.Uniform1i(loc, unit);
    };
    setTexUnit(impl_->progBackdrop,          "desktopBlurTex", 0);
    setTexUnit(impl_->progKawaseDown,        "srcTex", 0);
    setTexUnit(impl_->progKawaseUp,          "srcTex", 0);
    setTexUnit(impl_->progBlit,              "srcTex", 0);
    setTexUnit(impl_->progWindowPresent,     "srcTex", 0);
    setTexUnit(impl_->progImage,             "pixels", 0);
    setTexUnit(impl_->progText,              "atlasTex", 0);
    setTexUnit(impl_->progGlass,             "sharpTex", 0);
    setTexUnit(impl_->progGlass,             "blurMedTex", 1);
    setTexUnit(impl_->progGlass,             "blurHeavyTex", 2);

    impl_->locBgDesktopRect = gl.GetUniformLocation(impl_->progBackdrop, "uDesktopRect");
    impl_->locBgDesktopCrop = gl.GetUniformLocation(impl_->progBackdrop, "uDesktopCrop");
    impl_->locBgHasDesktop  = gl.GetUniformLocation(impl_->progBackdrop, "uHasDesktop");

    gl.GenVertexArrays(1, &impl_->vaoEmpty);
    gl.GenVertexArrays(1, &impl_->vaoText);
    gl.GenBuffers(1, &impl_->vboText);
    gl.BindVertexArray(impl_->vaoText);
    gl.BindBuffer(GL_ARRAY_BUFFER, impl_->vboText);
    impl_->vboTextCap = 256 * 1024;
    gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)impl_->vboTextCap, nullptr, GL_STREAM_DRAW);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)0);
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)8);
    gl.EnableVertexAttribArray(2);
    gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)16);
    gl.BindVertexArray(0);

    gl.GenBuffers(1, &impl_->uboStream);
    impl_->uboCap = 512 * 1024;
    gl.BindBuffer(GL_UNIFORM_BUFFER, impl_->uboStream);
    gl.BufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)impl_->uboCap, nullptr, GL_STREAM_DRAW);

    glGenTextures(1, &impl_->atlasTex);
    gl.ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, impl_->atlasTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    {
        std::vector<uint8_t> zeros((size_t)Impl::kAtlasSize * Impl::kAtlasSize, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, Impl::kAtlasSize, Impl::kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE, zeros.data());
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (FT_Init_FreeType(&impl_->ftLib) == 0) {
#ifdef LG_EMBED_SAFARIUM_FONTS
        using namespace embedded_font;
        const std::span<const unsigned char> fonts[] = {
            Inter_Regular_otf, Inter_Medium_otf, Inter_SemiBold_otf, Inter_Bold_otf, NotoSansSymbols2_Regular_ttf
        };
        for (int i = 0; i < 5; ++i) {
            auto* face = i < 4 ? &impl_->ftFaces[i] : &impl_->symbolFace;
            if (FT_New_Memory_Face(impl_->ftLib, fonts[i].data(), FT_Long(fonts[i].size()), 0, face) != 0)
                return false;
        }
#else
        FcInit();
        const int weights[4] = {FC_WEIGHT_REGULAR, FC_WEIGHT_MEDIUM, FC_WEIGHT_DEMIBOLD, FC_WEIGHT_BOLD};
        for (int i = 0; i < 4; ++i) {
            std::string fp = findFontPath(weights[i]);
            if (!fp.empty()) FT_New_Face(impl_->ftLib, fp.c_str(), 0, &impl_->ftFaces[i]);
        }
#endif
    }

    return true;
}

void MetalRenderer::resize(int pixelW, int pixelH, float scaleFactor) {
    if (std::fabs(impl_->scale - scaleFactor) > 0.05f && scaleFactor > 0.0f) {
        impl_->scale = scaleFactor;
        impl_->textCache.clear();
        impl_->textMetrics.clear();
        impl_->atlasX = 2; impl_->atlasY = 2; impl_->atlasRowH = 0;
        impl_->clearAtlasTexture();
    }
    impl_->rebuildTargets(pixelW, pixelH);
}

void MetalRenderer::invalidateFrame() {
    impl_->history.invalidate();
    impl_->inputCache = {};
    impl_->presentDirty = true;
}

bool MetalRenderer::canReuseFrame() const {
    return impl_->history.valid() && !hasPendingCapture() && !impl_->presentDirty;
}

void MetalRenderer::setWindowFrameVisual(const WindowFrameVisual& visual) {
    if (impl_->frameVisual == visual) return;
    impl_->frameVisual = visual;
    impl_->presentDirty = true;
}

void MetalRenderer::setDesktopBackdrop(const Image& wallpaper, Vec4 screenUVRect) {
    impl_->desktopUVRect = screenUVRect;
    impl_->rebuildDesktopBlur(wallpaper);
}

void MetalRenderer::setDesktopBackdropRect(Vec4 screenUVRect) {
    if (std::fabs(impl_->desktopUVRect.x - screenUVRect.x) < 1e-4f &&
        std::fabs(impl_->desktopUVRect.y - screenUVRect.y) < 1e-4f &&
        std::fabs(impl_->desktopUVRect.z - screenUVRect.z) < 1e-4f &&
        std::fabs(impl_->desktopUVRect.w - screenUVRect.w) < 1e-4f) {
        return;
    }
    impl_->desktopUVRect = screenUVRect;
    if (impl_->lastUsedBehindWindowBlur) {
        impl_->history.invalidate();
        impl_->inputCache = {};
    }
}

void MetalRenderer::invalidatePopupFrame() {
    impl_->popupHistory.invalidate();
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

bool MetalRenderer::hasPendingCapture() const {
    return !impl_->pendingCapturePath.empty() || bool(impl_->pendingHDRCompletion);
}

float MetalRenderer::measureTextWidth(const std::string& text, float sizePt, FontWeight weight) {
    return impl_->textMetrics.measure(text, sizePt, weight, [&] {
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

bool MetalRenderer::renderIfChanged(const DrawList& list) {
    const bool reusable = !hasPendingCapture();
    if (reusable && impl_->hasRenderedFinal && impl_->history.matches(list)) {
        if (impl_->presentDirty) {
            impl_->beginFrameStreams();
            impl_->presentFinalToScreen();
            glFlush();
            return true;
        }
        return false;
    }
    impl_->inputCache.ready = reusable && impl_->hasRenderedFinal &&
        impl_->history.matchesInput(list, impl_->inputCache.source, impl_->lastSlice);
    if (!renderImmediate(list, false, {})) return false;
    if (reusable) impl_->history.remember(list);
    return true;
}

void MetalRenderer::render(const DrawList& list) {
    renderImmediate(list, false, {});
}

bool MetalRenderer::renderImmediate(const DrawList& list,
                                    bool waitForCompletion,
                                    std::function<void(bool completed)> onCompleted) {
    const bool reuseInput = std::exchange(impl_->inputCache.ready, false);
    impl_->history.invalidate();
    impl_->imageCache.prune();
    if (impl_->pixelW < 2 || impl_->pixelH < 2 || !impl_->finalRT.fbo) {
        if (onCompleted) onCompleted(false);
        return false;
    }
    impl_->beginFrameStreams();

    auto& gl = impl_->gl;
    float vpW = list.backdrop.viewportW;
    float vpH = list.backdrop.viewportH;
    impl_->lastUsedBehindWindowBlur = (list.backdrop.style == uint32_t(BackdropStyle::BehindWindowBlur));

    detail::ScenePlan plan(list);
    const bool compositeInput = plan.count > 0 && plan.input == detail::GlassInput::None;
    const bool resume = compositeInput && reuseInput &&
                        impl_->inputCache.source == detail::GlassInput::Composite &&
                        impl_->lastSlice == plan.last;
    impl_->lastSlice = plan.last;

    // Pick starting target so the input to the final glass pass ALWAYS lives in midSceneRT,
    // allowing resume=true to skip backdrop/main/earlier passes completely during overlay animations.
    FBO2D* current = (plan.count == 0) ? &impl_->finalRT
                   : (resume || (plan.count % 2 == 1) ? &impl_->midSceneRT : &impl_->sceneRT);

    auto ui = [&](std::span<const UIRectCmdGPU> rects, std::span<const ImageCall> images,
                  std::span<const DrawList::TextCall> texts, ImageLayer level, int tier, size_t offset) {
        gl.BindFramebuffer(GL_FRAMEBUFFER, current->fbo);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        impl_->drawLayer(rects, images, level, {0, 0, vpW, vpH}, offset);
        impl_->encodeTexts(texts, tier, vpW, vpH);
    };

    auto backdrop = [&](bool, detail::GlassInput input) {
        if (impl_->inputCache.begin(input, reuseInput)) return true;

        gl.BindFramebuffer(GL_FRAMEBUFFER, current->fbo);
        glDisable(GL_BLEND);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        gl.UseProgram(impl_->progBackdrop);
        impl_->bindUniformData(&list.backdrop, sizeof(list.backdrop));
        if (impl_->locBgHasDesktop >= 0) {
            const bool useDesktop = impl_->hasDesktopBlur && impl_->desktopBlurD.tex != 0 &&
                list.backdrop.style == uint32_t(BackdropStyle::BehindWindowBlur);
            gl.Uniform1i(impl_->locBgHasDesktop, useDesktop ? 1 : 0);
            if (useDesktop) {
                gl.ActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, impl_->desktopBlurD.tex);
                if (impl_->locBgDesktopRect >= 0) {
                    gl.Uniform4f(impl_->locBgDesktopRect,
                                 impl_->desktopUVRect.x, impl_->desktopUVRect.y,
                                 impl_->desktopUVRect.z, impl_->desktopUVRect.w);
                }
                if (impl_->locBgDesktopCrop >= 0) {
                    // Cover-fit wallpaper aspect ratio to screen aspect ratio
                    const float dispW = impl_->desktopUVRect.z > 1e-4f ? (vpW / impl_->desktopUVRect.z) : vpW;
                    const float dispH = impl_->desktopUVRect.w > 1e-4f ? (vpH / impl_->desktopUVRect.w) : vpH;
                    const float dispAspect = dispW / std::max(1.0f, dispH);
                    const float imgAspect = float(impl_->desktopImgW) / std::max(1.0f, float(impl_->desktopImgH));
                    float cx = 0.0f, cy = 0.0f, cw = 1.0f, ch = 1.0f;
                    if (imgAspect > dispAspect) {
                        cw = dispAspect / imgAspect;
                        cx = (1.0f - cw) * 0.5f;
                    } else if (imgAspect < dispAspect) {
                        ch = imgAspect / dispAspect;
                        cy = (1.0f - ch) * 0.5f;
                    }
                    gl.Uniform4f(impl_->locBgDesktopCrop, cx, cy, cw, ch);
                }
            }
        }
        gl.BindVertexArray(impl_->vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        ui(list.backdropRects, list.images, list.texts, ImageLayer::Backdrop, 0, 0);
        return false;
    };

    auto glass = [&](const std::vector<GlassCmdGPU>& layer, const detail::ToolbarFrost* frost,
                     bool popover, bool last) {
        if (last && compositeInput) impl_->inputCache.begin(detail::GlassInput::Composite, resume);
        const auto region = detail::BlurRegion::forLayer(layer, impl_->pixelW, impl_->pixelH, impl_->scale);
        if (impl_->inputCache.needsBlur(region, popover)) impl_->runBlurPyramid(*current, region, popover);
        FBO2D* target = last ? &impl_->finalRT
                             : (current == &impl_->sceneRT ? &impl_->midSceneRT : &impl_->sceneRT);
        FBO2D* scratch = &impl_->chromeSceneRT;
        if (frost && !frost->horizontal.empty() && impl_->inputCache.needsHorizontal(frost->horizontal)) {
            gl.BindFramebuffer(GL_FRAMEBUFFER, scratch->fbo);
            impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
            impl_->drawGlassCulled(frost->horizontal, *current, *current, *current);
        }
        impl_->blitRT(*current, target->fbo, impl_->pixelW, impl_->pixelH);
        const auto& medium = region.empty() ? *current : impl_->blurHalfB;
        const auto& heavy = region.deep && !region.empty() ? impl_->blurQuarterB : medium;
        gl.BindFramebuffer(GL_FRAMEBUFFER, target->fbo);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        impl_->drawGlassCulled(layer, *current, medium, heavy);
        if (frost && !frost->vertical.empty()) {
            impl_->drawGlassCulled(frost->vertical, *current, *scratch, *current);
        }
        current = target;
    };

    plan.composite(list, backdrop, glass, ui, resume);

    impl_->hasRenderedFinal = true;
    ++impl_->sceneVersion;
    impl_->presentFinalToScreen();

    if (!impl_->pendingCapturePath.empty() || impl_->pendingHDRCompletion) {
        auto path = std::exchange(impl_->pendingCapturePath, {});
        auto stats = impl_->captureFinal(path);
        auto complete = std::exchange(impl_->pendingHDRCompletion, {});
        if (complete) complete(stats);
    }
    if (waitForCompletion) glFinish();
    else glFlush();
    if (onCompleted) onCompleted(true);
    return true;
}

bool MetalRenderer::canReusePopupFrame(const DrawList& popup) const {
    const Rect b = popup.popupFrame;
    if (b.w <= 0.0f || b.h <= 0.0f || !impl_->finalRT.fbo) return true;
    return impl_->lastPopupSceneVersion == impl_->sceneVersion &&
           impl_->lastPopupFrame == b &&
           impl_->popupHistory.matches(popup);
}

bool MetalRenderer::renderPopupIfChanged(void* handle, const DrawList& popup) {
    const Rect b = popup.popupFrame;
    if (!handle || b.w <= 0.0f || b.h <= 0.0f || !impl_->finalRT.fbo) return false;
    if (canReusePopupFrame(popup)) {
        return false;
    }
    renderPopup(handle, popup);
    impl_->popupHistory.remember(popup);
    impl_->lastPopupFrame = b;
    impl_->lastPopupSceneVersion = impl_->sceneVersion;
    return true;
}

void MetalRenderer::renderPopup(void* handle, const DrawList& popup) {
    const Rect b = popup.popupFrame;
    if (!handle || b.w <= 0.0f || b.h <= 0.0f || !impl_->finalRT.fbo) return;
    int pw = std::max(2, (int)std::round(b.w * impl_->scale));
    int ph = std::max(2, (int)std::round(b.h * impl_->scale));
    if (!impl_->ensurePopupTargets(pw, ph)) return;

    impl_->beginFrameStreams();

    auto& gl = impl_->gl;
    int oldW = impl_->pixelW;
    int oldH = impl_->pixelH;
    impl_->pixelW = pw;
    impl_->pixelH = ph;

    gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
    impl_->bindFullViewport(pw, ph);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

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
    bool targetHasContent = false;

    auto snapshotAndBlur = [&](std::span<const GlassCmdGPU> shiftedBatch, bool popoverBlur) {
        const float neutral = popup.backdrop.darkMode > 0.5f ? 0.14f : 0.96f;
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupSourceRT.fbo);
        impl_->bindFullViewport(pw, ph);
        glClearColor(neutral, neutral, neutral, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        int srcX0 = std::max(0, ox);
        int srcY0 = std::max(0, oy);
        int srcX1 = std::min(oldW, ox + pw);
        int srcY1 = std::min(oldH, oy + ph);
        if (srcX1 > srcX0 && srcY1 > srcY0) {
            int cw = srcX1 - srcX0;
            int ch = srcY1 - srcY0;
            int srcGlY = oldH - srcY1;
            int dstGlY = ph - (srcY1 - oy);
            if (gl.BlitFramebuffer) {
                gl.BindFramebuffer(GL_READ_FRAMEBUFFER, impl_->finalRT.fbo);
                gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, impl_->popupSourceRT.fbo);
                glDisable(GL_SCISSOR_TEST);
                gl.BlitFramebuffer(srcX0, srcGlY, srcX0 + cw, srcGlY + ch,
                                   srcX0 - ox, dstGlY, srcX0 - ox + cw, dstGlY + ch,
                                   GL_COLOR_BUFFER_BIT, GL_NEAREST);
                gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupSourceRT.fbo);
            } else {
                gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->finalRT.fbo);
                gl.ActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, impl_->popupSourceRT.tex);
                glCopyTexSubImage2D(GL_TEXTURE_2D, 0, srcX0 - ox, dstGlY, srcX0, srcGlY, cw, ch);
                gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupSourceRT.fbo);
            }
        }
        if (targetHasContent) {
            glEnable(GL_BLEND);
            gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            impl_->bindFullViewport(pw, ph);
            gl.UseProgram(impl_->progBlit);
            gl.ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, impl_->popupTargetRT.tex);
            gl.BindVertexArray(impl_->vaoEmpty);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glDisable(GL_BLEND);
        }

        const auto region = detail::BlurRegion::forLayer(shiftedBatch, pw, ph, impl_->scale);
        if (!region.empty()) {
            impl_->runPopupBlurPyramid(impl_->popupSourceRT, region, popoverBlur);
        }
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
        impl_->bindFullViewport(pw, ph);
        return region;
    };

    auto drawGlassSpan = [&](std::span<const GlassCmdGPU> commands) {
        if (commands.empty()) return;
        for (auto& batch : detail::splitIntoDepthLayers(commands)) {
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
            const bool popoverBlur = std::any_of(batch.begin(), batch.end(),
                                                 [](const GlassCmdGPU& g) { return g.menuSurface != 0u; });
            const auto region = snapshotAndBlur(batch, popoverBlur);
            const auto& med = region.empty() ? impl_->popupSourceRT : impl_->popupBlurHalfB;
            const auto& hvy = (region.deep && !region.empty()) ? impl_->popupBlurQuarterB : med;
            impl_->drawGlassCulled(batch, impl_->popupSourceRT, med, hvy);
            targetHasContent = true;
        }
    };

    auto allImages = translateImages(popup.images);
    auto allTexts = translateTexts(popup.texts);

    gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
    impl_->bindFullViewport(pw, ph);

    drawGlassSpan(popup.glassMain);
    auto mainRects = translateRects(popup.uiMainRects);
    if (!mainRects.empty() || !allImages.empty()) {
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
        impl_->bindFullViewport(pw, ph);
        impl_->drawLayer(mainRects, allImages, ImageLayer::Main, {0, 0, b.w, b.h});
        targetHasContent = true;
    }
    impl_->encodeTexts(allTexts, 1, b.w, b.h);

    auto passes = detail::overlayPasses(popup, detail::splitIntoDepthLayers);
    for (const auto& pass : passes) {
        if (!pass.glass.empty()) {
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
            const auto region = snapshotAndBlur(shifted, pass.usesPopoverBlur());
            const auto& med = region.empty() ? impl_->popupSourceRT : impl_->popupBlurHalfB;
            const auto& hvy = (region.deep && !region.empty()) ? impl_->popupBlurQuarterB : med;
            impl_->drawGlassCulled(shifted, impl_->popupSourceRT, med, hvy);
            targetHasContent = true;
        }
        auto ovRects = translateRects(pass.rects);
        auto ovImages = translateImages(pass.images);
        auto ovTexts = translateTexts(pass.texts);
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
        impl_->bindFullViewport(pw, ph);
        if (!ovRects.empty() || !ovImages.empty()) {
            impl_->drawLayer(ovRects, ovImages, ImageLayer::Overlay, {0, 0, b.w, b.h}, pass.rectOffset);
            targetHasContent = true;
        }
        impl_->encodeTexts(ovTexts, 2, b.w, b.h);
        if (!ovTexts.empty()) targetHasContent = true;
    }

    // Blit popupTargetRT (premultiplied per-pixel alpha) into the bound popup window framebuffer 0.
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_BLEND);
    impl_->bindFullViewport(pw, ph);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    gl.UseProgram(impl_->progBlit);
    gl.ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, impl_->popupTargetRT.tex);
    gl.BindVertexArray(impl_->vaoEmpty);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFlush();

    impl_->pixelW = oldW;
    impl_->pixelH = oldH;
}

} // namespace lg
#endif

#if defined(__linux__)
#include "renderer.hpp"
#include "image_renderer.inl"
#include <png.h>
#include "sf_icons.hpp"
#include "png_writer.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glx.h>

#include <ft2build.h>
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

Image loadImage(std::span<const uint8_t> encoded) {
    if (encoded.empty() || encoded.size() > 128u*1024*1024) return {};
    png_image info{};
    info.version = PNG_IMAGE_VERSION;
    struct Free { png_image* image; ~Free() { png_image_free(image); } } cleanup{&info};
    if (!png_image_begin_read_from_memory(&info,encoded.data(),encoded.size()) ||
        !detail::validImageSize(info.width,info.height)) return {};
    info.format = PNG_FORMAT_RGBA;
    std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(info));
    if (!png_image_finish_read(&info,nullptr,pixels.data(),0,nullptr)) return {};
    return Image::fromPixels(info.width,info.height,pixels);
}

namespace {

// Minimal GL 3.3 Core function table loaded dynamically via glXGetProcAddressARB (zero external loader deps)
struct GLProcs {
    PFNGLGENFRAMEBUFFERSPROC         GenFramebuffers = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC      DeleteFramebuffers = nullptr;
    PFNGLBINDFRAMEBUFFERPROC         BindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC    FramebufferTexture2D = nullptr;
    PFNGLGENVERTEXARRAYSPROC         GenVertexArrays = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC      DeleteVertexArrays = nullptr;
    PFNGLBINDVERTEXARRAYPROC         BindVertexArray = nullptr;
    PFNGLGENBUFFERSPROC              GenBuffers = nullptr;
    PFNGLDELETEBUFFERSPROC           DeleteBuffers = nullptr;
    PFNGLBINDBUFFERPROC              BindBuffer = nullptr;
    PFNGLBUFFERDATAPROC              BufferData = nullptr;
    PFNGLBUFFERSUBDATAPROC           BufferSubData = nullptr;
    PFNGLBINDBUFFERBASEPROC          BindBufferBase = nullptr;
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
        ok &= loadOne(GenVertexArrays,         "glGenVertexArrays");
        ok &= loadOne(DeleteVertexArrays,      "glDeleteVertexArrays");
        ok &= loadOne(BindVertexArray,         "glBindVertexArray");
        ok &= loadOne(GenBuffers,              "glGenBuffers");
        ok &= loadOne(DeleteBuffers,           "glDeleteBuffers");
        ok &= loadOne(BindBuffer,              "glBindBuffer");
        ok &= loadOne(BufferData,              "glBufferData");
        ok &= loadOne(BufferSubData,           "glBufferSubData");
        ok &= loadOne(BindBufferBase,          "glBindBufferBase");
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
        ok &= loadOne(ActiveTexture,           "glActiveTexture");
        ok &= loadOne(EnableVertexAttribArray, "glEnableVertexAttribArray");
        ok &= loadOne(VertexAttribPointer,     "glVertexAttribPointer");
        ok &= loadOne(BlendFuncSeparate,       "glBlendFuncSeparate");
        return ok;
    }
};

void glassCmdBounds(const GlassCmdGPU& g, float& x0, float& y0, float& x1, float& y1) {
    x0 = 1e9f; y0 = 1e9f; x1 = -1e9f; y1 = -1e9f;
    uint32_t n = std::min<uint32_t>(g.shapeCount, (uint32_t)kMaxShapesPerGroup);
    if (n == 0) { x0 = y0 = x1 = y1 = 0.0f; return; }
    for (uint32_t i = 0; i < n; ++i) {
        const auto& s = g.shapes[i];
        float hw = s.hx * std::max(s.scale, 1.0f) * std::max(s.stretchX, 1.0f);
        float hh = s.hy * std::max(s.scale, 1.0f) * std::max(s.stretchY, 1.0f);
        x0 = std::min(x0, s.cx - hw);
        y0 = std::min(y0, s.cy - hh);
        x1 = std::max(x1, s.cx + hw);
        y1 = std::max(y1, s.cy + hh);
    }
}

bool glassBoundsOverlap(const GlassCmdGPU& a, const GlassCmdGPU& b) {
    float ax0, ay0, ax1, ay1, bx0, by0, bx1, by1;
    glassCmdBounds(a, ax0, ay0, ax1, ay1);
    glassCmdBounds(b, bx0, by0, bx1, by1);
    return (ax0 < bx1 + 2.0f) && (ax1 + 2.0f > bx0) &&
           (ay0 < by1 + 2.0f) && (ay1 + 2.0f > by0);
}

std::vector<std::vector<GlassCmdGPU>> splitIntoDepthLayers(std::span<const GlassCmdGPU> cmds) {
    std::vector<std::vector<GlassCmdGPU>> layers;
    for (const auto& cmd : cmds) {
        if (layers.empty()) { layers.push_back({cmd}); continue; }
        bool overlaps = false;
        for (const auto& prev : layers.back()) {
            if (glassBoundsOverlap(prev, cmd)) { overlaps = true; break; }
        }
        if (overlaps) layers.push_back({cmd});
        else          layers.back().push_back(cmd);
    }
    return layers;
}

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

} // namespace

struct MetalRenderer::Impl {
    GLProcs gl;
    bool headless = false;

    GLuint vaoEmpty = 0;
    GLuint vaoText = 0;
    GLuint vboText = 0;
    size_t vboTextCap = 0;

    GLuint uboBackdrop = 0;
    GLuint uboBlur = 0;
    GLuint uboGlass = 0;
    GLuint uboUIRect = 0;
    GLuint uboText = 0;

    GLuint progBackdrop = 0;
    GLuint progKawaseDown = 0;
    GLuint progKawaseUp = 0;
    GLuint progGlass = 0;
    GLuint progUIRect = 0;
    GLuint progText = 0;
    GLuint progBlit = 0;

    FBO2D sceneRT, midSceneRT, chromeSceneRT, finalRT;
    FBO2D blurHalfA, blurHalfB, blurQuarterA, blurQuarterB;
    FBO2D blurEighthA, blurEighthB, blurSixteenthA, blurSixteenthB;
    FBO2D popupTargetRT, popupSourceRT;
    FBO2D popupBlurHalfA, popupBlurHalfB, popupBlurQuarterA, popupBlurQuarterB;
    FBO2D popupBlurEighthA, popupBlurEighthB, popupBlurSixteenthA, popupBlurSixteenthB;

    static constexpr int kAtlasSize = 2048;
    GLuint atlasTex = 0;
    int atlasX = 2, atlasY = 2, atlasRowH = 0;
    std::unordered_map<TextRunKey, CachedTextRun, TextRunKeyHash> textCache;

    FT_Library ftLib = nullptr;
    FT_Face ftFaces[4]{nullptr, nullptr, nullptr, nullptr};

    int pixelW = 0;
    int pixelH = 0;
    float scale = 2.0f;
    std::string pendingCapturePath;
    HDRFrameCompletion pendingHDRCompletion;

    void destroyFBO(FBO2D& r) {
        if (r.fbo) { gl.DeleteFramebuffers(1, &r.fbo); r.fbo = 0; }
        if (r.tex) { glDeleteTextures(1, &r.tex); r.tex = 0; }
        r.w = r.h = 0;
    }

    FBO2D makeFBO(int w, int h) {
        FBO2D r;
        r.w = std::max(1, w);
        r.h = std::max(1, h);
        glGenTextures(1, &r.tex);
        glBindTexture(GL_TEXTURE_2D, r.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, r.w, r.h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.GenFramebuffers(1, &r.fbo);
        gl.BindFramebuffer(GL_FRAMEBUFFER, r.fbo);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r.tex, 0);
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        return r;
    }

    void destroyPopupTargets() {
        destroyFBO(popupTargetRT); destroyFBO(popupSourceRT);
        destroyFBO(popupBlurHalfA); destroyFBO(popupBlurHalfB);
        destroyFBO(popupBlurQuarterA); destroyFBO(popupBlurQuarterB);
        destroyFBO(popupBlurEighthA); destroyFBO(popupBlurEighthB);
        destroyFBO(popupBlurSixteenthA); destroyFBO(popupBlurSixteenthB);
    }

    void destroyAllTargets() {
        destroyFBO(sceneRT); destroyFBO(midSceneRT); destroyFBO(chromeSceneRT); destroyFBO(finalRT);
        destroyFBO(blurHalfA); destroyFBO(blurHalfB); destroyFBO(blurQuarterA); destroyFBO(blurQuarterB);
        destroyFBO(blurEighthA); destroyFBO(blurEighthB); destroyFBO(blurSixteenthA); destroyFBO(blurSixteenthB);
        destroyPopupTargets();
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

    GLuint makeUBO(size_t bytes) {
        GLuint u = 0;
        gl.GenBuffers(1, &u);
        gl.BindBuffer(GL_UNIFORM_BUFFER, u);
        gl.BufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)bytes, nullptr, GL_DYNAMIC_DRAW);
        return u;
    }

    void bindFullViewport(int w, int h) {
        glViewport(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
    }

    void blitRT(const FBO2D& src, GLuint dstFBO, int w, int h) {
        gl.BindFramebuffer(GL_FRAMEBUFFER, dstFBO);
        glDisable(GL_BLEND);
        bindFullViewport(w, h);
        gl.UseProgram(progBlit);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src.tex);
        gl.BindVertexArray(vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    void runBlurPyramid(const FBO2D& src, bool popover = false) {
        auto pass = [&](GLuint prog, const FBO2D& inRT, const FBO2D& outRT, float offset) {
            gl.BindFramebuffer(GL_FRAMEBUFFER, outRT.fbo);
            glDisable(GL_BLEND);
            bindFullViewport(outRT.w, outRT.h);
            gl.UseProgram(prog);
            BlurParamsUBO bp{1.0f / (float)inRT.w, 1.0f / (float)inRT.h, offset, 0.0f};
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboBlur);
            gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(bp), &bp);
            gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, uboBlur);
            gl.ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, inRT.tex);
            gl.BindVertexArray(vaoEmpty);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        };
        pass(progKawaseDown, src,            blurHalfA,      1.5f);
        pass(progKawaseUp,   blurHalfA,      blurHalfB,      1.5f);
        pass(progKawaseDown, blurHalfB,      blurQuarterA,   1.8f);
        pass(progKawaseDown, blurQuarterA,   blurEighthA,    2.0f);
        if (popover) {
            detail::finishPopoverBlur(scale, pass, progKawaseDown, progKawaseUp, blurEighthA, blurEighthB,
                                      blurSixteenthA, blurSixteenthB, blurQuarterB);
            return;
        }
        pass(progKawaseDown, blurEighthA,    blurSixteenthA, 2.0f);
        pass(progKawaseUp,   blurSixteenthA, blurSixteenthB, 2.2f);
        pass(progKawaseUp,   blurSixteenthB, blurSixteenthA, 2.5f);
        pass(progKawaseUp,   blurSixteenthA, blurEighthB,    2.2f);
        pass(progKawaseUp,   blurEighthB,    blurQuarterB,   2.0f);
    }

    void runPopupBlurPyramid(const FBO2D& src) {
        auto pass = [&](GLuint prog, const FBO2D& inRT, const FBO2D& outRT, float offset) {
            gl.BindFramebuffer(GL_FRAMEBUFFER, outRT.fbo);
            glDisable(GL_BLEND);
            bindFullViewport(outRT.w, outRT.h);
            gl.UseProgram(prog);
            BlurParamsUBO bp{1.0f / (float)inRT.w, 1.0f / (float)inRT.h, offset, 0.0f};
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboBlur);
            gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(bp), &bp);
            gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, uboBlur);
            gl.ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, inRT.tex);
            gl.BindVertexArray(vaoEmpty);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        };
        pass(progKawaseDown, src,                 popupBlurHalfA,      1.0f);
        pass(progKawaseDown, popupBlurHalfA,      popupBlurQuarterA,   1.0f);
        pass(progKawaseDown, popupBlurQuarterA,   popupBlurEighthA,    1.25f);
        pass(progKawaseDown, popupBlurEighthA,    popupBlurSixteenthA, 1.25f);
        pass(progKawaseUp,   popupBlurSixteenthA, popupBlurEighthB,    1.25f);
        pass(progKawaseUp,   popupBlurEighthB,    popupBlurQuarterB,   1.25f);
        pass(progKawaseUp,   popupBlurQuarterA,   popupBlurHalfB,      1.0f);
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
        ~ImageTexture() { if (id) glDeleteTextures(1,&id); }
    };
    detail::ImageCache<ImageTexture> imageCache;
    GLuint progImage = 0, uboImage = 0;

    void drawImage(const Image& image, const detail::ImageUniforms& u) {
        auto r = u.frame;
        if (!setScissorBounds(r.x,r.y,r.x+r.z,r.y+r.w,u.clipRect)) return;
        gl.ActiveTexture(GL_TEXTURE0);
        auto texture = imageCache.get(image,[&](ImageTexture& tex, const detail::ImageData& data) {
            if (!tex.id) {
                glGenTextures(1,&tex.id);
                if (!tex.id) return false;
                glBindTexture(GL_TEXTURE_2D,tex.id);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,data.width,data.height,0,GL_RGBA,GL_UNSIGNED_BYTE,data.pixels.data());
            } else {
                glBindTexture(GL_TEXTURE_2D,tex.id);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,data.width,data.height,GL_RGBA,GL_UNSIGNED_BYTE,data.pixels.data());
            }
            return true;
        });
        if (texture) {
            glEnable(GL_BLEND);
            gl.BlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            gl.UseProgram(progImage);
            glBindTexture(GL_TEXTURE_2D,texture->id);
            gl.BindBuffer(GL_UNIFORM_BUFFER,uboImage);
            gl.BufferSubData(GL_UNIFORM_BUFFER,0,sizeof(u),&u);
            gl.BindBufferBase(GL_UNIFORM_BUFFER,0,uboImage);
            gl.BindVertexArray(vaoEmpty);
            glDrawArrays(GL_TRIANGLES,0,3);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    void drawLayer(std::span<const UIRectCmdGPU> rects,
                   std::span<const ImageCall> images, ImageLayer layer, Rect viewport, size_t rectOffset = 0) {
        detail::drawLayer(rects,images,layer,viewport,
            [&](auto batch) { drawUIRectsCulled(batch); },
            [&](const Image& image, const detail::ImageUniforms& u) { drawImage(image,u); }, rectOffset);
    }

    void drawUIRectsCulled(std::span<const UIRectCmdGPU> rects) {
        if (rects.empty()) return;
        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progUIRect);
        gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, uboUIRect);
        gl.BindVertexArray(vaoEmpty);
        for (const auto& u : rects) {
            float pad = std::max({u.shadowBlur * 2.1f + std::fabs(u.shadowOffsetY) + 6.0f, u.borderWidth + 5.0f, 6.0f});
            if (!setScissorBounds(u.x - pad, u.y - pad, u.x + u.w + pad, u.y + u.h + pad, u.clipRect)) continue;
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboUIRect);
            gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(u), &u);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    void drawGlassCulled(const std::vector<GlassCmdGPU>& cmds,
                         const FBO2D& sharp, const FBO2D& blurMed, const FBO2D& blurHeavy) {
        if (cmds.empty()) return;
        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progGlass);
        gl.ActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sharp.tex);
        gl.ActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, blurMed.tex);
        gl.ActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, blurHeavy.tex);
        gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, uboGlass);
        gl.BindVertexArray(vaoEmpty);
        for (const auto& g : cmds) {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            uint32_t cnt = std::min<uint32_t>(g.shapeCount, (uint32_t)kMaxShapesPerGroup);
            for (uint32_t i = 0; i < cnt; ++i) {
                const auto& s = g.shapes[i];
                float sx = std::max(0.5f, s.scale * s.stretchX);
                float sy = std::max(0.5f, s.scale * s.stretchY);
                x0 = std::min(x0, s.cx - s.hx * sx);
                x1 = std::max(x1, s.cx + s.hx * sx);
                y0 = std::min(y0, s.cy - s.hy * sy);
                y1 = std::max(y1, s.cy + s.hy * sy);
            }
            float pad = std::max({g.shadowBlur * 2.3f + std::fabs(g.shadowOffsetY) + 10.0f, g.mergeSmoothness + 12.0f, 12.0f});
            if (!setScissorBounds(x0 - pad, y0 - pad, x1 + pad, y1 + pad, g.clipRect)) continue;
            gl.BindBuffer(GL_UNIFORM_BUFFER, uboGlass);
            gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(g), &g);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    CachedTextRun uploadAtlasBitmap(const uint8_t* alpha, int pw, int ph, float advancePt) {
        if (atlasX + pw + 2 >= kAtlasSize) {
            atlasX = 2;
            atlasY += atlasRowH + 2;
            atlasRowH = 0;
        }
        if (atlasY + ph + 2 >= kAtlasSize) {
            textCache.clear();
            atlasX = 2; atlasY = 2; atlasRowH = 0;
        }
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

        FT_Face face = ftFaces[(int)weight];
        if (!face) face = ftFaces[0];
        if (!face) {
            CachedTextRun empty{};
            return textCache.emplace(key, empty).first->second;
        }

        int pxSize = std::max(8, (int)std::round(sizePt * scale));
        FT_Set_Pixel_Sizes(face, 0, (FT_UInt)pxSize);

        auto cps = decodeUTF8(text);
        int ascPx = (int)(face->size->metrics.ascender >> 6);
        int descPx = (int)(-(face->size->metrics.descender >> 6));
        if (ascPx <= 0) ascPx = pxSize;
        if (descPx <= 0) descPx = std::max(2, pxSize / 4);

        // Pass 1: measure total advance & bounds
        int penX = 0;
        int minX = 0, maxX = 0;
        FT_UInt prevGlyph = 0;
        for (uint32_t cp : cps) {
            FT_UInt gi = FT_Get_Char_Index(face, cp);
            if (prevGlyph && gi && FT_HAS_KERNING(face)) {
                FT_Vector kern{};
                FT_Get_Kerning(face, prevGlyph, gi, FT_KERNING_DEFAULT, &kern);
                penX += (int)(kern.x >> 6);
            }
            if (FT_Load_Glyph(face, gi, FT_LOAD_RENDER) == 0) {
                int gx0 = penX + face->glyph->bitmap_left;
                int gx1 = gx0 + (int)face->glyph->bitmap.width;
                minX = std::min(minX, gx0);
                maxX = std::max(maxX, gx1);
                penX += (int)(face->glyph->advance.x >> 6);
            }
            prevGlyph = gi;
        }

        int pad = 2;
        int pw = std::clamp(std::max(penX, maxX) - std::min(0, minX) + pad * 2, 4, kAtlasSize - 8);
        int ph = std::clamp(ascPx + descPx + pad * 2, 4, 512);
        std::vector<uint8_t> alpha((size_t)pw * ph, 0);

        // Pass 2: blit antialiased glyphs into bitmap
        penX = pad - std::min(0, minX);
        int baseY = pad + ascPx;
        prevGlyph = 0;
        for (uint32_t cp : cps) {
            FT_UInt gi = FT_Get_Char_Index(face, cp);
            if (prevGlyph && gi && FT_HAS_KERNING(face)) {
                FT_Vector kern{};
                FT_Get_Kerning(face, prevGlyph, gi, FT_KERNING_DEFAULT, &kern);
                penX += (int)(kern.x >> 6);
            }
            if (FT_Load_Glyph(face, gi, FT_LOAD_RENDER) == 0) {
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
            prevGlyph = gi;
        }
        CachedTextRun run = uploadAtlasBitmap(alpha.data(), pw, ph, (float)std::max(penX - pad, 0) / scale);
        return textCache.emplace(key, run).first->second;
    }

    void encodeTexts(std::span<const DrawList::TextCall> texts, int tier, float vpW, float vpH) {
        std::vector<const DrawList::TextCall*> filtered;
        for (const auto& t : texts) if (t.tier == tier && !t.text.empty()) filtered.push_back(&t);
        if (filtered.empty()) return;

        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.UseProgram(progText);
        TextUniformsUBO tu{vpW, vpH, 0.0f, 0.0f};
        gl.BindBuffer(GL_UNIFORM_BUFFER, uboText);
        gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(tu), &tu);
        gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, uboText);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlasTex);
        gl.BindVertexArray(vaoText);

        auto flush = [&](const std::vector<TextVertexGPU>& verts) {
            if (verts.empty()) return;
            gl.BindBuffer(GL_ARRAY_BUFFER, vboText);
            if (verts.size() > vboTextCap) {
                vboTextCap = std::max<size_t>(verts.size() * 2, 1024);
                gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vboTextCap * sizeof(TextVertexGPU)), nullptr, GL_DYNAMIC_DRAW);
            }
            gl.BufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(verts.size() * sizeof(TextVertexGPU)), verts.data());
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
        };

        auto emitGroup = [&](const std::vector<const DrawList::TextCall*>& group, const Vec4& clip) {
            if (clip.z > 0.0f && clip.w > 0.0f) {
                if (!setScissorBounds(clip.x, clip.y, clip.x + clip.z, clip.y + clip.w, {0, 0, 0, 0})) return;
            } else {
                glDisable(GL_SCISSOR_TEST);
            }
            std::vector<TextVertexGPU> verts;
            verts.reserve(group.size() * 6);
            for (const auto* tc : group) {
                const auto& r = getOrRasterizeText(tc->text, tc->sizePt, tc->weight);
                float scDraw = (tc->drawScale > 0.01f) ? tc->drawScale : 1.0f;
                float w = r.widthPt * scDraw;
                float h = r.heightPt * scDraw;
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
            flush(verts);
        };

        std::vector<const DrawList::TextCall*> unclipped;
        for (const auto* tc : filtered) {
            if (tc->clipRect.z <= 0.0f || tc->clipRect.w <= 0.0f) unclipped.push_back(tc);
            else emitGroup({tc}, tc->clipRect);
        }
        if (!unclipped.empty()) emitGroup(unclipped, {0, 0, 0, 0});
        glDisable(GL_SCISSOR_TEST);
    }

    HDRFrameStats captureFinal(const std::string& path) {
        if (!finalRT.fbo || pixelW <= 0 || pixelH <= 0) return {};
        gl.BindFramebuffer(GL_FRAMEBUFFER, finalRT.fbo);
        std::vector<float> fp((size_t)pixelW * pixelH * 4);
        glReadPixels(0, 0, pixelW, pixelH, GL_RGBA, GL_FLOAT, fp.data());
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);

        std::vector<uint8_t> rgba((size_t)pixelW * pixelH * 4);
        HDRFrameStats stats{pixelW,pixelH,0,0,true};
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
        if (uboImage) gl.DeleteBuffers(1,&uboImage);
        if (progImage) gl.DeleteProgram(progImage);
        destroyAllTargets();
        if (atlasTex) glDeleteTextures(1, &atlasTex);
        for (int i = 0; i < 4; ++i) if (ftFaces[i]) FT_Done_Face(ftFaces[i]);
        if (ftLib) FT_Done_FreeType(ftLib);
    }
};

MetalRenderer::MetalRenderer() : impl_(new Impl()) {}
MetalRenderer::~MetalRenderer() { delete impl_; }

bool MetalRenderer::init(void* nativeContextFlag, float scaleFactor) {
    impl_->headless = (nativeContextFlag == nullptr);
    impl_->scale = (scaleFactor > 0.0f) ? scaleFactor : 1.0f;
    if (!impl_->gl.load()) {
        fprintf(stderr, "Failed to load OpenGL 3.3 Core functions\n");
        return false;
    }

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
    GLuint fsImg  = impl_->compileShader(GL_FRAGMENT_SHADER, sections["image_frag"], "image_frag");
    GLuint fsUr   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["ui_rect_frag"],     "ui_rect_frag");
    GLuint fsTx   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["text_frag"],        "text_frag");
    GLuint fsBl   = impl_->compileShader(GL_FRAGMENT_SHADER, sections["blit_frag"],        "blit_frag");

    impl_->progBackdrop   = impl_->linkProgram(vsFull, fsBg, "backdrop");
    impl_->progKawaseDown = impl_->linkProgram(vsFull, fsKd, "kawase_down");
    impl_->progKawaseUp   = impl_->linkProgram(vsFull, fsKu, "kawase_up");
    impl_->progGlass      = impl_->linkProgram(vsFull, fsGl, "glass");
    impl_->progImage      = impl_->linkProgram(vsFull, fsImg, "image");
    impl_->progUIRect     = impl_->linkProgram(vsFull, fsUr, "ui_rect");
    impl_->progText       = impl_->linkProgram(vsText, fsTx, "text");
    impl_->progBlit       = impl_->linkProgram(vsFull, fsBl, "blit");

    GLuint shaders[] = {vsFull, vsText, fsBg, fsKd, fsKu, fsGl, fsImg, fsUr, fsTx, fsBl};
    for (GLuint s : shaders) if (s) gl.DeleteShader(s);

    if (!impl_->progBackdrop || !impl_->progKawaseDown || !impl_->progKawaseUp ||
        !impl_->progGlass || !impl_->progImage || !impl_->progUIRect || !impl_->progText || !impl_->progBlit) {
        return false;
    }

    auto bindUBO = [&](GLuint prog, const char* blockName) {
        GLuint idx = gl.GetUniformBlockIndex(prog, blockName);
        if (idx != GL_INVALID_INDEX) gl.UniformBlockBinding(prog, idx, 0);
    };
    bindUBO(impl_->progBackdrop,   "BackdropUniforms");
    bindUBO(impl_->progKawaseDown, "BlurParams");
    bindUBO(impl_->progKawaseUp,   "BlurParams");
    bindUBO(impl_->progGlass,      "GlassCmdGPU");
    bindUBO(impl_->progImage,      "ImageUniforms");
    bindUBO(impl_->progUIRect,     "UIRectCmdGPU");
    bindUBO(impl_->progText,       "TextUniforms");

    auto setTexUnit = [&](GLuint prog, const char* name, int unit) {
        gl.UseProgram(prog);
        GLint loc = gl.GetUniformLocation(prog, name);
        if (loc >= 0) gl.Uniform1i(loc, unit);
    };
    setTexUnit(impl_->progKawaseDown, "srcTex", 0);
    setTexUnit(impl_->progKawaseUp,   "srcTex", 0);
    setTexUnit(impl_->progBlit,       "srcTex", 0);
    setTexUnit(impl_->progImage,      "pixels", 0);
    setTexUnit(impl_->progText,       "atlasTex", 0);
    setTexUnit(impl_->progGlass,      "sharpTex", 0);
    setTexUnit(impl_->progGlass,      "blurMedTex", 1);
    setTexUnit(impl_->progGlass,      "blurHeavyTex", 2);

    gl.GenVertexArrays(1, &impl_->vaoEmpty);
    gl.GenVertexArrays(1, &impl_->vaoText);
    gl.GenBuffers(1, &impl_->vboText);
    gl.BindVertexArray(impl_->vaoText);
    gl.BindBuffer(GL_ARRAY_BUFFER, impl_->vboText);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)0);
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)8);
    gl.EnableVertexAttribArray(2);
    gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(TextVertexGPU), (const void*)16);
    gl.BindVertexArray(0);

    impl_->uboBackdrop = impl_->makeUBO(sizeof(BackdropUniforms));
    impl_->uboBlur     = impl_->makeUBO(sizeof(BlurParamsUBO));
    impl_->uboGlass    = impl_->makeUBO(sizeof(GlassCmdGPU));
    impl_->uboImage    = impl_->makeUBO(sizeof(detail::ImageUniforms));
    impl_->uboUIRect   = impl_->makeUBO(sizeof(UIRectCmdGPU));
    impl_->uboText     = impl_->makeUBO(sizeof(TextUniformsUBO));

    glGenTextures(1, &impl_->atlasTex);
    glBindTexture(GL_TEXTURE_2D, impl_->atlasTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, Impl::kAtlasSize, Impl::kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (FT_Init_FreeType(&impl_->ftLib) == 0) {
        FcInit();
        const int weights[4] = {FC_WEIGHT_REGULAR, FC_WEIGHT_MEDIUM, FC_WEIGHT_DEMIBOLD, FC_WEIGHT_BOLD};
        for (int i = 0; i < 4; ++i) {
            std::string fp = findFontPath(weights[i]);
            if (!fp.empty()) FT_New_Face(impl_->ftLib, fp.c_str(), 0, &impl_->ftFaces[i]);
        }
    }

    return true;
}

void MetalRenderer::resize(int pixelW, int pixelH, float scaleFactor) {
    if (std::fabs(impl_->scale - scaleFactor) > 0.05f && scaleFactor > 0.0f) {
        impl_->scale = scaleFactor;
        impl_->textCache.clear();
        impl_->atlasX = 2; impl_->atlasY = 2; impl_->atlasRowH = 0;
    }
    impl_->rebuildTargets(pixelW, pixelH);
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
    if (text.empty()) return 0.0f;
    return impl_->getOrRasterizeText(text, sizePt, weight).advancePt;
}

void MetalRenderer::render(const DrawList& list) {
    renderImmediate(list, false, {});
}

bool MetalRenderer::renderImmediate(const DrawList& list,
                                    bool waitForCompletion,
                                    std::function<void(bool completed)> onCompleted) {
    impl_->imageCache.prune();
    if (impl_->pixelW < 2 || impl_->pixelH < 2) {
        if (onCompleted) onCompleted(false);
        return false;
    }
    auto& gl = impl_->gl;
    float vpW = list.backdrop.viewportW;
    float vpH = list.backdrop.viewportH;

    // --- PASS 1: Backdrop + Base Content -> sceneRT ---
    {
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->sceneRT.fbo);
        glDisable(GL_BLEND);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        gl.UseProgram(impl_->progBackdrop);
        gl.BindBuffer(GL_UNIFORM_BUFFER, impl_->uboBackdrop);
        gl.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(list.backdrop), &list.backdrop);
        gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, impl_->uboBackdrop);
        gl.BindVertexArray(impl_->vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        impl_->drawLayer(list.backdropRects, list.images, ImageLayer::Backdrop, {0,0,vpW,vpH});
        impl_->encodeTexts(list.texts, 0, vpW, vpH);
    }

    // --- PASS 2: Multi-layer Main Liquid Glass + Main UI ---
    auto mainLayers = splitIntoDepthLayers(list.glassMain);
    FBO2D* curRT = &impl_->midSceneRT;
    if (mainLayers.empty()) {
        impl_->blitRT(impl_->sceneRT, impl_->midSceneRT.fbo, impl_->pixelW, impl_->pixelH);
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->midSceneRT.fbo);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        impl_->drawLayer(list.uiMainRects, list.images, ImageLayer::Main, {0,0,vpW,vpH});
        impl_->encodeTexts(list.texts, 1, vpW, vpH);
    } else {
        FBO2D* srcRT = &impl_->sceneRT;
        for (size_t li = 0; li < mainLayers.size(); ++li) {
            bool isLast = (li + 1 == mainLayers.size());
            detail::ToolbarFrost frost(mainLayers[li]);
            if (!mainLayers[li].empty()) impl_->runBlurPyramid(*srcRT);
            if (!frost.horizontal.empty()) {
                gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->finalRT.fbo);
                impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
                impl_->drawGlassCulled(frost.horizontal, *srcRT, *srcRT, *srcRT);
            }
            FBO2D* dstRT = (srcRT == &impl_->midSceneRT) ? &impl_->chromeSceneRT : &impl_->midSceneRT;
            impl_->blitRT(*srcRT, dstRT->fbo, impl_->pixelW, impl_->pixelH);
            gl.BindFramebuffer(GL_FRAMEBUFFER, dstRT->fbo);
            impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
            impl_->drawGlassCulled(mainLayers[li], *srcRT, impl_->blurHalfB, impl_->blurQuarterB);
            impl_->drawGlassCulled(frost.vertical, *srcRT, impl_->finalRT, *srcRT);
            if (isLast) {
                impl_->drawLayer(list.uiMainRects, list.images, ImageLayer::Main, {0,0,vpW,vpH});
                impl_->encodeTexts(list.texts, 1, vpW, vpH);
            }
            srcRT = dstRT;
        }
        curRT = srcRT;
    }

    // --- PASS 2.5: Chrome Blur Layer ---
    FBO2D* overlaySrc = curRT;
    if (!list.glassChrome.empty()) {
        impl_->runBlurPyramid(*curRT);
        FBO2D* dstRT = (curRT == &impl_->midSceneRT) ? &impl_->chromeSceneRT : &impl_->midSceneRT;
        impl_->blitRT(*curRT, dstRT->fbo, impl_->pixelW, impl_->pixelH);
        gl.BindFramebuffer(GL_FRAMEBUFFER, dstRT->fbo);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        impl_->drawGlassCulled(list.glassChrome, *curRT, impl_->blurHalfB, impl_->blurQuarterB);
        overlaySrc = dstRT;
    }

    // --- PASS 3: Priority-ordered Overlay Glass (Content, Top Lens, Panel, Popover, Menu, Alert, Tooltip) ---
    FBO2D* pass3Target = &impl_->finalRT;
    FBO2D* ovSrc = overlaySrc;
    auto passes = detail::overlayPasses(list, splitIntoDepthLayers);
    for (size_t i = 0; i < passes.size(); ++i) {
        const auto& pass = passes[i];
        bool isLast = i + 1 == passes.size();
        if (!pass.glass.empty()) impl_->runBlurPyramid(*ovSrc, pass.usesPopoverBlur());
        FBO2D* ovDst = isLast ? pass3Target :
            (ovSrc == &impl_->midSceneRT ? &impl_->chromeSceneRT : &impl_->midSceneRT);
        impl_->blitRT(*ovSrc, ovDst->fbo, impl_->pixelW, impl_->pixelH);
        gl.BindFramebuffer(GL_FRAMEBUFFER, ovDst->fbo);
        impl_->bindFullViewport(impl_->pixelW, impl_->pixelH);
        if (!pass.glass.empty())
            impl_->drawGlassCulled(pass.glass, *ovSrc, impl_->blurHalfB, impl_->blurQuarterB);
        impl_->drawLayer(pass.rects, pass.images, ImageLayer::Overlay, {0,0,vpW,vpH}, pass.rectOffset);
        impl_->encodeTexts(pass.texts, 2, vpW, vpH);
        ovSrc = ovDst;
    }

    // --- Blit finalRT -> Default Framebuffer (when windowed) ---
    if (!impl_->headless) {
        impl_->blitRT(impl_->finalRT, 0, impl_->pixelW, impl_->pixelH);
    }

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

void MetalRenderer::renderPopup(void* handle, const DrawList& popup) {
    const Rect b = popup.popupFrame;
    if (!handle || b.w <= 0.0f || b.h <= 0.0f || !impl_->sceneRT.fbo) return;
    int pw = std::max(2, (int)std::round(b.w * impl_->scale));
    int ph = std::max(2, (int)std::round(b.h * impl_->scale));
    if (!impl_->ensurePopupTargets(pw, ph)) return;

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
    auto snapshot = [&]() {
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
            gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->sceneRT.fbo);
            gl.ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, impl_->popupSourceRT.tex);
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, srcX0 - ox, dstGlY, srcX0, srcGlY, cw, ch);
        }
        // Alpha-blend current popupTargetRT onto popupSourceRT for stacked glass passes.
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupSourceRT.fbo);
        glEnable(GL_BLEND);
        gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        impl_->bindFullViewport(pw, ph);
        gl.UseProgram(impl_->progBlit);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, impl_->popupTargetRT.tex);
        gl.BindVertexArray(impl_->vaoEmpty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisable(GL_BLEND);

        impl_->runPopupBlurPyramid(impl_->popupSourceRT);
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
        impl_->bindFullViewport(pw, ph);
    };

    auto drawGlassSpan = [&](std::span<const GlassCmdGPU> commands) {
        if (commands.empty()) return;
        for (auto& batch : splitIntoDepthLayers(commands)) {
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
            impl_->drawGlassCulled(batch, impl_->popupSourceRT, impl_->popupBlurHalfB, impl_->popupBlurQuarterB);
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
    }
    impl_->encodeTexts(allTexts, 1, b.w, b.h);

    auto passes = detail::overlayPasses(popup, splitIntoDepthLayers);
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
            impl_->drawGlassCulled(shifted, impl_->popupSourceRT, impl_->popupBlurHalfB, impl_->popupBlurQuarterB);
        }
        auto ovRects = translateRects(pass.rects);
        auto ovImages = translateImages(pass.images);
        auto ovTexts = translateTexts(pass.texts);
        gl.BindFramebuffer(GL_FRAMEBUFFER, impl_->popupTargetRT.fbo);
        impl_->bindFullViewport(pw, ph);
        if (!ovRects.empty() || !ovImages.empty())
            impl_->drawLayer(ovRects, ovImages, ImageLayer::Overlay, {0, 0, b.w, b.h}, pass.rectOffset);
        impl_->encodeTexts(ovTexts, 2, b.w, b.h);
    }

    // Blit popupTargetRT (including per-pixel alpha!) into the bound popup window framebuffer 0.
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

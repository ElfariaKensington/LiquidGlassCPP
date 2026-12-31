// GLES 3 entry points are linked directly by Emscripten.
struct GLProcs {
    static constexpr auto GenFramebuffers = glGenFramebuffers;
    static constexpr auto DeleteFramebuffers = glDeleteFramebuffers;
    static constexpr auto BindFramebuffer = glBindFramebuffer;
    static constexpr auto FramebufferTexture2D = glFramebufferTexture2D;
    static constexpr auto GenVertexArrays = glGenVertexArrays;
    static constexpr auto DeleteVertexArrays = glDeleteVertexArrays;
    static constexpr auto BindVertexArray = glBindVertexArray;
    static constexpr auto GenBuffers = glGenBuffers;
    static constexpr auto DeleteBuffers = glDeleteBuffers;
    static constexpr auto BindBuffer = glBindBuffer;
    static constexpr auto BufferData = glBufferData;
    static constexpr auto BufferSubData = glBufferSubData;
    static constexpr auto BindBufferBase = glBindBufferBase;
    static constexpr auto CreateShader = glCreateShader;
    static constexpr auto DeleteShader = glDeleteShader;
    static constexpr auto ShaderSource = glShaderSource;
    static constexpr auto CompileShader = glCompileShader;
    static constexpr auto GetShaderiv = glGetShaderiv;
    static constexpr auto GetShaderInfoLog = glGetShaderInfoLog;
    static constexpr auto CreateProgram = glCreateProgram;
    static constexpr auto DeleteProgram = glDeleteProgram;
    static constexpr auto AttachShader = glAttachShader;
    static constexpr auto LinkProgram = glLinkProgram;
    static constexpr auto GetProgramiv = glGetProgramiv;
    static constexpr auto GetProgramInfoLog = glGetProgramInfoLog;
    static constexpr auto UseProgram = glUseProgram;
    static constexpr auto GetUniformLocation = glGetUniformLocation;
    static constexpr auto GetUniformBlockIndex = glGetUniformBlockIndex;
    static constexpr auto UniformBlockBinding = glUniformBlockBinding;
    static constexpr auto Uniform1i = glUniform1i;
    static constexpr auto ActiveTexture = glActiveTexture;
    static constexpr auto EnableVertexAttribArray = glEnableVertexAttribArray;
    static constexpr auto VertexAttribPointer = glVertexAttribPointer;
    static constexpr auto BlendFuncSeparate = glBlendFuncSeparate;
    bool load() const { return true; }
};

// The atlas contains coverage masks. Colors and glass tints are applied by
// the shared text shader. Measuring and rasterizing use the same system font.
EM_JS(float, webTextWidth, (const char* label, float px, int weight), {
    const ctx = Module.lgText || (Module.lgText =
        document.createElement("canvas").getContext("2d", {willReadFrequently: true}));
    ctx.font = (400 + weight * 100) + " " + px + "px system-ui, sans-serif";
    return ctx.measureText(UTF8ToString(label)).width;
});

EM_JS(void, webTextMask, (const char* label, float px, int w, int h, uint8_t* dest), {
    const ctx = Module.lgText;
    const font = ctx.font;
    if (ctx.canvas.width < w) ctx.canvas.width = w;
    if (ctx.canvas.height < h) ctx.canvas.height = h;
    ctx.clearRect(0, 0, w, h);
    ctx.font = font;
    ctx.textAlign = "center";
    ctx.textBaseline = "alphabetic";
    ctx.fillText(UTF8ToString(label), w / 2, Math.round(h / 2 + px * 0.35));
    const pixels = ctx.getImageData(0, 0, w, h).data;
    for (let i = 0; i < w * h; i++) HEAPU8[dest + i] = pixels[i * 4 + 3];
});

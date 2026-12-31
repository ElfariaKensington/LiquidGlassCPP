// Included in every web executable. The page supplies a CSS-sized #canvas.
Module.lgStart = function(minWidth, minHeight) {
    const canvas = Module.canvas || document.getElementById("canvas");
    const dark = matchMedia("(prefers-color-scheme: dark)");
    const reduced = matchMedia("(prefers-reduced-motion: reduce)");
    const cursors = ["default", "text", "pointer", "crosshair", "grab", "grabbing",
                     "ew-resize", "ns-resize", "not-allowed"];
    const event = {
        move: 0, down: 1, up: 2, scroll: 3, menu: 5, blur: 6, focus: 7, leave: 8,
        cancel: 9, middleDown: 10, middleUp: 11
    };
    const keys = {
        Tab: 48, Enter: 36, Backspace: 51, Escape: 53, Home: 115, Delete: 117,
        End: 119, ArrowLeft: 123, ArrowRight: 124, ArrowDown: 125, ArrowUp: 126
    };
    const mods = e => (e.metaKey ? 1 : 0) | (e.shiftKey ? 2 : 0) |
                      (e.altKey ? 4 : 0) | (e.ctrlKey ? 8 : 0);
    let frame = 0, timer = 0, scale = 1, ready = false, lost = false, connected = false;

    // WebGL presents through an 8-bit default framebuffer. On HDR displays
    // transfer its packed frame directly on the GPU to an extended canvas.
    // No pixel readback, and the ordinary canvas remains the input target.
    const highRange = matchMedia("(dynamic-range: high)");
    let output, generation = 0;
    function stopHDR() {
        ++generation;
        if (!output) return;
        output.texture?.destroy();
        output.ctx.unconfigure();
        output.view.remove();
        canvas.style.opacity = output.opacity;
        output = null;
        Module.lgExtended = false;
        Module._lg_extended(false);
    }
    async function startHDR() {
        stopHDR();
        if (!connected || !Module.lgFloat || !highRange.matches) return;
        const token = generation;
        try {
            const key = Symbol.for("LiquidGlassCPP.webgpu");
            if (!globalThis[key]) {
                globalThis[key] = navigator.gpu.requestAdapter().then(a => a?.requestDevice());
            }
            const device = await globalThis[key];
            if (!device || generation !== token) return;
            const view = document.createElement("canvas");
            const ctx = view.getContext("webgpu");
            if (!ctx?.getConfiguration) return;
            ctx.configure({device, format:"rgba16float", alphaMode:"opaque", colorSpace:"srgb",
                           toneMapping:{mode:"extended"}});
            if (ctx.getConfiguration()?.toneMapping?.mode !== "extended") {
                ctx.unconfigure();
                return;
            }
            const shader = device.createShaderModule({code:`
                @group(0) @binding(0) var frame: texture_2d<f32>;
                @vertex fn vertexMain(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
                    let corners = array<vec2f,3>(vec2f(-1,-1),vec2f(3,-1),vec2f(-1,3));
                    return vec4f(corners[i],0,1);
                }
                @fragment fn fragmentMain(@builtin(position) p: vec4f) -> @location(0) vec4f {
                    let rgb = textureLoad(frame, vec2i(p.xy), 0).rgb;
                    return vec4f(rgb * (255.0/200.0),1);
                }`});
            const pipeline = await device.createRenderPipelineAsync({
                layout:"auto", vertex:{module:shader,entryPoint:"vertexMain"},
                fragment:{module:shader,entryPoint:"fragmentMain",targets:[{format:"rgba16float"}]}
            });
            if (generation !== token) { ctx.unconfigure(); return; }
            view.setAttribute("part", "canvas");
            view.setAttribute("aria-hidden","true");
            view.style.pointerEvents = "none";
            canvas.insertAdjacentElement("afterend",view);
            output = {ctx, view, device, pipeline, opacity:canvas.style.opacity};
            canvas.style.opacity = "0";
            Module.lgExtended = true;
            Module._lg_extended(true);
            device.lost.then(() => {
                if (generation === token) { delete globalThis[key]; stopHDR(); }
            });
        } catch { if (generation === token) stopHDR(); }
    }
    function presentHDR() {
        const {device, pipeline, view, ctx} = output;
        const {width, height} = canvas;
        if (!output.texture || view.width !== width || view.height !== height) {
            output.texture?.destroy();
            view.width = width;
            view.height = height;
            output.texture = device.createTexture({size:[width,height], format:"rgba8unorm",
                usage:GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_DST});
            output.group = device.createBindGroup({layout:pipeline.getBindGroupLayout(0),
                entries:[{binding:0,resource:output.texture.createView()}]});
        }
        device.queue.copyExternalImageToTexture({source:canvas},{texture:output.texture},[width,height]);
        const encoder = device.createCommandEncoder();
        const pass = encoder.beginRenderPass({colorAttachments:[{view:ctx.getCurrentTexture().createView(),
            clearValue:[0,0,0,1],loadOp:"clear",storeOp:"store"}]});
        pass.setPipeline(pipeline);
        pass.setBindGroup(0,output.group);
        pass.draw(3);
        pass.end();
        device.queue.submit([encoder.finish()]);
    }

    function draw(now) {
        if (document.hidden || lost) { frame = 0; return; }
        Module.lgBeforeFrame?.();
        frame = 0;
        const delay = Module._lg_frame(now);
        if (frame) return;
        if (delay === 0) wake();
        else if (delay > 0) timer = setTimeout(wake, Math.ceil(delay * 1000));
    }
    function wake() {
        clearTimeout(timer);
        if (connected && !frame && !document.hidden && !lost) frame = requestAnimationFrame(draw);
    }
    Module.lgWake = wake;
    Module.lgPainted = function(cursor, painted) {
        if (painted && output) {
            try { presentHDR(); }
            catch { stopHDR(); }
        }
        const next = cursors[cursor] || "default";
        if (canvas.style.cursor !== next) canvas.style.cursor = next;
        if (painted && !ready) {
            ready = true;
            Module.lgReady?.();
        }
    };

    let lastSize = "";
    function resize() {
        const {width, height} = canvas.getBoundingClientRect();
        if (!width || !height) return;
        // Bound the scene + blur allocation on high-density displays. Logical
        // coordinates and input stay in points even below a window's minimum.
        const density = Math.min(devicePixelRatio || 1, 3,
            4096 / Math.max(width, height), Math.sqrt(4200000 / (width * height)));
        const w = Math.max(1, Math.round(width * density));
        const h = Math.max(1, Math.round(height * density));
        scale = Math.min(density, w / Math.max(minWidth, 1), h / Math.max(minHeight, 1));
        const rtl = getComputedStyle(canvas).direction === "rtl";
        const signature = [w, h, scale, width, height, rtl].join("/");
        if (signature === lastSize) return;
        lastSize = signature;
        if (canvas.width !== w) canvas.width = w;
        if (canvas.height !== h) canvas.height = h;
        Module._lg_resize(w, h, scale, rtl);
        Module.lgLayout?.(w / scale / width, h / scale / height);
    }
    function preferences() {
        Module._lg_preferences(dark.matches, reduced.matches, !!document.fullscreenElement);
    }
    // Nearby HTML can cover the canvas. Light glass below the cursor without
    // giving the covered control focus or synthesizing a click.
    let nearby = false;
    function outside(e) {
        if (!Module.lgEmbedded || owner !== null || e.pointerType === "touch" ||
            e.composedPath().includes(canvas)) return;
        const r = canvas.getBoundingClientRect();
        const x = e.clientX-r.left, y = e.clientY-r.top;
        const visible = r.width && r.height && x > -86 && x < r.width+86 && y > -86 && y < r.height+86;
        if (visible) Module._lg_light(x*canvas.width/(scale*r.width),y*canvas.height/(scale*r.height),true);
        else if (nearby) Module._lg_light(0,0,false);
        nearby = !!visible;
    }
    const observer = new ResizeObserver(resize);
    const listeners = [
        [window, "pointermove", outside],
        [window, "pointerout", e => {
            if (nearby && !e.relatedTarget && owner === null) {
                nearby = false;
                Module._lg_light(0,0,false);
            }
        }],
        [highRange, "change", startHDR],
        [window, "resize", resize],
        [dark, "change", preferences],
        [reduced, "change", preferences],
        [document, "fullscreenchange", preferences],
        [document, "visibilitychange", wake],
        [window, "blur", () => { cancel(); signal(event.blur); }],
        [window, "focus", () => signal(event.focus)]
    ];
    canvas.addEventListener("webglcontextlost", e => {
        e.preventDefault();
        lost = true;
        Module.lgError?.("Graphics context lost. Reload to restart.");
    });
    if (!Module.lgEmbedded) canvas.addEventListener("webglcontextrestored", () => location.reload());

    // Native input keeps IME composition and the mobile keyboard available.
    const editor = document.createElement("input");
    editor.setAttribute("aria-label", "Application text input");
    editor.autocomplete = editor.autocapitalize = "off";
    editor.spellcheck = false;
    editor.tabIndex = -1;
    editor.style.cssText = "position:fixed;top:0;left:0;width:1px;height:1px;opacity:0;pointer-events:none;font-size:16px";
    // Keep an IME target in the surface's shadow root for embedded C++ fields.
    canvas.insertAdjacentElement("afterend", editor);
    canvas.tabIndex = Module.lgEmbedded ? -1 : 0;
    canvas.style.touchAction = Module.lgEmbedded ? "pan-y pinch-zoom" : "none";
    function focus() {
        const mode = Module._lg_editing();
        editor.type = mode === 2 ? "password" : "text";
        if (mode && Module.lgEmbedded)
            editor.setAttribute("aria-label", Module.lgFieldLabel?.() || "Edit text");
        (mode ? editor : canvas).focus({preventScroll: true});
    }
    Module.lgFocusEditor = focus;
    function key(code, mask, text) {
        Module.ccall("lg_key", null, ["number", "number", "string"], [code, mask, text]);
        if (!Module.lgEmbedded) focus();
    }
    function keydown(e) {
        Module.lgKeyboardFocus = !Module.lgEmbedded;
        if (e.isComposing || e.key === "Dead") return;
        const shortcut = e.metaKey || e.ctrlKey;
        const ch = [...e.key].length === 1 ? e.key : "";
        if (shortcut && !/^[afzy]$/i.test(ch)) return;
        if (e.key === "Tab" && (Module.lgEmbedded || !Module._lg_editing())) return;
        if (!shortcut && ch && e.target === editor) return;
        if (!ch && !Object.hasOwn(keys, e.key)) return;
        e.preventDefault();
        key(e.code === "NumpadEnter" ? 76 : keys[e.key] || 0, mods(e), ch);
    }
    Module.lgKeydown = keydown;
    canvas.addEventListener("keydown", keydown);
    editor.addEventListener("keydown", keydown);
    editor.addEventListener("input", e => {
        if (e.isComposing || !editor.value) return;
        const text = editor.value;
        editor.value = "";
        key(0, 0, text);
    });
    editor.addEventListener("beforeinput", e => {
        if (e.isComposing) return;
        if (e.inputType === "deleteContentBackward" || e.inputType === "insertLineBreak") {
            e.preventDefault();
            key(e.inputType === "deleteContentBackward" ? 51 : 36, 0, "");
        }
    });
    for (const op of ["copy", "cut", "paste"]) editor.addEventListener(op, e => {
        e.preventDefault();
        const data = op === "paste" ? e.clipboardData.getData("text/plain") : "";
        const result = Module.ccall("lg_clipboard", "string", ["string", "string"],
            [{copy: "c", cut: "x", paste: "v"}[op], data]);
        if (op !== "paste" && result) e.clipboardData.setData("text/plain", result);
    });

    let owner = null, previous = null, clicks = 1;
    function pointer(type, e, dx = 0, dy = 0) {
        const r = canvas.getBoundingClientRect();
        const x = (e.clientX - r.left) * canvas.width / (scale * r.width);
        const y = (e.clientY - r.top) * canvas.height / (scale * r.height);
        Module._lg_pointer(type, x, y, dx, dy, clicks, mods(e));
    }
    function signal(type) { Module._lg_pointer(type, 0, 0, 0, 0, 1, 0); }
    function cancel() {
        if (owner === null) return;
        const id = owner;
        owner = null;
        signal(event.cancel);
        if (canvas.hasPointerCapture(id)) canvas.releasePointerCapture(id);
    }
    canvas.addEventListener("pointerdown", e => {
        if (!e.isPrimary || owner !== null || (e.button !== 0 && e.button !== 1)) return;
        e.preventDefault();
        Module.lgKeyboardFocus = false;
        owner = e.pointerId;
        canvas.setPointerCapture(owner);
        clicks = previous && e.timeStamp - previous.timeStamp < 450 &&
            Math.hypot(e.clientX - previous.clientX, e.clientY - previous.clientY) < 5 ? clicks + 1 : 1;
        previous = e;
        pointer(e.button === 1 ? event.middleDown : event.down, e);
        focus();
    });
    canvas.addEventListener("pointermove", e => {
        // A webview can miss pointerup while the mouse is outside its window.
        if (owner === e.pointerId && e.pointerType === "mouse" && !(e.buttons & 5)) cancel();
        if (e.isPrimary && (owner === null || owner === e.pointerId)) pointer(event.move, e);
    });
    canvas.addEventListener("pointerup", e => {
        if (owner !== e.pointerId) return;
        owner = null;
        pointer(e.button === 1 ? event.middleUp : event.up, e);
        if (e.pointerType === "touch") signal(event.leave);
        focus();
    });
    canvas.addEventListener("pointerleave", e => {
        if (owner === null && e.isPrimary) pointer(event.leave, e);
    });
    for (const name of ["pointercancel", "lostpointercapture"]) {
        canvas.addEventListener(name, e => { if (owner === e.pointerId) cancel(); });
    }
    canvas.addEventListener("contextmenu", e => { e.preventDefault(); pointer(event.menu, e); });
    canvas.addEventListener("wheel", e => {
        if (e.ctrlKey || Module.lgEmbedded) return;
        e.preventDefault();
        const unit = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? canvas.clientHeight : 1;
        pointer(event.scroll, e, -e.deltaX * unit, -e.deltaY * unit);
    }, {passive: false});
    Module.lgConnect = () => {
        if (connected) return;
        connected = true;
        lastSize = "";
        for (const [target, type, fn] of listeners) target.addEventListener(type, fn);
        observer.observe(canvas);
        preferences();
        resize();
        startHDR();
        wake();
    };
    Module.lgDisconnect = () => {
        connected = false;
        stopHDR();
        cancel();
        for (const [target, type, fn] of listeners) target.removeEventListener(type, fn);
        observer.disconnect();
        clearTimeout(timer);
        cancelAnimationFrame(frame);
        frame = 0;
    };
    Module.lgMount?.(Module);
    if (canvas.isConnected) Module.lgConnect();
};

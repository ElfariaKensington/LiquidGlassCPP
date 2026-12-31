(() => {
    const $ = selector => document.querySelector(selector);
    const studio = $("#studio"), sample = $("#sample"), stage = $("#stage");
    const shape = $(".shape"), bend = $(".bend"), frost = $(".frost");
    const family = $(".family"), lights = $(".lights"), hint = $("#hint");
    const upload = $("#upload"), file = $("#file"), dialog = $("#code-dialog");
    const phone = matchMedia("(max-width: 800px)");
    const backgrounds = ["Iris", "Ember", "Lagoon", "Midnight"];
    const tints = [
        ["Clear", ""], ["Pearl", "#ffffff"], ["Rose", "#ff587f"],
        ["Amber", "#ffab3d"], ["Mint", "#2ac49c"], ["Blue", "#2187ff"], ["Violet", "#9162ff"]
    ];
    const clamp = (v, lo, hi) => Math.max(lo, Math.min(v, hi));
    const swatches = [];
    const thumbnails = [];
    let tint = 0, scene = 0, image = null, paper, pixels, timer, resizeTimer;
    let drag = null, x = .5, y = .5;

    function notice(text) {
        clearTimeout(timer);
        $("#notice").textContent = text;
        timer = setTimeout(() => { $("#notice").textContent = ""; }, 3500);
    }

    function option(name, index, choose) {
        const button = document.createElement("button");
        button.title = name;
        button.setAttribute("aria-label", name);
        button.onclick = () => choose(index);
        return button;
    }

    function chooseTint(i) {
        tint = i;
        const [name, value] = tints[i];
        swatches.forEach((el, n) => el.setAttribute("aria-pressed", i === n));
        $("#tint-name").textContent = name;
        if (value) sample.setAttribute("tint", value + "75");
        else sample.removeAttribute("tint");
        place();
    }

    function adjust() {
        $("#bend-value").value = bend.value + " px";
        $("#blur-value").value = frost.value + "%";
        sample.setAttribute("refraction", bend.value);
        sample.setAttribute("frost", frost.value / 100);
        sample.toggleAttribute("matte", !lights.checked);
    }

    function setSample(name, value) {
        if (sample.getAttribute(name) !== String(value)) sample.setAttribute(name, value);
    }

    function place() {
        const area = stage.getBoundingClientRect(), root = studio.getBoundingClientRect();
        studio.canvas.style.touchAction = root.height > window.innerHeight + 2 ? "pan-y pinch-zoom" : "none";
        const pill = shape.value === 0, tile = shape.value === 2;
        const size = phone.matches ? 108 : 164;
        const w = pill ? Math.min(area.width - 34, phone.matches ? 238 : 302) : size;
        const h = pill ? (phone.matches ? 78 : 100) : size;
        const cx = area.left - root.left + clamp(x * area.width, w/2 + 5, area.width - w/2 - 5);
        const cy = area.top - root.top + clamp(y * area.height, h/2 + 4, area.height - h/2 - 4);
        const position = {
            width: w + "px", height: h + "px", left: cx + "px", top: cy + "px",
            borderRadius: (tile ? size*.25 : h/2) + "px"
        };
        for (const [key, value] of Object.entries(position)) {
            if (sample.style[key] !== value) sample.style[key] = value;
        }
        const title = pill ? "Liquid Glass" : "";
        if (sample.textContent !== title) sample.textContent = title;
        setSample("font-size", phone.matches ? 22 : 28);
        setSample("icon-size", pill ? (phone.matches ? 27 : 36) : Math.round(h * .45));
        setSample("radius", Math.round(tile ? size*.25 : h/2));
        hint.style.left = cx + "px";
        hint.style.top = (cy + h/2 + 21) + "px";
        // Pick contrasting ink for a moved control, including imported photos.
        if (!pixels) return;
        const luma = (u,v) => {
            const i = (clamp(Math.floor(v/root.height*pixels.height), 0, pixels.height-1)*pixels.width +
                       clamp(Math.floor(u/root.width*pixels.width), 0, pixels.width-1))*4;
            const d = pixels.data;
            return (.21*d[i] + .72*d[i+1] + .07*d[i+2])/255;
        };
        let brightness = (luma(cx,cy) + luma(cx-w*.22,cy) + luma(cx+w*.22,cy))/3;
        if (tint) brightness = .56*brightness + .44*[0,1,.51,.74,.61,.47,.47][tint];
        setSample("foreground", brightness > .63 ? "#18172b" : "#ffffff");
        hint.classList.toggle("ink", luma(cx,cy+h/2+30) > .62);
    }

    function paint() {
        const rect = studio.getBoundingClientRect();
        const density = Math.min(devicePixelRatio || 1, 2, Math.sqrt(3600000/(rect.width*rect.height)));
        const w = Math.max(1,Math.round(rect.width*density)), h = Math.max(1,Math.round(rect.height*density));
        if (scene === backgrounds.length && image) {
            const canvas = document.createElement("canvas");
            canvas.width = w; canvas.height = h;
            const ctx = canvas.getContext("2d");
            const k = Math.max(w/image.width, h/image.height);
            ctx.fillStyle = "#d6e4ff";
            ctx.fillRect(0, 0, w, h);
            ctx.drawImage(image, (w-image.width*k)/2, (h-image.height*k)/2, image.width*k, image.height*k);
            pixels = ctx.getImageData(0, 0, w, h);
        } else pixels = paper(scene, w, h, phone.matches);
        studio.setBackdrop(pixels);
        studio.classList.toggle("dark-art", scene === 3 || scene === backgrounds.length);
        thumbnails.forEach((button, i) => button.setAttribute("aria-pressed", scene === i));
        upload.setAttribute("aria-pressed", scene === backgrounds.length);
        place();
    }

    function chooseScene(i) {
        scene = i;
        paint();
    }
    upload.onclick = () => file.click();
    file.onchange = async () => {
        const photo = file.files[0];
        if (!photo) return;
        file.value = "";
        try {
            const bitmap = await createImageBitmap(photo);
            image?.close();
            image = bitmap;
            chooseScene(backgrounds.length);
        } catch { notice("Choose an image your browser can open."); }
    };

    function reset() {
        x = .5; y = .5;
        shape.value = 0; lights.checked = true;
        bend.value = 36; frost.value = 12;
        hint.classList.remove("hide");
        chooseTint(0);
        adjust();
    }
    $("#reset-button").onclick = reset;
    shape.addEventListener("change", place);
    bend.addEventListener("input", adjust);
    frost.addEventListener("input", adjust);
    lights.addEventListener("change", adjust);
    family.addEventListener("change", () => {
        studio.setAttribute("platform", family.value ? "ios" : "desktop");
    });

    function hit(e) {
        const rect = sample.getBoundingClientRect();
        return e.clientX >= rect.left && e.clientX <= rect.right &&
               e.clientY >= rect.top && e.clientY <= rect.bottom;
    }
    studio.addEventListener("pointerdown", e => {
        if (!e.isPrimary || e.button !== 0 || !hit(e) || !e.composedPath().includes(studio.canvas)) return;
        const r = sample.getBoundingClientRect();
        drag = {id:e.pointerId, dx:e.clientX-r.left-r.width/2, dy:e.clientY-r.top-r.height/2, x, y};
    });
    studio.addEventListener("pointermove", e => {
        if (!e.isPrimary) return;
        studio.classList.toggle("over-sample", hit(e));
        if (drag?.id !== e.pointerId) return;
        const area = stage.getBoundingClientRect();
        x = clamp((e.clientX-drag.dx-area.left) / area.width, 0, 1);
        y = clamp((e.clientY-drag.dy-area.top) / area.height, 0, 1);
        hint.classList.add("hide");
        place();
    });
    function release(e) {
        if (!drag || (e.pointerId != null && e.pointerId !== drag.id)) return;
        if (e.type !== "pointerup") {
            x = drag.x; y = drag.y;
            place();
        }
        drag = null;
    }
    for (const ev of ["pointerup","pointercancel","lostpointercapture"]) studio.addEventListener(ev,release);
    window.addEventListener("blur",release);
    window.addEventListener("keydown", e => { if (e.key === "Escape") release(e); });
    sample.addEventListener("keydown", e => {
        if (!["ArrowUp","ArrowDown","ArrowLeft","ArrowRight"].includes(e.key)) return;
        e.preventDefault();
        x = clamp(x + ((e.key === "ArrowRight") - (e.key === "ArrowLeft")) * .04,0,1);
        y = clamp(y + ((e.key === "ArrowDown") - (e.key === "ArrowUp")) * .04,0,1);
        hint.classList.add("hide");
        place();
    });

    const full = $("#fullscreen");
    if (!document.fullscreenEnabled) full.hidden = true;
    full.onclick = async () => {
        try {
            if (document.fullscreenElement) await document.exitFullscreen();
            else await document.documentElement.requestFullscreen();
        } catch { notice("Full screen is unavailable."); }
    };
    document.addEventListener("fullscreenchange", () => {
        const expanded = !!document.fullscreenElement;
        full.title = expanded ? "Exit full screen" : "Full screen";
        full.setAttribute("aria-label", full.title);
        full.querySelector("use").setAttribute("href", expanded ? "#collapse" : "#expand");
    });

    const snippet = $("#snippet");
    $("#show-code").onclick = () => {
        const attrs = ["icon", "radius", "font-size", "icon-size", "refraction", "frost", "tint", "foreground"];
        const params = attrs.filter(n => sample.hasAttribute(n)).map(n => n+'="'+sample.getAttribute(n)+'"');
        const css = "width:"+sample.style.width+";height:"+sample.style.height;
        snippet.textContent = [
            '<script defer src="liquid-glass.js"></script>',
            '<lg-surface platform="'+studio.getAttribute("platform")+'" backdrop="mesh">',
            '  <lg-button raised clear'+(lights.checked ? "" : " matte")+' aria-label="Liquid Glass"',
            '    '+params.slice(0,4).join(" "),
            '    '+params.slice(4).join(" "),
            '    style="'+css+'">'+sample.textContent+'</lg-button>',
            '</lg-surface>'
        ].join("\n");
        $("#copy-button span").textContent = "Copy HTML";
        dialog.showModal();
    };
    $("#dismiss").onclick = () => dialog.close();
    dialog.onclick = e => {
        const b = dialog.getBoundingClientRect();
        if (e.clientX < b.left || e.clientX > b.right || e.clientY < b.top || e.clientY > b.bottom) dialog.close();
    };
    $("#copy-button").onclick = async () => {
        try {
            await navigator.clipboard.writeText(snippet.textContent);
            $("#copy-button span").textContent = "Copied";
        } catch {
            getSelection().selectAllChildren(snippet);
            $("#copy-button span").textContent = "Press Ctrl/Cmd + C";
        }
    };

    function start() {
        try {
            paper = createWallpaperRenderer();
            tints.forEach(([name, color],i) => {
                const button = option(name, i, chooseTint);
                if (color) button.style.backgroundColor = color;
                button.innerHTML = '<svg><use href="#check"/></svg>';
                $(".colors").append(button);
                swatches.push(button);
            });
            backgrounds.forEach((name,i) => {
                const button = option(name, i, chooseScene);
                const thumb = document.createElement("canvas");
                thumb.width = thumb.height = 112;
                thumb.getContext("2d").putImageData(paper(i,112,112),0,0);
                button.append(thumb);
                upload.before(button);
                thumbnails.push(button);
            });
            reset();
            paint();
            let initial = true;
            new ResizeObserver(() => {
                if (initial) { initial = false; return; }
                place();
                clearTimeout(resizeTimer);
                resizeTimer = setTimeout(paint, 100);
            }).observe(studio);
        } catch (err) {
            console.error(err);
            notice("Could not draw the background. Check WebGL 2 support.");
        }
    }
    if (studio.hasAttribute("ready")) start();
    else studio.addEventListener("lg-ready", start, {once:true});
})();

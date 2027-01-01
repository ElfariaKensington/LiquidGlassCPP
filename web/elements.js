// Appended to the modularized Emscripten bundle. One WebGL context per
// surface, shared by its controls. Attributes remain the public source of truth.
(() => {
    const types = ["lg-button", "lg-switch", "lg-slider", "lg-segmented", "lg-pages", "lg-glass",
        "lg-field", "lg-search", "lg-toolbar", "lg-tabs", "lg-checkbox", "lg-progress",
        "lg-menu", "lg-sidebar", "lg-navigation", "lg-textarea", "lg-radio", "lg-push", "lg-popup",
        "lg-date", "lg-time", "lg-table", "lg-outline", "lg-sheet", "lg-popover", "lg-cover", "lg-alert", "lg-confirm"];
    const panels = ["lg-sheet","lg-popover","lg-cover","lg-alert","lg-confirm"];
    const typeSet = new Set(types);
    const panelSet = new Set(panels);
    const choiceSet = new Set(["lg-segmented","lg-tabs","lg-toolbar","lg-menu","lg-popup","lg-navigation","lg-sidebar"]);
    const setAttr = (el, name, value) => {
        const s = String(value);
        if (el.getAttribute(name) !== s) el.setAttribute(name, s);
    };
    const field = type => type === "lg-field" || type === "lg-search" || type === "lg-textarea";
    const stringValue = type => field(type) || type === "lg-date" || type === "lg-time";
    const toggle = type => type === "lg-switch" || type === "lg-checkbox" || type === "lg-radio";
    const roles = {"lg-button":"button", "lg-switch":"switch", "lg-checkbox":"checkbox",
        "lg-field":"textbox", "lg-search":"searchbox", "lg-progress":"progressbar", "lg-radio":"radio",
        "lg-textarea":"textbox","lg-push":"button","lg-menu":"button","lg-popup":"button",
        "lg-date":"textbox","lg-time":"textbox","lg-table":"grid","lg-outline":"tree","lg-navigation":"toolbar"};
    const attributes = ["platform", "theme", "backdrop", "src", "value", "min", "max", "step",
        "radius", "refraction", "frost", "tint", "foreground", "font-size", "icon-size", "matte", "overlay", "raised",
        "labels", "count", "disabled", "checked", "clear", "prominent", "icon", "class", "style", "hidden",
        "dispersion", "lens", "prism", "placeholder", "icons", "accent", "selection", "trailing", "selectable",
        "anchor", "message", "destructive", "open", "name", "widths"];
    function number(el, name, fallback) {
        const value = Number(el.getAttribute(name) ?? fallback);
        return Number.isFinite(value) ? value : fallback;
    }
    function color(value) {
        if (!/^#(?:[a-f0-9]{6}|[a-f0-9]{8})$/i.test(value)) return null;
        return parseInt(value.slice(1).padEnd(8, "f"), 16);
    }
    function optional(el, name, lo, hi) {
        return el.hasAttribute(name) ? Math.min(hi, Math.max(lo, number(el, name, lo))) : null;
    }
    for (const type of types) {
        customElements.define(type, class extends HTMLElement {
            get checked() { return this.hasAttribute("checked"); }
            set checked(value) { this.toggleAttribute("checked", !!value); }
            get disabled() { return this.hasAttribute("disabled"); }
            set disabled(value) { this.toggleAttribute("disabled", !!value); }
            get open() { return this.hasAttribute("open"); }
            set open(value) { this.toggleAttribute("open",!!value); }
            get rows() { return this._rows || []; }
            set rows(value) {
                if (!Array.isArray(value) || !value.every(Array.isArray)) throw TypeError("Expected rows of cells");
                this._rows = value.map(row => row.map(String));
                this.parentElement?.refresh?.();
            }
            get value() {
                if (toggle(type)) return Number(this.checked);
                if (stringValue(type)) return this.getAttribute("value") || "";
                return number(this, "value", number(this, "min", 0));
            }
            set value(v) {
                if (toggle(type)) this.checked = !!v;
                else this.setAttribute("value", String(v));
            }
        });
    }

    class Surface extends HTMLElement {
        constructor() {
            super();
            this.items = new Map();
            this.slots = [];
            this.scaleX = this.scaleY = 1;
            const shadow = this.attachShadow({mode: "open"});
            shadow.innerHTML = [
                "<style>",
                ":host {display:flex;align-items:center;justify-content:center;flex-wrap:wrap;",
                "gap:18px;padding:24px;position:relative;isolation:isolate;overflow:hidden}",
                "canvas {position:absolute;inset:0;display:block;width:100%;height:100%;z-index:-1;outline:none}",
                "::slotted(:is(" + types.join(",") + ")) {",
                "display:inline-block;box-sizing:border-box;pointer-events:none;user-select:none;",
                "border-radius:100px;color:transparent;white-space:nowrap;font:600 15px system-ui}",
                "::slotted([hidden]) {display:none}",
                "::slotted(:is(" + types.join(",") + "):focus) {outline:none}",
                "::slotted(:is(" + types.join(",") + "):focus-visible) {",
                "box-shadow:0 5px 0 -2px var(--lg-keyboard-color,#245ce0)}",
                "::slotted(lg-button) {height:36px;min-width:86px;padding-inline:22px}",
                "::slotted(lg-button[icon]) {padding-inline:35px}",
                "::slotted(lg-slider) {width:190px;height:32px}",
                "::slotted(lg-segmented) {width:264px;height:30px}",
                "::slotted(lg-switch) {width:54px;height:24px}",
                "::slotted(lg-glass) {width:160px;height:72px;color:inherit}",
                "::slotted(lg-pages) {width:var(--lg-pages-width,63px);height:32px}",
                "::slotted(lg-pages:focus-visible) {box-shadow:none;background:linear-gradient(currentColor,currentColor) center bottom/12px 2px no-repeat;color:var(--lg-keyboard-color,#245ce0)}",
                "::slotted(lg-tabs) {width:320px;height:62px}",
                "::slotted(lg-toolbar) {width:210px;height:46px}",
                "::slotted(:is(lg-field,lg-search)) {width:244px;height:44px}",
                "::slotted(:is(lg-checkbox,lg-radio)) {padding-inline-start:28px;height:32px}",
                "::slotted(:is(lg-date,lg-time,lg-popup,lg-push)) {width:152px;height:40px}",
                "::slotted(lg-menu) {width:46px;height:46px}",
                "::slotted(lg-navigation) {width:100%;height:52px}",
                "::slotted(lg-textarea) {width:100%;height:92px;border-radius:16px}",
                "::slotted(:is(lg-table,lg-outline,lg-sidebar)) {width:100%;height:260px;border-radius:12px}",
                "::slotted(:is(" + panels.join(",") + ")) {position:absolute;inset:0;width:100%;height:100%;overflow:hidden}",
                "::slotted(lg-progress) {width:200px;height:6px}",
                ":host([platform=ios]) ::slotted(lg-switch) {width:64px;height:28px}",
                ":host([platform=ios]) ::slotted(lg-button) {height:44px}",
                ":host([platform=ios]) ::slotted(lg-segmented) {height:36px}",
                "</style><canvas part='canvas' aria-hidden='true'></canvas><slot></slot><span role='status'></span>"
            ].join("");
            this.canvas = shadow.querySelector("canvas");
            this.status = shadow.querySelector("[role=status]");
            this.status.hidden = true;
            this.canvas.addEventListener("click", e => e.stopPropagation());
            // A drag can generate many attribute changes between paints.
            // Reconcile them once, immediately before the next C++ frame.
            const schedule = () => {
                this.pending = true;
                this.module?.lgWake();
            };
            this.watch = new MutationObserver(schedule);
            this.size = new ResizeObserver(schedule);
            this.addEventListener("focusin", e => {
                const item = this.items.get(e.target);
                if (item) {
                    this.module.focusControl(item.id);
                    if (field(e.target.localName)) this.module.lgFocusEditor();
                }
            });
            this.addEventListener("focusout", e => {
                if ((this.items.has(e.target) || e.target === this) && e.relatedTarget !== this)
                    this.module.focusControl(-1);
            });
            this.addEventListener("keydown", e => {
                if (this.items.has(e.target) && e.key !== "Tab") this.module.lgKeydown(e);
            });
        }

        connectedCallback() {
            // Hidden dialogs do not need a WebGL context or a WASM instance
            // until their surface has a layout box.
            if (!this.module && !this.loading) {
                const bounds = this.canvas.getBoundingClientRect();
                if (!bounds.width || !bounds.height) {
                    this.deferred ??= new ResizeObserver(entries => {
                        if (!this.isConnected || !entries.some(e=>e.contentRect.width && e.contentRect.height)) return;
                        this.deferred.disconnect();
                        this.connectedCallback();
                    });
                    this.deferred.observe(this.canvas);
                    return;
                }
            }
            this.watch.observe(this, {subtree: true, childList: true, characterData: true,
                                      attributes: true, attributeFilter: attributes});
            if (this.module) {
                for (const el of this.items.keys()) this.size.observe(el);
                this.module.lgConnect();
                this.refresh();
                return;
            }
            if (this.loading) return;
            this.loading = true;
            const error = reason => {
                this.status.textContent = String(reason);
                this.status.hidden = false;
                this.dispatchEvent(new CustomEvent("lg-error", {detail: String(reason)}));
            };
            LiquidGlassModule({
                canvas: this.canvas,
                lgEmbedded: true,
                lgError: error,
                lgMount: instance => { this.module = instance; },
                lgFieldLabel: () => {
                    const el = this.querySelector("lg-field:focus,lg-search:focus,lg-textarea:focus");
                    return el?.getAttribute("aria-label") || el?.getAttribute("placeholder");
                },
                lgBeforeFrame: () => { if (this.pending) this.refresh(); },
                lgLayout: (x, y) => {
                    this.scaleX = x;
                    this.scaleY = y;
                    this.refresh();
                },
                lgEmit: (id, type, value) => {
                    const el = this.slots[id]?.element;
                    if (!el || el.disabled) return;
                    if (type === "click") return el.click();
                    if (type === "expanded") return el.setAttribute("aria-expanded",String(!!value));
                    if (type === "submit") return el.dispatchEvent(new Event("submit"));
                    if (type === "close") {
                        // A native dismissal can close the host dialog before
                        // another layout pass. Reopening must always sync.
                        this.slots[id].signature = null;
                        el.open = false;
                    }
                    if (["close","expand","collapse"].includes(type))
                        return el.dispatchEvent(new CustomEvent(type,{detail:value}));
                    if (el.localName === "lg-radio" && value) {
                        for (const peer of this.querySelectorAll("lg-radio"))
                            if (peer !== el && peer.getAttribute("name") === el.getAttribute("name")) peer.checked = false;
                    }
                    if (el.value !== value) el.value = value;
                    el.dispatchEvent(new Event(type, {bubbles: true, composed: true}));
                },
                lgReady: () => {
                    this.toggleAttribute("ready", true);
                    this.dispatchEvent(new Event("lg-ready"));
                }
            }).catch(error);
        }
        disconnectedCallback() {
            this.deferred?.disconnect();
            this.watch.disconnect();
            this.size.disconnect();
            this.module?.lgDisconnect();
        }

        // ImageData lets a drawing app supply a live canvas without a PNG round trip.
        // Canvases, ImageBitmaps, and images try a direct GPU upload first.
        setBackdrop(image) {
            if (!this.module || !image) return false;
            this.fetching?.abort();
            if (image instanceof ImageData)
                return this.module.setPixels(image.width, image.height, image.data);
            const w = image.width || image.naturalWidth || 0;
            const h = image.height || image.naturalHeight || 0;
            if (!w || !h) return false;
            if (typeof this.module.setCanvasBackdrop === "function") {
                this.module.lgBackdropSource = image;
                try {
                    if (this.module.setCanvasBackdrop(w, h)) return true;
                } finally {
                    this.module.lgBackdropSource = null;
                }
            }
            if (typeof image.getContext === "function") {
                const ctx = image.getContext("2d");
                const data = ctx?.getImageData?.(0, 0, w, h);
                if (data) return this.module.setPixels(data.width, data.height, data.data);
            }
            return false;
        }

        async load(src) {
            this.source = src;
            this.fetching?.abort();
            const controller = this.fetching = new AbortController();
            this.module.setImage(null);
            if (!src) return;
            try {
                const response = await fetch(src, {signal: controller.signal});
                if (!response.ok) throw Error("Backdrop request failed");
                const bytes = new Uint8Array(await response.arrayBuffer());
                if (!controller.signal.aborted && !this.module.setImage(bytes))
                    throw Error("Use a PNG image for the backdrop");
            } catch (e) {
                if (!controller.signal.aborted) this.module.lgError(e.message);
            }
        }

        refresh() {
            if (!this.module || !this.isConnected) return;
            this.pending = false;
            const mod = this.module;
            const src = this.getAttribute("src");
            if (this.source !== src) this.load(src);
            const style = this.getAttribute("backdrop") || "", theme = this.getAttribute("theme") || "";
            if (this.configuredStyle !== style || this.configuredTheme !== theme) {
                this.configuredStyle = style;
                this.configuredTheme = theme;
                mod.configureSurface(style, theme);
            }
            const isMobile = el => (el.getAttribute("platform") || this.getAttribute("platform")) === "ios";
            for (const [el, slot] of this.items) {
                if (el.parentNode === this && slot.mobile === isMobile(el)) continue;
                slot.element = null;
                slot.signature = null;
                mod.syncControl(slot.id, null);
                this.size.unobserve(el);
                this.items.delete(el);
            }
            // Register newly added children and update CSS-driven page widths
            // before issuing the batched getBoundingClientRect read phase.
            const entries = [];
            for (const el of this.children) {
                const type = el.localName;
                if (!typeSet.has(type)) continue;
                const mobile = isMobile(el);
                let slot = this.items.get(el);
                if (!slot) {
                    slot = this.slots.find(s => !s.element && s.type === type && s.mobile === mobile);
                    if (!slot) {
                        slot = {id: mod.addControl(type, mobile), type, mobile};
                        this.slots.push(slot);
                    }
                    slot.element = el;
                    this.items.set(el, slot);
                    this.size.observe(el);
                }
                const count = Math.min(10000, Math.max(1, Math.trunc(number(el, "count", 3))));
                if (type === "lg-pages") {
                    const width = mod.pageWidth(count) + "px";
                    if (el.style.getPropertyValue("--lg-pages-width") !== width)
                        el.style.setProperty("--lg-pages-width", width);
                }
                entries.push({el, slot, type, count});
            }
            // Phase 1: batch all layout reads together to avoid forced reflows.
            const bounds = this.canvas.getBoundingClientRect();
            for (const item of entries) {
                const {el} = item;
                item.r = el.getBoundingClientRect();
                const anchorId = el.hasAttribute("anchor") ? el.getAttribute("anchor") : null;
                item.a = anchorId ? document.getElementById(anchorId)?.getBoundingClientRect() : null;
            }
            // Phase 2: apply attribute updates (only when changed) and sync WASM.
            for (const item of entries) {
                const {el, slot, type, count, r, a} = item;
                const labels = (el.getAttribute("labels") || "").split("|").map(s => s.trim());
                let min = number(el, "min", 0), max = Math.max(min, number(el, "max", 1));
                let value = el.value;
                const choices = choiceSet.has(type);
                if (type === "lg-pages" || choices) {
                    min = 0;
                    max = (type === "lg-pages" ? count : labels.length) - 1;
                    value = Math.trunc(value);
                }
                if (type === "lg-table" || type === "lg-outline") max = Math.max(0,el.rows.length-1);
                if (!stringValue(type)) value = Math.min(max, Math.max(min, value));
                if (panelSet.has(type)) {
                    setAttr(el,"role",type === "lg-alert" ? "alertdialog" : "dialog");
                    setAttr(el,"aria-hidden",!el.open);
                } else if (type !== "lg-glass") {
                    const nextTab = el.disabled || type === "lg-progress" ? -1 : 0;
                    if (el.tabIndex !== nextTab) el.tabIndex = nextTab;
                    setAttr(el,"role", roles[type] || "slider");
                    setAttr(el,"aria-disabled", el.disabled);
                    if (type === "lg-menu" || type === "lg-popup") {
                        setAttr(el,"aria-haspopup","menu");
                        if (!el.hasAttribute("aria-expanded")) setAttr(el,"aria-expanded","false");
                    }
                    if (toggle(type)) setAttr(el,"aria-checked", el.checked);
                    else if (stringValue(type)) {
                        setAttr(el,"aria-placeholder", el.getAttribute("placeholder") || "");
                        if (type === "lg-textarea") setAttr(el,"aria-multiline","true");
                    }
                    else if (!roles[type] || type === "lg-progress") {
                        setAttr(el,"aria-valuemin", min);
                        setAttr(el,"aria-valuemax", max);
                        setAttr(el,"aria-valuenow", value);
                        if (choices && labels[value] !== undefined) setAttr(el,"aria-valuetext", labels[value]);
                    }
                }
                const icon = el.getAttribute("icon") || "";
                const props = {
                    sidebar: type === "lg-sidebar", time: type === "lg-time",
                    rows: el.rows, widths: el.getAttribute("widths") || "", open: el.open, message: el.getAttribute("message") || "",
                    anchor: a ? [(a.left-bounds.left)*this.scaleX,(a.top-bounds.top)*this.scaleY,a.width*this.scaleX,a.height*this.scaleY] : null,
                    destructive: el.hasAttribute("destructive"),
                    x: (r.left - bounds.left) * this.scaleX, y: (r.top - bounds.top) * this.scaleY,
                    width: r.width * this.scaleX, height: r.height * this.scaleY,
                    label: el.textContent.trim(), labels: labels.join("|"), count,
                    placeholder: el.getAttribute("placeholder") || "", icons: el.getAttribute("icons") || "",
                    lens: el.hasAttribute("lens"), prism: el.hasAttribute("prism"), dispersion: optional(el, "dispersion", 0, 12),
                    accent: color(el.getAttribute("accent")), selection: color(el.getAttribute("selection")),
                    trailing: el.hasAttribute("trailing"), selectable: el.hasAttribute("selectable"),
                    icon: icon && !icon.includes(":") ? "sf:" + icon : icon,
                    disabled: el.disabled, clear: el.hasAttribute("clear"), overlay: el.hasAttribute("overlay"),
                    raised: el.hasAttribute("raised"), radius: optional(el, "radius", 0, 2048), refraction: optional(el, "refraction", -120, 120),
                    frost: optional(el, "frost", 0, 1), matte: el.hasAttribute("matte"),
                    tint: color(el.getAttribute("tint")), foreground: color(el.getAttribute("foreground")),
                    fontSize: optional(el, "font-size", 1, 160) || 0, iconSize: optional(el, "icon-size", 1, 256) || 0,
                    prominent: el.hasAttribute("prominent"), min, max, step: number(el, "step", 0), value
                };
                const signature = JSON.stringify(props);
                if (signature !== slot.signature) {
                    mod.syncControl(slot.id, props);
                    slot.signature = signature;
                }
            }
        }
    }
    customElements.define("lg-surface", Surface);
})();

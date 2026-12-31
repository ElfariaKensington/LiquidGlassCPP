// Appended to the modularized Emscripten bundle. One WebGL context per
// surface, shared by its controls. Attributes remain the public source of truth.
(() => {
    const types = ["lg-button", "lg-switch", "lg-slider", "lg-segmented", "lg-pages", "lg-glass",
        "lg-field", "lg-search", "lg-toolbar", "lg-tabs", "lg-checkbox", "lg-progress"];
    const field = type => type === "lg-field" || type === "lg-search";
    const toggle = type => type === "lg-switch" || type === "lg-checkbox";
    const roles = {"lg-button":"button", "lg-switch":"switch", "lg-checkbox":"checkbox",
        "lg-field":"textbox", "lg-search":"searchbox", "lg-progress":"progressbar"};
    const attributes = ["platform", "theme", "backdrop", "src", "value", "min", "max", "step",
        "radius", "refraction", "frost", "tint", "foreground", "font-size", "icon-size", "matte", "overlay", "raised",
        "labels", "count", "disabled", "checked", "clear", "prominent", "icon", "class", "style", "hidden",
        "dispersion", "lens", "placeholder", "icons", "accent", "selection", "trailing", "selectable"];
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
            get value() {
                if (toggle(type)) return Number(this.checked);
                if (field(type)) return this.getAttribute("value") || "";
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
                "::slotted(lg-checkbox) {padding-inline-start:28px;height:32px}",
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
                    const el = this.querySelector("lg-field:focus,lg-search:focus");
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
                    if (type === "submit") return el.dispatchEvent(new Event("submit"));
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
            this.watch.disconnect();
            this.size.disconnect();
            this.module?.lgDisconnect();
        }

        // ImageData lets a drawing app supply a live canvas without a PNG round trip.
        setBackdrop(image) {
            if (!this.module || !(image instanceof ImageData)) return false;
            this.fetching?.abort();
            return this.module.setPixels(image.width, image.height, image.data);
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
            const bounds = this.canvas.getBoundingClientRect();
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
            for (const el of this.children) {
                const type = el.localName;
                if (!types.includes(type)) continue;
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
                const labels = (el.getAttribute("labels") || "").split("|").map(s => s.trim());
                let min = number(el, "min", 0), max = Math.max(min, number(el, "max", 1));
                const count = Math.min(10000, Math.max(1, Math.trunc(number(el, "count", 3))));
                if (type === "lg-pages") {
                    const width = mod.pageWidth(count) + "px";
                    if (el.style.getPropertyValue("--lg-pages-width") !== width)
                        el.style.setProperty("--lg-pages-width", width);
                }
                const r = el.getBoundingClientRect();
                let value = el.value;
                const choices = ["lg-segmented","lg-tabs","lg-toolbar"].includes(type);
                if (type === "lg-pages" || choices) {
                    min = 0;
                    max = (type === "lg-pages" ? count : labels.length) - 1;
                    value = Math.trunc(value);
                }
                if (!field(type)) value = Math.min(max, Math.max(min, value));
                if (type !== "lg-glass") {
                    el.tabIndex = el.disabled || type === "lg-progress" ? -1 : 0;
                    el.setAttribute("role", roles[type] || "slider");
                    el.setAttribute("aria-disabled", String(el.disabled));
                    if (toggle(type)) el.setAttribute("aria-checked", String(el.checked));
                    else if (field(type)) el.setAttribute("aria-placeholder", el.getAttribute("placeholder") || "");
                    else if (type !== "lg-button") {
                        el.setAttribute("aria-valuemin", min);
                        el.setAttribute("aria-valuemax", max);
                        el.setAttribute("aria-valuenow", value);
                        if (choices) el.setAttribute("aria-valuetext", labels[value]);
                    }
                }
                const icon = el.getAttribute("icon") || "";
                const props = {
                    x: (r.left - bounds.left) * this.scaleX, y: (r.top - bounds.top) * this.scaleY,
                    width: r.width * this.scaleX, height: r.height * this.scaleY,
                    label: el.textContent.trim(), labels: labels.join("|"), count,
                    placeholder: el.getAttribute("placeholder") || "", icons: el.getAttribute("icons") || "",
                    lens: el.hasAttribute("lens"), dispersion: optional(el, "dispersion", 0, 12),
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

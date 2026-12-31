// Appended to the modularized Emscripten bundle. One WebGL context per
// surface, shared by its controls. Attributes remain the public source of truth.
(() => {
    const types = ["lg-button", "lg-switch", "lg-slider", "lg-segmented", "lg-pages", "lg-glass"];
    const attributes = ["platform", "theme", "backdrop", "src", "value", "min", "max", "step",
        "labels", "count", "disabled", "checked", "clear", "prominent", "icon", "class", "style", "hidden"];
    function number(el, name, fallback) {
        const value = Number(el.getAttribute(name) ?? fallback);
        return Number.isFinite(value) ? value : fallback;
    }
    for (const type of types) {
        customElements.define(type, class extends HTMLElement {
            get checked() { return this.hasAttribute("checked"); }
            set checked(value) { this.toggleAttribute("checked", !!value); }
            get disabled() { return this.hasAttribute("disabled"); }
            set disabled(value) { this.toggleAttribute("disabled", !!value); }
            get value() {
                if (type === "lg-switch") return Number(this.checked);
                return number(this, "value", number(this, "min", 0));
            }
            set value(v) {
                if (type === "lg-switch") this.checked = !!v;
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
                "::slotted(:is(lg-button,lg-slider,lg-segmented,lg-switch,lg-pages,lg-glass)) {",
                "display:inline-block;box-sizing:border-box;pointer-events:none;user-select:none;",
                "border-radius:100px;color:transparent;white-space:nowrap;font:600 15px system-ui}",
                "::slotted([hidden]) {display:none}",
                "::slotted(:focus-visible) {outline:2px solid #2988ff;outline-offset:3px}",
                "::slotted(lg-button) {height:36px;min-width:86px;padding-inline:22px}",
                "::slotted(lg-button[icon]) {padding-inline:35px}",
                "::slotted(lg-slider) {width:190px;height:32px}",
                "::slotted(lg-segmented) {width:264px;height:30px}",
                "::slotted(lg-switch) {width:54px;height:24px}",
                "::slotted(lg-glass) {width:160px;height:72px;color:inherit}",
                "::slotted(lg-pages) {width:154px;height:36px}",
                ":host([platform=ios]) ::slotted(lg-switch) {width:64px;height:28px}",
                ":host([platform=ios]) ::slotted(lg-button) {height:44px}",
                ":host([platform=ios]) ::slotted(lg-segmented) {height:36px}",
                "</style><canvas aria-hidden='true'></canvas><slot></slot><span role='status'></span>"
            ].join("");
            this.canvas = shadow.querySelector("canvas");
            this.status = shadow.querySelector("[role=status]");
            this.status.hidden = true;
            this.canvas.addEventListener("click", e => e.stopPropagation());
            this.watch = new MutationObserver(() => this.refresh());
            this.size = new ResizeObserver(() => this.refresh());
            this.addEventListener("focusin", e => {
                const item = this.items.get(e.target);
                if (item) this.module.focusControl(item.id);
            });
            this.addEventListener("focusout", e => {
                if (this.items.has(e.target) && e.relatedTarget !== this)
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
                lgLayout: (x, y) => {
                    this.scaleX = x;
                    this.scaleY = y;
                    this.refresh();
                },
                lgEmit: (id, type, value) => {
                    const el = this.slots[id]?.element;
                    if (!el || el.disabled) return;
                    if (type === "click") return el.click();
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
            const mod = this.module;
            const bounds = this.canvas.getBoundingClientRect();
            const src = this.getAttribute("src");
            if (this.source !== src) this.load(src);
            mod.configureSurface(this.getAttribute("backdrop") || "", this.getAttribute("theme") || "");
            const mobile = this.getAttribute("platform") === "ios";
            for (const [el, slot] of this.items) {
                if (el.parentNode === this && slot.mobile === mobile) continue;
                slot.element = null;
                mod.syncControl(slot.id, null);
                this.size.unobserve(el);
                this.items.delete(el);
            }
            for (const el of this.children) {
                const type = el.localName;
                if (!types.includes(type)) continue;
                let slot = this.items.get(el);
                if (!slot) {
                    slot = this.slots.find(s => !s.element && s.type === type && s.mobile === mobile);
                    if (!slot) {
                        slot = {id: mod.addControl(type, mobile), type, mobile};
                        this.slots.push(slot);
                    }
                    slot.element = el;
                    this.items.set(el, slot);
                }
                this.size.observe(el);
                const r = el.getBoundingClientRect();
                const labels = (el.getAttribute("labels") || "").split("|").map(s => s.trim());
                let min = number(el, "min", 0), max = Math.max(min, number(el, "max", 1));
                const count = Math.min(10000, Math.max(1, Math.trunc(number(el, "count", 3))));
                let value = el.value;
                if (type === "lg-pages" || type === "lg-segmented") {
                    min = 0;
                    max = (type === "lg-pages" ? count : labels.length) - 1;
                    value = Math.trunc(value);
                }
                value = Math.min(max, Math.max(min, value));
                if (type !== "lg-glass") {
                    const button = type === "lg-button", toggle = type === "lg-switch";
                    el.tabIndex = el.disabled ? -1 : 0;
                    el.setAttribute("role", button ? "button" : toggle ? "switch" : "slider");
                    el.setAttribute("aria-disabled", String(el.disabled));
                    if (toggle) el.setAttribute("aria-checked", String(el.checked));
                    else if (!button) {
                        el.setAttribute("aria-valuemin", min);
                        el.setAttribute("aria-valuemax", max);
                        el.setAttribute("aria-valuenow", value);
                        if (type === "lg-segmented") el.setAttribute("aria-valuetext", labels[value]);
                    }
                }
                const icon = el.getAttribute("icon") || "";
                mod.syncControl(slot.id, {
                    x: (r.left - bounds.left) * this.scaleX, y: (r.top - bounds.top) * this.scaleY,
                    width: r.width * this.scaleX, height: r.height * this.scaleY,
                    label: el.textContent.trim(), labels: labels.join("|"), count,
                    icon: icon && !icon.includes(":") ? "sf:" + icon : icon,
                    disabled: el.disabled, clear: el.hasAttribute("clear"),
                    prominent: el.hasAttribute("prominent"), min, max, step: number(el, "step", 0), value
                });
            }
            mod.lgWake();
        }
    }
    customElements.define("lg-surface", Surface);
})();

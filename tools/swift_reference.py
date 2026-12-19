"""Build an offline, searchable Swift API reference from the local macOS SDK."""
import argparse
import json
import platform
import re
import subprocess
import tempfile
from pathlib import Path

MODULES = ("SwiftUI", "SwiftUICore", "AppKit")

# A link describes a related C++ entry point, never an assertion of API parity.
# Match by exported path so multiple Swift overloads share the same guidance.
LINKS = {}


def link(owner, **members):
    for member, target in members.items():
        LINKS[owner + "." + member] = target


link("Glass", regular="GlassVariant::Regular", clear="GlassVariant::Clear",
     identity="GlassEffect.identity", **{"interactive(_:)": "GlassStyleOverride.effectIsInteractive",
     "tint(_:)": "GlassStyleOverride.tintColor"})
link("NSGlassEffectView", style="GlassStyleOverride.variant", tintColor="GlassStyleOverride.tintColor",
     effectIsInteractive="GlassStyleOverride.effectIsInteractive", contentView="GlassEffect.content",
     cornerRadius="GlassStyleOverride.cornerRadius")
link("NSGlassEffectContainerView", spacing="GlassEffect.drawGroup spacing (smooth union, 8 per batch)",
     contentView="GlassEffect.content (once per frame)")
link("NSMenuItem", title="ContextMenu::Item.label", action="ContextMenu::Item.action",
     image="ContextMenu::Item.artwork or symbol", isEnabled="ContextMenu::Item.enabled",
     isHidden="ContextMenu::Item.hidden", isSectionHeader="ContextMenu::Item.isSectionHeader",
     keyEquivalent="ContextMenu::Item.shortcut.key (active panel)", tag="ContextMenu::Item.id",
     keyEquivalentModifierMask="ContextMenu::Shortcut modifiers", state="ContextMenu::Item.checked (binary)",
     submenu="ContextMenu::Item.children", view="ContextMenu::Item.customContent (drawing)",
     **{"separator()":"ContextMenu.addSeparator()"})
link("NSMenu", items="ContextMenu.items", minimumWidth="ContextMenu::Style.minimumWidth",
     showsStateColumn="ContextMenu::Style.showsStateColumn", font="ContextMenu::Style.fontSize / fontWeight",
     **{"addItem(_:)":"ContextMenu.addItem()", "removeAllItems()":"ContextMenu.clear()",
        "cancelTracking()":"ContextMenu.close()"})
link("NSPopover", animates="PopoverMenu.style.animates / revealCurve / revealDuration",
     behavior="PopoverMenu.style.dismissOnOutsideClick / dismissOnFocusLoss", isShown="PopoverMenu.isOpen()",
     positioningRect="PopoverMenu.open(anchor, ...) (point)", **{"close()":"PopoverMenu.close()"})
link("NSTabViewItem", tabState="Tab.state()", view="Tab.addItem() for label contents",
     **{"drawLabel(_:in:)":"Tab::Item.drawWithState"})
link("NSControl", isEnabled="setEnabled(bool) on interactive controls", action="onClick or onChange callbacks",
     **{"performClick(_:)":"GlassButton.performClick()"})
link("NSButton", title="GlassButtonConfig.label", image="GlassButtonConfig.icon / GlassButton.drawLabel",
     state="GlassButton.setSelected() / Switch.setValue()", contentTintColor="GlassButtonConfig.labelColor")
link("NSSlider", minValue="Slider.setRange()", maxValue="Slider.setRange()", neutralValue="Slider.neutralValue",
     numberOfTickMarks="Slider.ticks", trackFillColor="SliderConfig.fillColor", knobThickness="SliderConfig.thumbHeight")
link("NSSwitch", state="Switch.setValue() / value()")
link("NSSegmentedControl", selectedSegment="SegmentedControl.setValue()", segmentCount="SegmentedControl.labels",
     **{"setEnabled(_:forSegment:)":"SegmentedControl.setSegmentEnabled()"})
link("NSTextField", textColor="TextFieldConfig.textColor", backgroundColor="TextFieldConfig.fillColor",
     **{"selectText(_:)":"TextEditState.selectAll()"})
link("NSBox", cornerRadius="CardConfig.cornerRadius", contentViewMargins="CardConfig.padding",
     fillColor="CardConfig.fillColor", borderColor="CardConfig.borderColor", borderWidth="CardConfig.borderWidth")
link("NSWindow", title="WindowConfig.title", minSize="WindowConfig.minWidth / minHeight",
     hasShadow="WindowConfig.hasShadow (host dependent)", isKeyWindow="ElementContext.windowActive (host supplied)",
     **{"standardWindowButton(_:)":"TrafficLightsConfig + drawTrafficLights() / hitTestTrafficLights()"})
link("NSProgressIndicator", doubleValue="ProgressTrack.value", minValue="ProgressTrack.minimum",
     maxValue="ProgressTrack.maximum")
link("View", **{"glassEffect(_:in:)":"GlassEffect.draw() (rounded rectangles)",
     "contextMenu(menuItems:)":"ContextMenu.addItem() + open()", "buttonStyle(_:)":"GlassButton.resolveStyle / drawLabel",
     "toggleStyle(_:)":"Switch.drawTrack / drawThumb / drawLabel", "progressViewStyle(_:)":"ProgressTrack",
     "groupBoxStyle(_:)":"CardConfig + drawCardSurface()", "textFieldStyle(_:)":"TextField.config",
     "pickerStyle(_:)":"SegmentedControl / ContextMenu::Item.picker", "help(_:)":"drawToolTipLabel()",
     "disabled(_:)":"setEnabled(false) per control", "contentShape(_:eoFill:)":"GlassButton.hitTest / Tab::Item.hitTest",
     "animation(_:value:)":"Animated<T>.animateTo() (explicit clock)",
     "onHover(perform:)":"ControlState.hovered", "badge(_:)":"drawToolbarBadge() / SidebarItem.badge",
     "toolbar(content:)":"ToolbarConfig + layoutToolbarItems()", "listRowBackground(_:)":"SidebarItem.customBackground",
     "listRowInsets(_:)":"SidebarItemStyle.padLeft / padRight", "tint(_:)":"GlassStyleOverride.tintColor (material)"})
for name in ["linear", "easeIn", "easeInOut", "easeOut", "spring"]:
    link("Animation", **{name:"Animation::" + name + "()"})
link("Animation", **{"delay(_:)":"Playback.delay", "speed(_:)":"Playback.speed",
     "repeatCount(_:autoreverses:)":"Playback.repeats / autoreverses",
     "repeatForever(autoreverses:)":"Playback.repeats = 0",
     "timingCurve(_:_:_:_:duration:)":"Animation::timingCurve() + Playback.duration"})
for owner, target in {
    "ButtonStyle":"GlassButton.resolveStyle / drawBackground / drawLabel / drawOverlay",
    "ToggleStyle":"Switch.drawTrack / drawThumb / drawLabel",
    "GroupBoxStyle":"drawCardSurface() + ControlPainter", "ProgressViewStyle":"ProgressTrack.drawTrack / drawFill",
    "PrimitiveButtonStyle":"GlassButton.performClick() + caller-managed input"
}.items():
    link(owner, **{"makeBody(configuration:)":target})


# Keep domain-specific links beside the generator. Later entries refine
# broad mappings when a control has gained a more specific implementation.
for mapping in sorted(Path(__file__).parent.glob("*_links.json")):
    LINKS.update(json.loads(mapping.read_text(encoding="utf-8")))


def export(folder, version):
    sdk = subprocess.check_output(["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
    for module in MODULES:
        subprocess.run(["xcrun", "swift-symbolgraph-extract", "-sdk", sdk,
                        "-target", platform.machine() + "-apple-macosx" + version,
                        "-module-name", module, "-minimum-access-level", "public",
                        "-active-platform-availability-only", "-skip-synthesized-members",
                        "-omit-extension-block-symbols", "-output-dir", str(folder)], check=True)


def read(folder):
    rows, parents, names = {}, {}, {}
    for file in sorted(folder.glob("*.symbols.json")):
        if file.name.split(".")[0].split("@")[0] not in MODULES:
            continue
        data = json.loads(file.read_bytes())
        module = data["module"]["name"]
        for s in data["symbols"]:
            path = ".".join(s["pathComponents"])
            signature = "".join(f["spelling"] for f in s.get("declarationFragments", []))
            flags = []
            for entry in s.get("availability", []):
                if entry.get("domain") not in ("macOS", "*"):
                    continue
                for key in ("introduced", "deprecated", "obsoleted"):
                    if key in entry:
                        v = entry[key]
                        flags.append(key + " " + str(v["major"]) + "." + str(v.get("minor", 0)))
                if entry.get("isUnconditionallyDeprecated"):
                    flags.append("deprecated")
                if entry.get("isUnconditionallyUnavailable"):
                    flags.append("unavailable")
            # Objective-C protocol witnesses can share a USR across several
            # conforming types. Preserve every exposed spelling and owner.
            usr = s["identifier"]["precise"]
            names[usr] = path
            rows[usr, path, signature] = [path, module, s["kind"]["displayName"], signature,
                                          ", ".join(flags), LINKS.get(path, "")]
        for rel in data["relationships"]:
            if rel["kind"] == "inheritsFrom":
                parents[rel["source"]] = rel["target"]
    bases = {names[k]:names[v] for k,v in parents.items() if k in names and v in names}
    print(len(names), "Swift symbol identifiers")
    if {r[1] for r in rows.values()} != set(MODULES):
        raise ValueError("Missing framework in symbol graphs")
    return sorted(rows.values()), bases


def cpp_index():
    """Index source declarations only. Ignore implicit, protected and private members."""
    src = Path(__file__).resolve().parents[1] / "src"
    dump = subprocess.check_output(
        ["xcrun", "clang++", "-std=c++20", "-I", str(src), "-x", "c++", "-fsyntax-only",
         "-Xclang", "-ast-dump=json", "-Xclang", "-ast-dump-filter=lg", "-"],
        input='#include "elements.hpp"\n', text=True)
    rows, bases = [], {}
    kinds = {"FieldDecl":"Field", "CXXMethodDecl":"Method", "FunctionDecl":"Function",
             "TypeAliasDecl":"Alias", "CXXConstructorDecl":"Constructor",
             "VarDecl":"Variable", "EnumConstantDecl":"Enum case", "EnumDecl":"Enum"}
    def walk(scope, owner, header):
        public = scope.get("tagUsed") != "class"
        for decl in scope.get("inner", []):
            kind = decl.get("kind")
            if kind == "AccessSpecDecl":
                public = decl["access"] == "public"
                continue
            if not public or decl.get("isImplicit"):
                continue
            name = decl.get("name")
            if not name:
                continue
            if kind in ("ClassTemplateDecl", "FunctionTemplateDecl"):
                walk(decl, owner, header)
                continue
            if kind == "NamespaceDecl":
                if name != "detail":
                    walk(decl, name, header)
                else:
                    for member in decl.get("inner", []):
                        if member.get("name") == "ValueControl":
                            walk(member, "", header)
                continue
            path = owner + "." + name if owner else name
            # Search-only members live on the explicit specialization of the
            # shared field base. Expose them through the concrete public alias.
            if kind == "ClassTemplateSpecializationDecl" and name == "FieldActions" and decl.get("completeDefinition"):
                args = [a.get("type", {}).get("qualType", "") for a in decl.get("inner", [])
                        if a.get("kind") == "TemplateArgument"]
                if any(a.endswith("SearchBarConfig") for a in args):
                    walk(decl, "SearchField", header)
                continue
            if kind == "CXXRecordDecl" and decl.get("completeDefinition"):
                label = decl["tagUsed"].capitalize()
                for base in decl.get("bases", []):
                    if base.get("access") == "public":
                        bases[path] = base["type"]["qualType"].split("<")[0].split("::")[-1]
                walk(decl, path, header)
            elif kind in kinds:
                label = kinds[kind]
                if kind == "EnumDecl":
                    walk(decl, path, header)
            else:
                continue
            sig = decl.get("type", {}).get("qualType", "")
            if kind == "TypeAliasDecl" and sig.startswith("BasicTextField<"):
                bases[path] = "BasicTextField"
            if kind in ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl"):
                args = [arg["type"]["qualType"] + " " + arg.get("name", "")
                        for arg in decl.get("inner", []) if arg.get("kind") == "ParmVarDecl"]
                prefix = "" if kind == "CXXConstructorDecl" else sig.split("(", 1)[0].rstrip() + " "
                if decl.get("storageClass") == "static":
                    prefix = "static " + prefix
                sig = (prefix + name + "(" + ", ".join(a.strip() for a in args)
                       + ")" + (" const" if sig.endswith(" const") else ""))
            sig = re.sub(r"\(lambda at .*?\)", "(lambda)", sig)
            line = decl.get("loc", {}).get("line")
            where = header + (":" + str(line) if line else "")
            rows.append([path, "LiquidGlassCPP", label, sig, where, ""])
    decoder = json.JSONDecoder()
    i = 0
    while i < len(dump):
        if dump[i].isspace():
            i += 1
            continue
        node, i = decoder.raw_decode(dump, i)
        if node.get("kind") == "NamespaceDecl" and node.get("name") == "lg":
            header = Path(node["loc"]["file"])
            if header.parent == src:
                walk(node, "", header.name)
    if not rows:
        raise ValueError("No lg declarations found")
    return [list(row) for row in dict.fromkeys(map(tuple, rows))], bases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--graphs", type=Path, help="Use existing Swift symbol graphs")
    parser.add_argument("--version", help="SDK version for existing graphs")
    args = parser.parse_args()
    if bool(args.graphs) != bool(args.version):
        parser.error("Supply --graphs and --version together")
    version = args.version or subprocess.check_output(
        ["xcrun", "--sdk", "macosx", "--show-sdk-version"], text=True).strip()
    with tempfile.TemporaryDirectory() as tmp:
        if not args.graphs:
            export(Path(tmp), version)
        rows, bases = read(args.graphs or Path(tmp))
    cpp, cpp_bases = cpp_index()
    print(len(cpp), "C++ declarations")
    payload = json.dumps([version, sorted(rows + cpp), bases, cpp_bases], sort_keys=True, separators=(",", ":")).replace("<", r"\u003c")
    if any(marker in payload for marker in ("/Users/", "/home/", "/Applications/", "/private/")):
        raise ValueError("A local path appeared in the generated index")
    template = Path(__file__).with_name("swift_reference.html").read_text(encoding="utf-8")
    args.output.write_text(template.replace("/*SDK_DATA*/", payload), encoding="utf-8")
    print(len(rows), "Swift declarations,", len(bases), "inheritance edges,", sum(bool(r[5]) for r in rows), "related entries")


if __name__ == "__main__":
    main()

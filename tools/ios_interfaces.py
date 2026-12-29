"""Index the printed public interfaces when swiftc is older than the iOS SDK.

This optional inventory reads declarations, never implementations. Conditional
compilation and Swift's Objective-C importer require the regular graph exporter.
Keep Clang's Objective-C names distinct instead of guessing Swift spellings.
"""
import re
import subprocess


def labels(text, operator=False):
    """External parameter names, ignoring generic arguments and nested closures."""
    depth = 0
    start = None
    names = []
    quoted = escaped = False
    for i, char in enumerate(text):
        if quoted:
            if char == '"' and not escaped:
                quoted = False
            escaped = char == chr(92) and not escaped
            continue
        if char == '"':
            quoted = True
            continue
        if char in "(<[":
            if char == "(" and depth == 0:
                start = i + 1
            depth += 1
        elif char in ")>]" and not (char == ">" and text[i-1] == "-"):
            depth -= 1
        if start is not None and (depth == 0 or (char == "," and depth == 1)):
            arg = text[start:i].split(":", 1)[0].strip()
            arg = re.sub(r"@[\w.]+(?:\([^)]*\))?\s*", "", arg)
            if arg:
                names.append("_:" if operator else arg.split()[0].strip("\x60") + ":")
            start = i + 1
            if depth == 0:
                break
    return "(" + "".join(names) + ")"


def available(line):
    if re.search(r"@available\((?:iOS|\*),\s*unavailable", line):
        return "unavailable"
    m = re.search(r"@available\([^)]*?\biOS(?:,\s*introduced:)?\s+([\d.]+)", line)
    flags = ["introduced " + m[1]] if m else []
    if line.startswith("@available(iOS,"):
        flags.extend(key + " " + val for key, val in
                     re.findall(r"\b(deprecated|obsoleted):\s*([\d.]+)", line))
    return ", ".join(flags)


# Public .swiftinterface files use fixed two-space member indentation. Holding
# only declaration scopes excludes implementation bodies and their locals.
def declarations(lines, module, links):
    stack = [(-2, "", "", "")]
    pending = {}
    seen = set()
    for raw in lines:
        line = raw.lstrip().replace("::", ".").rstrip()
        if not line or line.startswith(("#", "//")):
            continue
        indent = len(raw) - len(raw.lstrip())
        while len(stack) > 1 and indent <= stack[-1][0]:
            stack.pop()
        parent, owner, inherited, kind = stack[-1]
        if indent != parent + 2:
            continue
        if line.startswith("@available"):
            flag = available(line)
            if flag and pending.get(indent) != "unavailable":
                pending[indent] = flag
            continue
        flag = pending.pop(indent, "") or inherited
        if flag == "unavailable":
            continue
        extension = re.search(r"\bextension ([\w.]+)", line)
        if extension:
            name = re.sub(r"^(SwiftUI|SwiftUICore|UIKit)\.", "", extension[1])
            if not name.startswith("_"):
                stack.append((indent, name, flag, "extension"))
            continue
        if not re.search(r"\b(public|open)\b", line) and not (
                (kind == "enum" and line.startswith("case ")) or kind == "protocol"):
            continue
        # 'class func' and 'class var' are members, not nested types. Swift
        # operators have no argument labels even when their parameters have names.
        match = re.search(r"\b(struct|class(?!\s+(?:func|var|let|subscript)\b)|enum|protocol|actor|"
                          r"func|var|let|case|typealias|associatedtype)"
                          r"\s+([=<>!+*/%~&|^?.\-]+|[^\s:(<={]+)|\b(init)[?!]?(?=[<(])", line)
        if not match:
            continue
        type_ = match[1] or "init"
        name = (match[2] or "init").strip("\x60")
        if name.startswith("_") or name in ("func", "var", "let"):
            continue
        if type_ in ("init", "func"):
            name += labels(line[match.end():], operator=not name[0].isalpha())
        path = (owner + "." if owner else "") + name
        if type_ in ("struct", "class", "enum", "protocol", "actor"):
            stack.append((indent, path, flag, type_))
        signature = line.split("{", 1)[0].strip()
        if "@_opaqueReturnTypeOf" in signature:
            continue
        key = (path, signature.replace(", ~Swift.Sendable", ""), flag)
        if key in seen:
            continue
        seen.add(key)
        display = {"func":"Function", "init":"Initializer", "var":"Property",
                   "let":"Constant", "case":"Enum Case"}.get(type_, type_.capitalize())
        yield [path, module, display, signature, flag, links.get(path, "")]


def inspect_sdk(sdk, folder, version, links):
    frameworks = sdk / "System/Library/Frameworks"
    rows = []
    for module in ("SwiftUI", "SwiftUICore", "UIKit"):
        directory = frameworks / (module + ".framework") / "Modules" / (module + ".swiftmodule")
        path = next(iter(sorted(directory.glob("arm64*-apple-ios.swiftinterface"))), None)
        if path is None:
            raise ValueError(f"No public device interface for {module} in {directory}")
        rows.extend(declarations(path.read_text(encoding="utf-8").splitlines(), module, links))
    headers = sorted((frameworks / "UIKit.framework/Headers").glob("UI*.h"))
    subprocess.run(["xcrun", "clang", "-extract-api", "-x", "objective-c-header",
                    "-isysroot", str(sdk), "-target", "arm64-apple-ios" + version, "-fobjc-arc",
                    "-o", str(folder / "UIKit.symbols.json"), *map(str, headers)], check=True)
    return rows

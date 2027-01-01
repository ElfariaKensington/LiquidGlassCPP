# LiquidGlassCPP documentation

Open [index.html](index.html) in a modern browser. Navigation, text search, source snippets and the bundled web examples work without a documentation server. You can also serve the directory with `python3 -m http.server 8080 --bind 127.0.0.1` and open [the local site](http://127.0.0.1:8080/).

## Choose a branch

| Audience | Start here | Build the same panel | Reference |
| --- | --- | --- | --- |
| Desktop developers | [main](index.html#main/start) | [C++ settings](index.html#main/project) | [C++ types](index.html#main/api) |
| iPhone and iPad developers | [ios](index.html#ios/start) | [Touch controls](index.html#ios/project) | [C++ types](index.html#ios/api) and [UIKit adapters](index.html#ios/native) |
| Site developers | [web](index.html#web/start) | [HTML settings](index.html#web/project) | [Tags](index.html#web/controls) and [C++ types](index.html#web/api) |

The selector keeps the current article when available on the other branch. Use **Compare branches** to look up equivalent controls by task. A code block with **Full program** expands the snippet into a complete C++ source file. Copy always uses the visible version.

## Find a name or task

Press **⌘ K**, **Ctrl K** or **/**. Start with the current branch and switch to **All branches** to compare results. Use the arrow keys and Enter. Press Escape to close search.

- Try `Slider setValue` for an inherited function or `lg::ios::Button` for a class.
- Try `lg-popup` for a desktop-style choice in HTML, `lg-menu` for an action menu or `lg-pages` for a page indicator.
- Try `safe area`, `dispersion`, `reduced motion`, `backdrop` or `shaders`.
- Filter the API index by header or type. On long type pages a second filter narrows the declarations.
- Copy a link beside a heading or member to bookmark that location. Share a hosted URL with teammates if they have the same site.

## Run the example files

### HTML

Open [the panel](examples/web/project.html) or any `examples/web/lg-*.html` page. The files reference the included `liquid-glass.js` two directories up. When moving an example into your project, copy the script beside it and set the script path to `liquid-glass.js`. Use WebGL 2. For fetching external PNG files, run an HTTP server.

### C++ desktop previews

The sample directories each contain a CMake project for the desktop host. Use C++20, CMake 3.20 or newer and the dependencies listed in the relevant build guide. Supply a separate library checkout of the matching branch. Run the commands from this folder and replace the example library path.

~~~sh
cmake -S examples/main -B out-main -DGLASS=/path/to/main-checkout -DSAMPLE=project -DCMAKE_BUILD_TYPE=Release
cmake --build out-main --config Release --target Reader

cmake -S examples/ios -B out-ios -DGLASS=/path/to/ios-checkout -DSAMPLE=project -DCMAKE_BUILD_TYPE=Release
cmake --build out-ios --config Release --target Reader
~~~

On macOS open `out-main/Reader.app` or `out-ios/Reader.app` with a single-configuration generator. Linux creates `Reader` and Visual Studio places `Reader.exe` under `Release`. The portable iOS controls also run on a desktop. Follow [the iOS build guide](index.html#ios/build) for simulator or device packaging.

Set `SAMPLE` to the file name without `.cpp`. For example, use `-DSAMPLE=pages` in the iOS project to preview a page indicator. The main branch's `images` example reads a PNG named `cover.png` from the process working directory. Provide your own artwork.

## Scope and version

This edition follows the local source snapshots `main d6f1df4`, `ios 5a5243c` and `web 8a51bf2` (or the current `web` revision during CI builds). The API index shows the C++ declarations reached through `glass_app.hpp` with a macOS header scan. It includes many inherited names, nested types and callback aliases. Internal helpers, operators, private members and GPU buffer layouts are outside the type index. The exact backend and compiler flags affect available services. Use the separate native adapter chapter for Objective-C++ declarations and the HTML catalog for registered tags.

GitHub links need network access and point at the corresponding branch. Remote revisions can differ from the snapshot. The guide and search data are local. In-depth chapters include notes from each branch’s `CUSTOMIZATION.md`. The iOS adapter reference also uses `IOS.md` and `ios_native.hpp`.

## Edit the manual

The editable guide text, build scripts, interface data and source notes are in `source/`. The HTML and CSS templates live beside the generator. Each guide starts with `@@Group|slug|title|navigation label|search terms`. Guide links use hash routes such as `#web/lg-button`. Edit `components.py` to update the web example recipes.

Rebuild with Python 3.10 or later. The checked-in interface data lets the manual build without a compiler. The generator writes `site/` and `site.html` beside the source folder. The web script must be present in the original documentation folder.

~~~sh
cd source
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 build_docs.py
~~~

To refresh the optional header snapshots, point `M`, `I` and `W` at the respective desktop, iOS and web checkouts. Run `python3 extract.py main`, `python3 extract.py ios` and `python3 extract.py web` with matching macOS Command Line Tools and the Python Clang bindings. Update the version identifiers in the generator and rebuild. The UIKit chapter uses the source declarations in the iOS checkout. It needs Xcode and a compatible SDK for compilation.


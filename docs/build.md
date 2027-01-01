# Build and distribute the library

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/build) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

If you have the default script, you can skip compilation. Build from source when you want a different packaging mode, a custom C++ target or a new renderer.

## Build the HTML package
Use an activated Emscripten SDK, CMake 3.20 or newer, and the `web` branch. The first build can fetch the Emscripten PNG port.

~~~sh
git clone --branch web https://github.com/ElfariaKensington/LiquidGlassCPP.git glass-web
cd glass-web
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_DEMO=OFF
cmake --build build-web --parallel 4 --target LiquidGlassHTML
~~~

Copy `build-web/site/liquid-glass.js` to your site. The default one-file output embeds its WASM. A typical consumer does not need a package manager.

## Choose an output
| Option | Default | Effect |
| --- | --- | --- |
| `LG_WEB_SINGLE_FILE` | ON | Embed WASM in each generated script |
| `LG_BUILD_HTML` | ON | Generate custom elements |
| `LG_BUILD_DEMO` | ON | Add Wayfare and bundle its local photos using Python 3 |
| `LG_BUILD_STARTER` | OFF | Build a standalone C++ example |
| `LG_BUILD_TESTS` | OFF | Generate a browser test page |

## Serve a split build
Set `-DLG_WEB_SINGLE_FILE=OFF` in a fresh build directory. Publish the matching script and WASM together. Configure the server to return `application/wasm` for the binary. Serve the directory over HTTP for local testing.

~~~sh
python3 -m http.server 8080 --bind 127.0.0.1 --directory build-web/site
~~~

The package-only build has no homepage. Add your own `index.html` or enable the demo for a ready-made site.

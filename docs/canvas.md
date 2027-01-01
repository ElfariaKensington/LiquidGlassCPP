# Run C++ in a canvas

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/canvas) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use this route for a C++ application that owns its whole drawing area. HTML custom elements are the simpler route for an existing webpage.

## Build the starter
~~~sh
emcmake cmake -S . -B web-cpp -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_STARTER=ON -DLG_BUILD_DEMO=OFF
cmake --build web-cpp --parallel 4
~~~

## Supply the host page
Put this page beside `starter.js` in `web-cpp/site`.

~~~html
<!doctype html>
<meta charset="utf-8">
<title>Reader</title>
<canvas id="canvas" style="width:100%;height:420px"></canvas>
<script src="starter.js"></script>
~~~

## Choose an entry point
The [starter source](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/starter) calls `lg::runPlatformApp(app)`. See `web/CMakeLists.txt` for the target helper and link flags. The standalone route uses one SDR canvas and one primary pointer. Native UIKit views and operating-system menus require a native host.

# Test a web build

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/testing) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a clean output directory and run the browser tests with the same packaging mode you ship.

## Build the browser checks
~~~sh
emcmake cmake -S . -B check-web -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON
cmake --build check-web --parallel 4
python3 -m http.server 8080 --bind 127.0.0.1 --directory check-web/site
~~~

Visit `http://localhost:8080/tests.html`. The seven executables cover mobile controls, bars and presentation, render planning, control and value customization and WebGL rendering.

## Exercise the page
- Drag a lifted thumb beyond the surface, then release and re-enter.
- Cross a Prism edge and watch the opposite edge for a jump.
- Test keyboard input, a touch drag and loss of window focus.
- Resize while a panel is open and test a hidden surface after showing it.

## Profile
Group controls by surface, avoid replacing unchanged DOM nodes and reuse a backdrop across frames. Measure idle work separately from active drag and resize. Verify the output on an SDR and an extended-range setup if both matter.

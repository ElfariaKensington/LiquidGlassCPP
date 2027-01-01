# Link your own application

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/link) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use one revision for the headers, library and shader. The renderer still needs its shader when the executable launches.

## Organize the project
Put the `main` checkout at `vendor/LiquidGlassCPP`. Place your `CMakeLists.txt` and the [quickstart](./start.md) `main.cpp` beside the `vendor` folder.

~~~cmake
cmake_minimum_required(VERSION 3.20)
project(Reader LANGUAGES CXX)
set(LG_BUILD_DEMO OFF CACHE BOOL "")
set(GLASS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/LiquidGlassCPP")
add_subdirectory("${GLASS}" glass)
add_executable(Reader main.cpp)
target_link_libraries(Reader PRIVATE LiquidGlass)
target_compile_features(Reader PRIVATE cxx_std_20)

if(APPLE)
  set_target_properties(Reader PROPERTIES MACOSX_BUNDLE TRUE)
  set(shader "${GLASS}/src/shaders.metal")
  set_source_files_properties("${shader}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(Reader PRIVATE "${shader}")
else()
  if(WIN32)
    set(shader "${GLASS}/src/shaders.hlsl")
  else()
    set(shader "${GLASS}/src/shaders.glsl")
  endif()
  add_custom_command(TARGET Reader POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${shader}" "$<TARGET_FILE_DIR:Reader>/" VERBATIM)
endif()
~~~

## Build the executable
~~~sh
cmake -S . -B out -DCMAKE_BUILD_TYPE=Release
cmake --build out --config Release --target Reader
~~~

Launch `out/Reader.app` on macOS. With a multi-configuration generator look under `out/Release`. The library exports the include directory.

## Ship the shader
Package `shaders.metal` in Resources on macOS. On Windows place `shaders.hlsl` alongside the executable. Linux uses `shaders.glsl`. Test the copy you intend to distribute.

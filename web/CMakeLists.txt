# One backend for both the desktop API and the portable lg::ios controls.
set(root "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(site "${CMAKE_BINARY_DIR}/site")
set(shader "${root}/src/shaders.glsl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader}")
file(READ "${shader}" LG_GLSL)
string(REPLACE "#version 330 core"
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;"
    LG_GLSL "${LG_GLSL}")
configure_file(shaders.hpp.in shaders_web.hpp @ONLY)

add_library(LiquidGlass STATIC "${root}/src/renderer_gl.cpp" "${root}/src/platform_web.cpp")
target_compile_features(LiquidGlass PUBLIC cxx_std_20)
target_include_directories(LiquidGlass PUBLIC "${root}/src" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# Keep JS event-loop unwinding separate from C++ exceptions. Native Wasm
# exception handling would destroy stack-owned apps when main yields to JS.
target_compile_options(LiquidGlass PUBLIC -fexceptions PRIVATE --use-port=libpng)
target_link_options(LiquidGlass INTERFACE
    -fexceptions --use-port=libpng
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4MB -sENVIRONMENT=web
    -sEXPORTED_RUNTIME_METHODS=ccall
    "SHELL:--pre-js \"${CMAKE_CURRENT_SOURCE_DIR}/host.js\"")
set_property(TARGET LiquidGlass APPEND PROPERTY INTERFACE_LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/host.js")

option(LG_WEB_SINGLE_FILE "Embed WebAssembly in each script" ON)
if(LG_WEB_SINGLE_FILE)
    target_link_options(LiquidGlass INTERFACE -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0)
    set(lg_embedded true)
    set(lg_deployment "WebAssembly is included in <code>liquid-glass.js</code>.")
else()
    set(lg_embedded false)
    set(lg_deployment "Serve <code>liquid-glass.js</code> and <code>liquid-glass.wasm</code> together.")
endif()

function(lg_web_app target name)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE LiquidGlass)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${site}" OUTPUT_NAME "${name}" SUFFIX ".js")
endfunction()

option(LG_BUILD_HTML "Build declarative HTML components" ON)
if(LG_BUILD_HTML)
    lg_web_app(LiquidGlassHTML liquid-glass elements.cpp)
    target_link_options(LiquidGlassHTML PRIVATE -lembind -sMODULARIZE=1 -sEXPORT_NAME=LiquidGlassModule
        "SHELL:--extern-post-js \"${CMAKE_CURRENT_SOURCE_DIR}/elements.js\"")
    set_property(TARGET LiquidGlassHTML APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/elements.js")
    set(lg_html true)
    configure_file(quickstart.html "${site}/quickstart.html" COPYONLY)
    configure_file(elements.html "${site}/elements.html" @ONLY)
else()
    set(lg_html false)
endif()

option(LG_BUILD_DEMO "Build the desktop and mobile browser examples" ON)
option(LG_BUILD_STARTER "Build the event-driven application example" OFF)
if(LG_BUILD_DEMO)
    lg_web_app(LiquidGlassDemo desktop "${root}/demo/main.cpp" "${root}/demo/demo_core.cpp"
        "${root}/demo/demo_gallery.cpp" "${root}/demo/demo_labs.cpp")
    lg_web_app(LiquidGlassMobile mobile mobile.cpp)
    configure_file(index.html "${site}/index.html" @ONLY)
endif()
if(LG_BUILD_STARTER)
    lg_web_app(LiquidGlassStarter starter "${root}/examples/starter.cpp")
endif()

option(LG_BUILD_TESTS "Build browser test executables" OFF)
if(LG_BUILD_TESTS)
    set(web_tests control_customization value_customization render_plan
        ios_controls ios_bars ios_presentation web_render)
    foreach(test IN LISTS web_tests)
        lg_web_app(${test} ${test} "${root}/tests/${test}.cpp")
        target_compile_options(${test} PRIVATE -UNDEBUG)
        target_link_options(${test} PRIVATE -sMODULARIZE=1 -sEXPORT_NAME=LGTest -sEXIT_RUNTIME=1)
    endforeach()
    configure_file(tests.html.in "${site}/tests.html" @ONLY)
endif()

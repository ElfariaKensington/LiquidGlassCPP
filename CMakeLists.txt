cmake_minimum_required(VERSION 3.20)
project(LiquidGlassCPP LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(LG_PLATFORM_SOURCES src/renderer_metal.mm src/platform_macos.mm)
    set(LG_SHADER_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders.metal")
elseif(WIN32)
    set(LG_PLATFORM_SOURCES src/renderer_d3d11.cpp src/platform_win32.cpp)
    set(LG_SHADER_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders.hlsl")
elseif(UNIX)
    set(LG_PLATFORM_SOURCES src/renderer_gl.cpp src/platform_linux.cpp)
    set(LG_SHADER_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders.glsl")
else()
    message(FATAL_ERROR "Unsupported platform")
endif()

add_library(LiquidGlass STATIC ${LG_PLATFORM_SOURCES})
target_compile_features(LiquidGlass PUBLIC cxx_std_20)
target_include_directories(LiquidGlass PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

if(APPLE)
    target_compile_options(LiquidGlass PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter -fobjc-arc -mmacosx-version-min=14.0)
    target_link_libraries(LiquidGlass PUBLIC
        "-framework Cocoa"
        "-framework Metal"
        "-framework QuartzCore"
        "-framework CoreText"
        "-framework CoreGraphics"
        "-framework UniformTypeIdentifiers"
        "-framework ImageIO"
        "-framework UserNotifications"
        "-framework LocalAuthentication"
        "-framework LocalAuthenticationEmbeddedUI"
        "-framework OpenDirectory"
    )
elseif(WIN32)
    if(MSVC)
        target_compile_options(LiquidGlass PRIVATE /W3 /utf-8 /EHsc)
        target_compile_definitions(LiquidGlass PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(LiquidGlass PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
    endif()
    target_link_libraries(LiquidGlass PUBLIC d3d11 dxgi d3dcompiler dwrite dwmapi gdi32 user32 windowscodecs ole32 shell32 uuid advapi32)
elseif(UNIX)
    find_package(X11 REQUIRED)
    if(TARGET X11::Xext AND X11_Xshape_FOUND)
        target_compile_definitions(LiquidGlass PRIVATE LG_USE_XSHAPE=1)
        target_link_libraries(LiquidGlass PUBLIC X11::Xext)
    endif()
    if(TARGET X11::Xi)
        target_compile_definitions(LiquidGlass PRIVATE LG_USE_XINPUT2=1)
        target_link_libraries(LiquidGlass PUBLIC X11::Xi)
    endif()
    find_package(OpenGL REQUIRED COMPONENTS OpenGL GLX)
    find_package(Freetype REQUIRED)
    find_package(PNG 1.6 REQUIRED)
    find_package(JPEG QUIET)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FONTCONFIG REQUIRED fontconfig)
    pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
    pkg_check_modules(LIBWEBP QUIET IMPORTED_TARGET libwebp)
    pkg_check_modules(GDK_PIXBUF QUIET IMPORTED_TARGET gdk-pixbuf-2.0)
    target_compile_options(LiquidGlass PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
    target_include_directories(LiquidGlass PRIVATE ${FREETYPE_INCLUDE_DIRS} ${FONTCONFIG_INCLUDE_DIRS} ${X11_INCLUDE_DIR})
    target_link_libraries(LiquidGlass PUBLIC PNG::PNG OpenGL::GL OpenGL::GLX ${X11_LIBRARIES} ${FREETYPE_LIBRARIES} ${FONTCONFIG_LIBRARIES} PkgConfig::GIO pthread dl)
    if(JPEG_FOUND)
        target_compile_definitions(LiquidGlass PRIVATE LG_USE_LIBJPEG=1)
        target_link_libraries(LiquidGlass PUBLIC JPEG::JPEG)
    endif()
    if(LIBWEBP_FOUND)
        target_compile_definitions(LiquidGlass PRIVATE LG_USE_LIBWEBP=1)
        target_link_libraries(LiquidGlass PUBLIC PkgConfig::LIBWEBP)
    endif()
    if(GDK_PIXBUF_FOUND)
        target_compile_definitions(LiquidGlass PRIVATE LG_USE_GDK_PIXBUF=1)
        target_link_libraries(LiquidGlass PUBLIC PkgConfig::GDK_PIXBUF)
    endif()
endif()

option(LG_BUILD_DEMO "Build the interactive LiquidGlassDemo application" ON)

if(LG_BUILD_DEMO)
    add_executable(LiquidGlassDemo
        demo/main.cpp
        demo/demo_core.cpp
        demo/demo_gallery.cpp
        demo/demo_labs.cpp
    )
    target_link_libraries(LiquidGlassDemo PRIVATE LiquidGlass)

    if(APPLE)
        target_compile_options(LiquidGlassDemo PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0)
    elseif(WIN32)
        if(MSVC)
            target_compile_options(LiquidGlassDemo PRIVATE /W3 /utf-8 /EHsc)
            target_link_options(LiquidGlassDemo PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        else()
            target_compile_options(LiquidGlassDemo PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
            target_link_options(LiquidGlassDemo PRIVATE -mwindows)
        endif()
    elseif(UNIX)
        target_compile_options(LiquidGlassDemo PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
    endif()

    add_custom_command(TARGET LiquidGlassDemo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LG_SHADER_FILE}"
            "$<TARGET_FILE_DIR:LiquidGlassDemo>/"
        COMMENT "Copying shader source alongside LiquidGlassDemo"
    )
endif()

option(LG_BUILD_STARTER "Build the event-driven application example" OFF)
if(LG_BUILD_STARTER)
    add_executable(GlassStarter examples/starter.cpp)
    target_link_libraries(GlassStarter PRIVATE LiquidGlass)
    if(APPLE)
        set_target_properties(GlassStarter PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_BUNDLE_NAME "GlassStarter"
            MACOSX_BUNDLE_BUNDLE_VERSION "1"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.liquidglasscpp.GlassStarter")
        target_compile_options(GlassStarter PRIVATE -mmacosx-version-min=14.0)
        target_link_options(GlassStarter PRIVATE -mmacosx-version-min=14.0)
        target_sources(GlassStarter PRIVATE "${LG_SHADER_FILE}")
        set_source_files_properties("${LG_SHADER_FILE}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    else()
        if(MSVC)
            target_compile_options(GlassStarter PRIVATE /utf-8)
            target_link_options(GlassStarter PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        endif()
        add_custom_command(TARGET GlassStarter POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${LG_SHADER_FILE}" "$<TARGET_FILE_DIR:GlassStarter>/")
    endif()
endif()

option(LG_BUILD_TESTS "Build customization and interaction tests" OFF)
if(LG_BUILD_TESTS)
    enable_testing()
    foreach(test IN ITEMS control_customization menu_customization tab_customization
                          field_customization sidebar_customization value_customization layout_customization
                          view_customization selection_customization toolbar_model
                          popup_button text_area scroll_view images presentation platform_services
                          date_picker table_outline menu_bar_view render_plan async_images text_metrics glass_app)
        add_executable(${test} tests/${test}.cpp)
        target_link_libraries(${test} PRIVATE LiquidGlass)
        if(MSVC)
            target_compile_options(${test} PRIVATE /UNDEBUG /utf-8)
        else()
            target_compile_options(${test} PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${test} COMMAND ${test})
    endforeach()
endif()

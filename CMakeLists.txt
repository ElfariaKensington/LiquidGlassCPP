cmake_minimum_required(VERSION 3.20)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "27.0" CACHE STRING "iOS deployment target")
endif()
project(LiquidGlassCPP LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(LG_IOS TRUE)
        set(LG_PLATFORM_SOURCES src/renderer_metal.mm src/platform_ios.mm src/ios_native.mm)
    else()
        set(LG_PLATFORM_SOURCES src/renderer_metal.mm src/platform_macos.mm)
    endif()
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
    target_compile_options(LiquidGlass PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter -fobjc-arc)
    target_link_libraries(LiquidGlass PUBLIC
        "-framework Metal"
        "-framework QuartzCore"
        "-framework CoreText"
        "-framework CoreGraphics"
        "-framework UniformTypeIdentifiers"
        "-framework ImageIO"
    )
    if(LG_IOS)
        target_link_libraries(LiquidGlass PUBLIC "-framework UIKit" "-framework Foundation" "-framework Symbols")
    else()
        target_compile_options(LiquidGlass PRIVATE -mmacosx-version-min=14.0)
        target_link_libraries(LiquidGlass PUBLIC
            "-framework Cocoa" "-framework UserNotifications" "-framework LocalAuthentication"
            "-framework LocalAuthenticationEmbeddedUI" "-framework OpenDirectory")
    endif()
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
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FONTCONFIG REQUIRED fontconfig)
    pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
    target_compile_options(LiquidGlass PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
    target_include_directories(LiquidGlass PRIVATE ${FREETYPE_INCLUDE_DIRS} ${FONTCONFIG_INCLUDE_DIRS} ${X11_INCLUDE_DIR})
    target_link_libraries(LiquidGlass PUBLIC PNG::PNG OpenGL::GL OpenGL::GLX ${X11_LIBRARIES} ${FREETYPE_LIBRARIES} ${FONTCONFIG_LIBRARIES} PkgConfig::GIO pthread dl)
endif()

option(LG_BUILD_DEMO "Build the interactive demo for this platform" ON)
option(LG_BUILD_STARTER "Build the event-driven application example" OFF)
option(LG_BUILD_IOS_EXAMPLE "Build the iOS control gallery on desktop" OFF)

if(LG_IOS)
    function(lg_ios_application target)
        set_target_properties(${target} PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/examples/ios/Info.plist"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.liquidglasscpp.${target}"
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.liquidglasscpp.${target}"
            XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
        # The renderer reads Metal source at startup. Package it as data.
        set_source_files_properties("${LG_SHADER_FILE}" PROPERTIES
            MACOSX_PACKAGE_LOCATION Resources XCODE_EXPLICIT_FILE_TYPE text)
        target_sources(${target} PRIVATE "${LG_SHADER_FILE}")
    endfunction()
endif()

if((LG_IOS AND LG_BUILD_DEMO) OR LG_BUILD_IOS_EXAMPLE)
    add_executable(GlassPhone examples/ios/main.cpp)
    add_executable(GlassControls examples/ios/controls.cpp)
    add_executable(MusicDemo examples/ios/music/main.cpp)
    file(GLOB music_art CONFIGURE_DEPENDS "examples/ios/music/art/*.jpg")
    if(APPLE)
        target_link_libraries(MusicDemo PRIVATE "-framework CoreFoundation")
        set_source_files_properties(${music_art} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/art)
        target_sources(MusicDemo PRIVATE ${music_art})
    else()
        add_custom_command(TARGET MusicDemo POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/ios/music/art" "$<TARGET_FILE_DIR:MusicDemo>/art")
    endif()
    foreach(target IN ITEMS GlassPhone GlassControls MusicDemo)
        target_link_libraries(${target} PRIVATE LiquidGlass)
        if(LG_IOS)
            lg_ios_application(${target})
        elseif(APPLE AND target STREQUAL "MusicDemo")
            target_sources(${target} PRIVATE "${LG_SHADER_FILE}")
            set_source_files_properties("${LG_SHADER_FILE}" PROPERTIES
                MACOSX_PACKAGE_LOCATION Resources XCODE_EXPLICIT_FILE_TYPE text)
        else()
            if(MSVC)
                target_compile_options(${target} PRIVATE /utf-8)
            endif()
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${LG_SHADER_FILE}" "$<TARGET_FILE_DIR:${target}>/")
        endif()
    endforeach()
    if(APPLE AND NOT LG_IOS)
        target_sources(MusicDemo PRIVATE examples/ios/music/MusicDemo.icns)
        set_source_files_properties(examples/ios/music/MusicDemo.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        set_target_properties(MusicDemo PROPERTIES MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_ICON_FILE "MusicDemo.icns"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.liquidglasscpp.MusicDemo"
            MACOSX_BUNDLE_BUNDLE_NAME "Music Demo" MACOSX_BUNDLE_BUNDLE_VERSION "1"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0")
    endif()
endif()

if(LG_BUILD_DEMO AND NOT LG_IOS)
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

if(LG_BUILD_STARTER)
    add_executable(GlassStarter examples/starter.cpp)
    target_link_libraries(GlassStarter PRIVATE LiquidGlass)
    if(LG_IOS)
        lg_ios_application(GlassStarter)
    elseif(APPLE)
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
if(LG_BUILD_TESTS AND LG_IOS)
    add_library(ios_native OBJECT tests/ios_native.mm)
    target_compile_options(ios_native PRIVATE -fobjc-arc -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(ios_native PRIVATE LiquidGlass)
    if(TARGET GlassPhone)
        target_sources(GlassPhone PRIVATE $<TARGET_OBJECTS:ios_native>)
        target_compile_definitions(GlassPhone PRIVATE LG_IOS_NATIVE_CHECK=1)
    endif()
elseif(LG_BUILD_TESTS)
    enable_testing()
    foreach(test IN ITEMS control_customization menu_customization tab_customization
                          field_customization sidebar_customization value_customization layout_customization
                          view_customization selection_customization toolbar_model
                          popup_button text_area scroll_view images presentation platform_services
                          date_picker table_outline menu_bar_view render_plan async_images text_metrics glass_app
                          behind_window_rim ios_controls ios_bars ios_presentation)
        add_executable(${test} tests/${test}.cpp)
        target_link_libraries(${test} PRIVATE LiquidGlass)
        if(MSVC)
            target_compile_options(${test} PRIVATE /UNDEBUG /utf-8)
        else()
            target_compile_options(${test} PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${test} COMMAND ${test})
    endforeach()
    # The GPU test loads the shader at runtime, even in a test-only build.
    add_custom_target(lg_test_shader
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:behind_window_rim>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LG_SHADER_FILE}" "$<TARGET_FILE_DIR:behind_window_rim>/"
        VERBATIM)
    add_dependencies(behind_window_rim lg_test_shader)
    find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME reference_index COMMAND "${Python3_EXECUTABLE}" -B
                 "${CMAKE_CURRENT_SOURCE_DIR}/tests/reference_index.py")
    endif()
endif()

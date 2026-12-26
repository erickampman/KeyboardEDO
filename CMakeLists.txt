cmake_minimum_required(VERSION 3.21)

# macOS: 26 or later, Apple Silicon only. Set before project();
# ignored on other platforms. Both are cache variables, so -D overrides them.
set(CMAKE_OSX_DEPLOYMENT_TARGET 26.0 CACHE STRING "macOS 26 or later")
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "Apple Silicon only")
project(KeyboardEDO VERSION 0.9.5 LANGUAGES CXX)
if(APPLE)
    enable_language(OBJCXX)   # src/app/MacTouch.mm
endif()

# KeyboardEDO: a cross-platform, UMP-first EDO keyboard controller, after KeyEDO
# (Unlikelyware's earlier app). docs/decisions.md says why it's built this way and
# docs/roadmap.md what comes next.
#
#   kedo::core   tuning, layouts, the playing logic and UMP output; no toolkit
#   keyboardedo  the app: SDL3 and Dear ImGui (docs/decisions.md, "UI")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KEDO_TESTS "Build KeyboardEDO's tests" ${PROJECT_IS_TOP_LEVEL})
option(KEDO_APP "Build the app (needs SDL3's platform dependencies)" ON)
option(KEDO_SYSTEM_SDL "Use an installed SDL3 instead of external/SDL" OFF)

# uw-core, a git submodule pinned to a commit. The core needs only its UMP
# layer; the app adds uw::midi, its MIDI output (CoreMIDI, or the ALSA
# sequencer on Linux). Building uw::midi also builds uw::base, uw::audio and
# the CLAP host, which need uw-core's own submodule
# (git submodule update --init --recursive), and on Linux JACK's and ALSA's
# development packages.
if(KEDO_APP)
    set(UW_CORE_UMP_ONLY OFF CACHE BOOL "" FORCE)
else()
    set(UW_CORE_UMP_ONLY ON CACHE BOOL "" FORCE)
endif()
# KEDO_UW_CORE_DIR points at another uw-core clone (e.g. ../uw-core) to build
# against a change that isn't pushed and pinned yet.
set(KEDO_UW_CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/uw-core" CACHE PATH "uw-core source")
add_subdirectory(${KEDO_UW_CORE_DIR} uw-core)

add_library(kedo-warnings INTERFACE)
target_compile_options(kedo-warnings INTERFACE -Wall -Wextra -Wpedantic)

add_library(kedo-core STATIC
    src/kedo/Tuning.cpp
    src/kedo/Generators.cpp
    src/kedo/Layout.cpp
    src/kedo/CustomLayout.cpp
    src/kedo/ComputerKeys.cpp
    src/kedo/UmpOutput.cpp
    src/kedo/Performer.cpp
    src/kedo/Arpeggiator.cpp
    src/kedo/Slew.cpp
    src/kedo/Controls.cpp
    src/kedo/Viewport.cpp
    src/kedo/KeyStyle.cpp
    src/kedo/Scales.cpp
    src/kedo/UmpText.cpp
    src/kedo/Document.cpp
    src/kedo/Preferences.cpp
    src/kedo/Synopsis.cpp
)
add_library(kedo::core ALIAS kedo-core)
target_include_directories(kedo-core PUBLIC src)
target_link_libraries(kedo-core PUBLIC uw::ump PRIVATE kedo-warnings)
# nlohmann/json (a shallow submodule pinned to v3.12.0), for documents.
target_include_directories(kedo-core SYSTEM PRIVATE external/json/single_include)

# Draws every layout to SVG, to check the geometry by eye without a UI.
add_executable(kedo-layout-svg tools/LayoutSvg.cpp)
target_link_libraries(kedo-layout-svg PRIVATE kedo::core kedo-warnings)

if(KEDO_TESTS)
    enable_testing()
    foreach(t TuningTests LayoutTests UmpOutputTests PerformerTests ArpeggiatorTests SlewTests ControlsTests ViewTests DocumentTests)
        add_executable(${t} tests/${t}.cpp)
        target_link_libraries(${t} PRIVATE kedo::core kedo-warnings)
        target_include_directories(${t} SYSTEM PRIVATE external/json/single_include)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
endif()

# --- The app ----------------------------------------------------------------------

if(KEDO_APP)
    # SDL3 and Dear ImGui are git submodules pinned to releases, as uw-core, so
    # the build doesn't depend on what the package manager has.
    if(KEDO_SYSTEM_SDL)
        find_package(SDL3 REQUIRED CONFIG)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
        set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
        add_subdirectory(external/SDL EXCLUDE_FROM_ALL)
    endif()

    set(IMGUI_DIR external/imgui)
    add_library(kedo-imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
        ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
    )
    target_include_directories(kedo-imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
    target_link_libraries(kedo-imgui PUBLIC SDL3::SDL3)

    include(cmake/EmbedFile.cmake)
    embed_file(${CMAKE_CURRENT_SOURCE_DIR}/${IMGUI_DIR}/misc/fonts/Cousine-Regular.ttf
               ${CMAKE_CURRENT_BINARY_DIR}/MonoFont.cpp kMonoFont)
    # The toolbar's Unlikelyware logo and wordmark font, as the plugins have
    # (resources/README.md says where they come from).
    embed_file(${CMAKE_CURRENT_SOURCE_DIR}/resources/brand/Unlikelyware-logo-144.png
               ${CMAKE_CURRENT_BINARY_DIR}/BrandLogo.cpp kBrandLogo)
    embed_file(${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/Karla-Regular.ttf
               ${CMAKE_CURRENT_BINARY_DIR}/BrandFont.cpp kBrandFont)
    # The panels' font, as the plugins': DejaVu Sans, its Latin subset.
    embed_file(${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/DejaVuSans-Latin.ttf
               ${CMAKE_CURRENT_BINARY_DIR}/UiFont.cpp kUiFont)
    # The window icon, off the Mac (where the bundle's icon is used): the
    # 256 px Linux icon (tools/make-linux-icons.sh).
    embed_file(${CMAKE_CURRENT_SOURCE_DIR}/resources/linux/icons/256x256/apps/com.unlikelyware.keyboardedo.png
               ${CMAKE_CURRENT_BINARY_DIR}/WindowIcon.cpp kWindowIcon)

    add_executable(keyboardedo
        src/app/main.cpp
        src/app/KeyboardApp.cpp
        src/app/MidiTargets.cpp
        src/app/ClockInput.cpp
        src/app/Icons.cpp
        src/app/Widgets.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/MonoFont.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/BrandLogo.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/BrandFont.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/UiFont.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/WindowIcon.cpp
    )
    target_link_libraries(keyboardedo PRIVATE kedo::core kedo-imgui kedo-warnings)
    target_compile_definitions(keyboardedo PRIVATE KEDO_VERSION="${PROJECT_VERSION}"
        KEDO_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} KEDO_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        KEDO_VERSION_PATCH=${PROJECT_VERSION_PATCH})
    # The version the app shows (About KeyboardEDO, --version): project(VERSION) with
    # `git describe` added (uw-core's cmake/UwVersion.cmake), so a dev build differs from a
    # release built on its tag. KEDO_VERSION stays the plain number (SDL's app metadata, the
    # UMP endpoint's revision). Only the two files that show it get the define: a commit
    # rebuilds them, not the app.
    include("${KEDO_UW_CORE_DIR}/cmake/UwVersion.cmake")
    uw_version_string(KEDO_VERSION_DISPLAY "${PROJECT_VERSION}")
    message(STATUS "KeyboardEDO version (shown): ${KEDO_VERSION_DISPLAY}")
    set_property(SOURCE src/app/main.cpp src/app/KeyboardApp.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS KEDO_VERSION_DISPLAY="${KEDO_VERSION_DISPLAY}")

    # The help page: resources/help/help.md, which Help shows in a window of the
    # app's own (uw-core's HelpPanel), and the logo it shows, as
    # Unlikelyware.png. Copied to build/help, beside the executable, where the
    # app looks for it; on the Mac they also go in the bundle's Resources/help
    # (below). resources/help/help.html, for the web and not installed, is
    # generated from help.md by pandoc with the Unlikelyware products' shared
    # template:
    #   pandoc -f commonmark_x-smart -t html5 \
    #     --template ../../Dev-Audio/Shared/Help/help-template.html \
    #     --metadata pagetitle=help-KeyboardEDO \
    #     resources/help/help.md -o resources/help/help.html
    # (run from here; the template, in Dev-Audio beside Dev-MIDI, inlines its
    # help.css).
    set(help_files ${CMAKE_CURRENT_BINARY_DIR}/help/help.md ${CMAKE_CURRENT_BINARY_DIR}/help/Unlikelyware.png)
    configure_file(resources/help/help.md ${CMAKE_CURRENT_BINARY_DIR}/help/help.md COPYONLY)
    configure_file(resources/brand/Unlikelyware-logo-144.png ${CMAKE_CURRENT_BINARY_DIR}/help/Unlikelyware.png COPYONLY)
    if(TARGET uw::midi)
        target_link_libraries(keyboardedo PRIVATE uw::midi)
        # Prints what a source sends: checks that notes leave the app.
        add_executable(kedo-midi-listen tools/MidiListen.cpp)
        target_link_libraries(kedo-midi-listen PRIVATE kedo::core uw::midi kedo-warnings)
    endif()

    # Linux: `cmake --install build` (to /usr/local, or --prefix) puts the
    # executable in bin, the help page in share/keyboardedo/help (where the app
    # looks, from bin), and the .desktop entry and icons where desktops find
    # them. Both are named com.unlikelyware.keyboardedo, the app ID SDL gives
    # the window, so Wayland's docks match the window to the entry's icon.
    if(UNIX AND NOT APPLE)
        include(GNUInstallDirs)
        install(TARGETS keyboardedo RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(FILES ${help_files} DESTINATION ${CMAKE_INSTALL_DATADIR}/keyboardedo/help)
        install(FILES resources/linux/com.unlikelyware.keyboardedo.desktop
                DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
        install(DIRECTORY resources/linux/icons/ DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor)
    endif()

    # macOS: a KeyboardEDO.app bundle (docs/decisions.md, "Identity and help"),
    # whose icon is compiled from resources/KeyboardEDO.icon, an Icon Composer
    # document, by Xcode's actool. Without Xcode (only the Command Line Tools)
    # the bundle has no icon. build/keyboardedo is a link to the executable
    # inside, so command lines (--snapshot and the rest) stay as they were.
    if(APPLE)
        # The Info.plist's minimum and the icon's follow the binary's (macOS 26), so Finder
        # says it needs a newer macOS instead of a launch that fails (ReleaseUMP R4-16).
        # A touchscreen's fingers, which SDL's Cocoa backend skips (src/app/MacTouch.h).
        target_sources(keyboardedo PRIVATE src/app/MacTouch.mm)
        set_source_files_properties(src/app/MacTouch.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
        # The app menu's About KeyboardEDO opens the app's own About (src/app/MacAbout.h).
        target_sources(keyboardedo PRIVATE src/app/MacAbout.mm)
        set_source_files_properties(src/app/MacAbout.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
        if(KEDO_TESTS)
            # SDL's headers only: the test has its own SDL_PushEvent.
            add_executable(MacTouchTests tests/MacTouchTests.mm src/app/MacTouch.mm)
            set_source_files_properties(tests/MacTouchTests.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
            target_include_directories(MacTouchTests PRIVATE src src/app)
            target_include_directories(MacTouchTests SYSTEM PRIVATE
                $<TARGET_PROPERTY:SDL3::SDL3,INTERFACE_INCLUDE_DIRECTORIES>)
            target_compile_features(MacTouchTests PRIVATE cxx_std_20)
            target_link_libraries(MacTouchTests PRIVATE kedo-warnings "-framework AppKit")
            add_test(NAME MacTouchTests COMMAND MacTouchTests)
        endif()
        target_link_libraries(keyboardedo PRIVATE "-framework AppKit")
        set(KEDO_MACOS_MINIMUM ${CMAKE_OSX_DEPLOYMENT_TARGET})
        configure_file(cmake/Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist @ONLY)
        set_target_properties(keyboardedo PROPERTIES
            MACOSX_BUNDLE TRUE
            OUTPUT_NAME KeyboardEDO
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)
        target_sources(keyboardedo PRIVATE ${help_files})
        set_source_files_properties(${help_files} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/help)

        execute_process(COMMAND xcrun --find actool OUTPUT_VARIABLE KEDO_ACTOOL
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE actool_missing)
        if(actool_missing)
            message(WARNING "Xcode's actool not found: KeyboardEDO.app will have no icon "
                            "(install Xcode, not just the Command Line Tools)")
        else()
            set(icon ${CMAKE_CURRENT_SOURCE_DIR}/resources/KeyboardEDO.icon)
            set(icon_out ${CMAKE_CURRENT_BINARY_DIR}/icon)
            file(GLOB_RECURSE icon_inputs CONFIGURE_DEPENDS ${icon}/*)
            add_custom_command(
                OUTPUT ${icon_out}/Assets.car ${icon_out}/KeyboardEDO.icns
                COMMAND ${CMAKE_COMMAND} -E make_directory ${icon_out}
                COMMAND ${KEDO_ACTOOL} ${icon} --compile ${icon_out} --app-icon KeyboardEDO
                        --platform macosx --target-device mac
                        --minimum-deployment-target ${KEDO_MACOS_MINIMUM}
                        --output-partial-info-plist ${icon_out}/partial.plist
                        --errors --warnings --output-format human-readable-text
                DEPENDS ${icon_inputs}
                COMMENT "Compiling the app icon"
                VERBATIM)
            set(icon_files ${icon_out}/Assets.car ${icon_out}/KeyboardEDO.icns)
            target_sources(keyboardedo PRIVATE ${icon_files})
            set_source_files_properties(${icon_files} PROPERTIES
                GENERATED TRUE MACOSX_PACKAGE_LOCATION Resources)
        endif()

        # Ad-hoc signed once whole (the linker signs only the executable), and
        # the link for the command line.
        add_custom_command(TARGET keyboardedo POST_BUILD
            COMMAND codesign --force --sign - $<TARGET_BUNDLE_DIR:keyboardedo>
            COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/keyboardedo
            COMMAND ${CMAKE_COMMAND} -E create_symlink $<TARGET_FILE:keyboardedo> ${CMAKE_BINARY_DIR}/keyboardedo
            VERBATIM)
    endif()
endif()

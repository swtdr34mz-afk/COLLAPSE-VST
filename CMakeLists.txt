# COLLAPSE - the plugin (VST3; AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DCOLLAPSE_JUCE_DIR=/path/to/JUCE).
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
# Windows: build the MSVC runtime into the plugin (no MSVCP140.dll needed). Must be set before project(),
# and MSVC is not known yet there, so check WIN32. Otherwise hosts with an older runtime DLL fail to scan it.
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# the version from VERSION (the DAW shows it; the release is named after it)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" COLLAPSE_VERSION LIMIT_COUNT 1)
string(STRIP "${COLLAPSE_VERSION}" COLLAPSE_VERSION)
project(COLLAPSE VERSION ${COLLAPSE_VERSION} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(COLLAPSE_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(COLLAPSE_JUCE_DIR)
    add_subdirectory(${COLLAPSE_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.15
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# COLLAPSE_LOCAL_TEST: the VST3 alone, without ALSA, JACK or the X extensions (a build machine without them)
set(COLLAPSE_FORMATS VST3 Standalone)
if(COLLAPSE_LOCAL_TEST)
    set(COLLAPSE_FORMATS VST3)
endif()
if(APPLE)
    list(APPEND COLLAPSE_FORMATS AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT COLLAPSE_LOCAL_TEST)
    list(APPEND COLLAPSE_FORMATS LV2)
endif()

juce_add_plugin(Collapse
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.png"    # the app icon (tools/icon/make_icon.py in swtd-common)
    PRODUCT_NAME "COLLAPSE"
    COMPANY_NAME "swtdr34mz"
    BUNDLE_ID "com.swtdr34mz.collapse"
    LV2URI "https://github.com/swtdr34mz-afk/COLLAPSE-VST"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE Clps
    FORMATS ${COLLAPSE_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE
    # the standalone's Audio/MIDI settings have a "Bluetooth MIDI" button; without this text macOS kills the app
    BLUETOOTH_PERMISSION_ENABLED TRUE
    BLUETOOTH_PERMISSION_TEXT "COLLAPSE uses Bluetooth to connect Bluetooth MIDI keyboards and controllers.")

juce_add_binary_data(CollapseData SOURCES
    fonts/FiraSans-SemiBold.ttf
    fonts/FiraSans-Bold.ttf
    resources/skin/bg.jpg resources/skin/k0.png resources/skin/k1.png resources/skin/k2.png resources/skin/k3.png
    resources/skin/mass.png resources/skin/chaos.png resources/skin/level.png resources/skin/length.png resources/skin/link.png
    resources/skin/step_on0.png resources/skin/step_on1.png resources/skin/step_on2.png resources/skin/page_on.png
    resources/skin/tab_on.png resources/skin/kick_ring.png resources/skin/lens.jpg resources/skin/acid.png resources/skin/brain.png
    resources/skin/flow.txt resources/skin/tips.txt resources/skin/flow0.png resources/skin/flow1.png resources/skin/flow2.png resources/skin/flow3.png resources/skin/flow4.png resources/skin/flow5.png resources/skin/flow6.png resources/skin/flow7.png resources/skin/flow8.png resources/skin/flow9.png resources/skin/flow10.png resources/skin/flow11.png resources/skin/flow12.png
    resources/skin/t_k0_base.png resources/skin/t_k0_light.png resources/skin/t_k0_spec.png
    resources/skin/t_k1_base.png resources/skin/t_k1_light.png resources/skin/t_k1_spec.png
    resources/skin/t_k2_base.png resources/skin/t_k2_light.png resources/skin/t_k2_spec.png
    resources/skin/t_k3_base.png resources/skin/t_k3_light.png resources/skin/t_k3_spec.png
    resources/skin/t_mass_base.png resources/skin/t_mass_light.png resources/skin/t_mass_spec.png
    resources/skin/t_chaos_base.png resources/skin/t_chaos_light.png resources/skin/t_chaos_spec.png
    resources/skin/t_level_base.png resources/skin/t_level_light.png resources/skin/t_level_spec.png
    resources/skin/t_length_base.png resources/skin/t_length_light.png resources/skin/t_length_spec.png
    resources/skin/t_link_base.png resources/skin/t_link_light.png resources/skin/t_link_spec.png)

set(COLLAPSE_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/Params.cpp
    src/ui/Panel.cpp
    src/ui/Look.cpp
    src/ui/Organic.cpp
    src/ui/BioDisplay.cpp
    dsp/tables.cpp
    dsp/patterns.cpp)
target_sources(Collapse PRIVATE ${COLLAPSE_SOURCES})
target_include_directories(Collapse PRIVATE dsp src)

target_compile_definitions(Collapse PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(COLLAPSE_LOCAL_TEST)
    target_compile_definitions(Collapse PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
        JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0)
endif()

target_link_libraries(Collapse PRIVATE
    CollapseData
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)


# a picture of the editor, without a window (tools/snapshot.cpp): -DCOLLAPSE_SNAPSHOT=ON
option(COLLAPSE_SNAPSHOT "build CollapseShot, the editor's picture" OFF)
if(COLLAPSE_SNAPSHOT)
    juce_add_console_app(CollapseShot PRODUCT_NAME "CollapseShot")
    target_sources(CollapseShot PRIVATE tools/snapshot.cpp ${COLLAPSE_SOURCES})
    target_include_directories(CollapseShot PRIVATE dsp src)
    target_compile_definitions(CollapseShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Build_Standalone=0 JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
    target_link_libraries(CollapseShot PRIVATE CollapseData juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()

# the plugin standard's own test: cmake -DSWTD_STANDARD=ON, target StandardTest (run by the build's job "standard")
include(common/tools/standard.cmake)

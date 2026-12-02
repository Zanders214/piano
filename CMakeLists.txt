cmake_minimum_required(VERSION 3.22)

# The oldest macOS the plug-ins run on. Left unset, the toolchain targets the
# SDK's own version (macOS 26 with Xcode 26), and the binaries refuse to load on
# anything older. 10.13 is the oldest target current Xcode still supports. It
# has to be set before project(), and an empty value cached by an earlier
# configure is replaced too.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version" FORCE)
endif()

project(ZandersPiano VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE acquisition
#
# Default: pull a pinned JUCE release via FetchContent (single source of truth,
# no submodules to keep in sync).
#
# Override: pass -DJUCE_PATH=/path/to/JUCE to use a local/vendored checkout
# instead. Useful in locked-down CI / containers where cloning from GitHub is
# blocked by network policy.
# ---------------------------------------------------------------------------
if(DEFINED JUCE_PATH)
    message(STATUS "ZandersPiano: using vendored JUCE at ${JUCE_PATH}")
    add_subdirectory(${JUCE_PATH} juce_build)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(ZandersPiano
    COMPANY_NAME                "ZandersAudio"
    BUNDLE_ID                   com.zandersaudio.zanderspiano
    PLUGIN_MANUFACTURER_CODE    Zand
    PLUGIN_CODE                 Zpno
    FORMATS                     VST3 AU Standalone
    PRODUCT_NAME                "Zanders Piano"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    # The VST3 manifest helper has to dlopen the freshly built bundle to generate
    # moduleinfo.json. macOS 26 refuses to load ad-hoc signed code into another
    # process ("library load disallowed by system policy"), so the step fails and
    # takes the whole build with it. moduleinfo.json is an optional scan-time
    # optimisation; hosts fall back to loading the plugin without it.
    VST3_AUTO_MANIFEST          FALSE
    VST3_CATEGORIES             Instrument
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice)

juce_generate_juce_header(ZandersPiano)

# Embed the editor's fonts (Barlow Condensed + IBM Plex Mono, OFL) as BinaryData,
# as the Zanders Plugins Designs system requires.
juce_add_binary_data(ZandersPianoData SOURCES
    Fonts/BarlowCondensed-SemiBold.ttf
    Fonts/BarlowCondensed-Bold.ttf
    Fonts/IBMPlexMono-Medium.ttf)

# The plugin's translation units, shared with the editor tests below so they
# exercise the same code the host runs. Source/Zanders/ is the rack look every
# Zanders plug-in shares (Zanders Plugins Designs).
set(PIANO_APP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SampleLibraryLoader.cpp
    Source/Zanders/ZandersTheme.cpp
    Source/Zanders/ZandersLookAndFeel.cpp
    Source/Zanders/ZandersPresetManager.cpp)

target_sources(ZandersPiano PRIVATE ${PIANO_APP_SOURCES})

target_compile_definitions(ZandersPiano
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ZandersPiano
    PRIVATE
        ZandersPianoData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Unit tests for the DSP core (PianoEngine). Headless and framework-free, so
# they run on every platform without a display. Run with: ctest --test-dir build
# ---------------------------------------------------------------------------
option(PIANO_BUILD_TESTS "Build PianoEngine unit tests" ON)

if(PIANO_BUILD_TESTS)
    enable_testing()

    add_executable(PianoTests
        Tests/PianoEngineTests.cpp
        Source/SampleLibraryLoader.cpp)
    target_include_directories(PianoTests PRIVATE Source)
    target_compile_definitions(PianoTests PRIVATE
        JUCE_STANDALONE_APPLICATION=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0)
    target_link_libraries(PianoTests
        PRIVATE
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    add_test(NAME PianoEngine COMMAND PianoTests)

    # The real processor and editor, rendered offscreen: the faceplate in both
    # themes and sizes, the presets (in a temporary folder) and the preset
    # window. Built from the same translation units as the plugin.
    juce_add_console_app(PianoEditorTests PRODUCT_NAME "PianoEditorTests")
    juce_generate_juce_header(PianoEditorTests)
    target_sources(PianoEditorTests PRIVATE Tests/EditorTests.cpp ${PIANO_APP_SOURCES})
    target_include_directories(PianoEditorTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(PianoEditorTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1        # lets the test pump the message loop
        JucePlugin_Name="Zanders Piano")
    target_link_libraries(PianoEditorTests PRIVATE
        ZandersPianoData
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

    # JUCE's GUI needs an X display on Linux: run inside a virtual one when there is xvfb-run.
    set(PIANO_GUI_TEST_LAUNCHER "")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(XVFB_RUN xvfb-run)
        if(XVFB_RUN)
            set(PIANO_GUI_TEST_LAUNCHER ${XVFB_RUN} -a)
        endif()
    endif()
    add_test(NAME PianoEditor COMMAND ${PIANO_GUI_TEST_LAUNCHER} $<TARGET_FILE:PianoEditorTests>)
endif()

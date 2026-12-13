cmake_minimum_required(VERSION 3.22)

# Runtime MSVC statique : le plugin ne dépend pas de VCRUNTIME140.dll / MSVCP140.dll chez le client.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(SwellBalance VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
endif()

add_subdirectory(third_party/JUCE)

# Monocypher: Ed25519 check of Swell licence files (shared module Source/Licence).
include(FetchContent)
set(SWELL_LOCAL_MONOCYPHER "${CMAKE_CURRENT_SOURCE_DIR}/../Swell-Stereo-Spatial/build/_deps/monocypher-src")
if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_MONOCYPHER AND EXISTS "${SWELL_LOCAL_MONOCYPHER}/src/monocypher.c")
    set(FETCHCONTENT_SOURCE_DIR_MONOCYPHER "${SWELL_LOCAL_MONOCYPHER}")
endif()
FetchContent_Declare(monocypher GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git GIT_TAG 4.0.3 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC "${monocypher_SOURCE_DIR}/src/monocypher.c" "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
target_include_directories(monocypher PUBLIC "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
set_target_properties(monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    set(SWELL_FORMATS VST3 AU)
else()
    set(SWELL_FORMATS VST3)
endif()
option(SWELL_COPY_AFTER_BUILD "Copy the plugin to the system plug-in folders after building" ON)

option(SWELL_BUILD_PLUGIN "Build the VST3/AU plugin" ON)
option(SWELL_BUILD_TESTS  "Build offline / host tests" ON)

set(SWELL_DSP_SOURCES
    Source/dsp/SpectralBalancer.cpp
    Source/dsp/BalanceEngine.cpp)

# processor + editor, compiled into the test tools that drive the real processor
set(SWELL_APP_SOURCES
    Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ui/Controls.cpp
    Source/ui/SpectrumGraph.cpp Source/ui/PresetBrowser.cpp Source/ui/UiPrefs.cpp Source/ui/Tutorial.cpp Source/presets/FactoryPresets.cpp Source/Licence/SwellLicence.cpp)

#------------------------------------------------------------------ plugin
if(SWELL_BUILD_PLUGIN)
    juce_add_binary_data(SwellBalanceAssets SOURCES Resources/swell_logo.png)

    juce_add_plugin(SwellBalance
        COMPANY_NAME "Swell Audio"
        COMPANY_WEBSITE "https://swell-audio.fr"
        BUNDLE_ID "fr.swell-audio.balance"
        PLUGIN_MANUFACTURER_CODE Swel
        PLUGIN_CODE Sbln
        PRODUCT_NAME "Swell Balance"
        DESCRIPTION "Adaptive spectral balancer"
        FORMATS ${SWELL_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Fx EQ Dynamics
        AU_MAIN_TYPE kAudioUnitType_Effect
        COPY_PLUGIN_AFTER_BUILD ${SWELL_COPY_AFTER_BUILD})

    target_sources(SwellBalance PRIVATE
        ${SWELL_DSP_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ui/Controls.cpp
        Source/ui/SpectrumGraph.cpp
        Source/ui/PresetBrowser.cpp
        Source/ui/UiPrefs.cpp
        Source/ui/Tutorial.cpp
        Source/presets/FactoryPresets.cpp
        Source/Licence/SwellLicence.cpp)

    target_include_directories(SwellBalance PRIVATE Source)

    target_compile_definitions(SwellBalance PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(SwellBalance
        PRIVATE
            SwellBalanceAssets
            monocypher juce::juce_cryptography juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Textes de l'interface en UTF-8 (anglais, français, espagnol : Source/SwellLang.h)
    if(MSVC)
        target_compile_options(SwellBalance PRIVATE /utf-8)
    endif()
endif()

#------------------------------------------------------------------ tests
if(SWELL_BUILD_TESTS)
    juce_add_console_app(SwellBalanceTests PRODUCT_NAME "SwellBalanceTests")
    target_sources(SwellBalanceTests PRIVATE tests/OfflineTests.cpp ${SWELL_DSP_SOURCES})
    target_include_directories(SwellBalanceTests PRIVATE Source)
    target_compile_definitions(SwellBalanceTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SwellBalanceTests PRIVATE
        juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  if(APPLE AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/HostTest.cpp)
    juce_add_console_app(SwellBalanceHostTest PRODUCT_NAME "SwellBalanceHostTest")
    target_sources(SwellBalanceHostTest PRIVATE tests/HostTest.cpp)
    target_compile_definitions(SwellBalanceHostTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1)
    target_link_libraries(SwellBalanceHostTest PRIVATE
        juce::juce_audio_processors juce::juce_audio_formats "-framework CoreAudioKit"
        PUBLIC juce::juce_recommended_config_flags)
  endif()

  if(SWELL_BUILD_PLUGIN)
    juce_add_console_app(SwellBalanceUISnapshot PRODUCT_NAME "SwellBalanceUISnapshot")
    target_sources(SwellBalanceUISnapshot PRIVATE tests/UISnapshot.cpp
        ${SWELL_DSP_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellBalanceUISnapshot PRIVATE Source)
    target_compile_definitions(SwellBalanceUISnapshot PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Swell Balance" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(SwellBalanceUISnapshot PRIVATE SwellBalanceAssets
        monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(SwellBalancePresetTests PRODUCT_NAME "SwellBalancePresetTests")
    target_sources(SwellBalancePresetTests PRIVATE tests/PresetTests.cpp ${SWELL_DSP_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellBalancePresetTests PRIVATE Source)
    target_compile_definitions(SwellBalancePresetTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Swell Balance" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(SwellBalancePresetTests PRIVATE SwellBalanceAssets
        monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    if(MSVC)
        target_compile_options(SwellBalanceUISnapshot PRIVATE /utf-8)
        target_compile_options(SwellBalancePresetTests PRIVATE /utf-8)
    endif()
  endif()
endif()

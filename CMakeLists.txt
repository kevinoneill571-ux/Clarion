cmake_minimum_required(VERSION 3.22)
project(Clarion VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# Point -DJUCE_DIR=/path/to/JUCE at a local checkout, or let CMake fetch it.
set(JUCE_DIR "" CACHE PATH "Local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# KobDSP: shared header-only DSP (the 822 band split). Uses -DKOBDSP_DIR=..., else a KobDSP
# checkout next to this one (../KobDSP), else fetches it from GitHub.
set(KOBDSP_DIR "" CACHE PATH "Local KobDSP checkout (optional)")
if(NOT KOBDSP_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP/CMakeLists.txt")
    set(KOBDSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP")
endif()
if(KOBDSP_DIR)
    add_subdirectory(${KOBDSP_DIR} KobDSP)
else()
    include(FetchContent)
    FetchContent_Declare(KobDSP GIT_REPOSITORY https://github.com/kevinoneill571-ux/KobDSP.git GIT_TAG main GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(KobDSP)
endif()

# Bit-exactness with reference/model.py needs IEEE arithmetic in source order:
# no fused multiply-add contraction and no fast-math.
set(CLARION_FP_FLAGS -ffp-contract=off -fno-fast-math)

juce_add_plugin(Clarion
    COMPANY_NAME "Clarion"
    BUNDLE_ID "com.clarion.maximizer"
    PLUGIN_MANUFACTURER_CODE Clrn
    PLUGIN_CODE Cl82
    FORMATS VST3 AU
    PRODUCT_NAME "Clarion"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx EQ)

target_sources(Clarion PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_options(Clarion PRIVATE ${CLARION_FP_FLAGS})
target_compile_definitions(Clarion PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Clarion
    PRIVATE juce::juce_audio_utils kobdsp::kobdsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Core vs. reference files, bit for bit (no JUCE)
add_executable(refcheck tests/refcheck.cpp)
target_include_directories(refcheck PRIVATE Source)
target_compile_options(refcheck PRIVATE -O2 ${CLARION_FP_FLAGS})
target_link_libraries(refcheck PRIVATE kobdsp::kobdsp)

# The built VST3, hosted like a DAW would, vs. reference files
juce_add_console_app(plugin_refcheck PRODUCT_NAME "plugin_refcheck")
target_sources(plugin_refcheck PRIVATE tests/plugin_refcheck.cpp)
target_include_directories(plugin_refcheck PRIVATE Source)
target_compile_definitions(plugin_refcheck PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(plugin_refcheck
    PRIVATE juce::juce_audio_processors juce::juce_audio_formats kobdsp::kobdsp
    PUBLIC juce::juce_recommended_config_flags)

# Renders the editor to docs/ui-822.png and docs/ui-462.png
juce_add_console_app(ui_snapshot PRODUCT_NAME "ui_snapshot")
target_sources(ui_snapshot PRIVATE tests/ui_snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(ui_snapshot PRIVATE Source)
target_compile_options(ui_snapshot PRIVATE ${CLARION_FP_FLAGS})
target_compile_definitions(ui_snapshot PRIVATE JucePlugin_Name="Clarion" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ui_snapshot PRIVATE juce::juce_audio_utils kobdsp::kobdsp PUBLIC juce::juce_recommended_config_flags)

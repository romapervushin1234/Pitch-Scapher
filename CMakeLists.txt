cmake_minimum_required(VERSION 3.15)
project(CPME VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# JUCE setup - standalone first, VST3/AU/CLAP export ready
set(JUCE_ENABLE_MODULE_SOURCE_GROUPS ON)
add_subdirectory(JUCE)

juce_add_plugin(CPME
    COMPANY_NAME "CPME"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    PRODUCT_NAME "CPME Sampler"
    PLUGIN_MANUFACTURER_CODE Cpme
    PLUGIN_CODE CPME
    FORMATS Standalone VST3 AU CLAP
    VST3_CATEGORIES Instrument Synth Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    CLAP_FEATURES instrument sampler)

juce_generate_juce_header(CPME)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h")

target_sources(CPME PRIVATE ${SOURCES})

target_compile_definitions(CPME PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_MEMORY_USAGE=0
    JUCE_CHECK_MEMORY_LEAKS=0
    JUCE_LOG_ASSERTIONS=1
    $<$<CONFIG:Debug>:JUCE_ASSERTIONS=1>
    $<$<CONFIG:Release>:JUCE_ASSERTIONS=0>)

target_compile_options(CPME PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/O2 /fp:fast /Qpar>
    $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>>:-O3 -ffast-math -fno-exceptions -march=native>)

target_include_directories(CPME PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/DSP")

juce_add_binary_data(BinaryData SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.wav")

target_link_libraries(CPME PRIVATE
    BinaryData
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
    PUBLIC juce::juce_recommended_lto_flags
    PUBLIC juce::juce_recommended_warning_flags)

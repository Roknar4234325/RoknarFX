cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(RoknarFX VERSION 0.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(RNNOISE_COMPILE_OPUS ON CACHE BOOL "Compile Opus FFT into RNNoise" FORCE)
FetchContent_Declare(
    rnnoise
    GIT_REPOSITORY https://github.com/almoghamdani/rnnoise-cmake.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(rnnoise)

juce_add_binary_data(RoknarFXAssets
    SOURCES
        assets/roknarfx_icon.png
)

juce_add_gui_app(RoknarFX
    PRODUCT_NAME "RoknarFX"
    COMPANY_NAME "RoknarFXAudio"
    VERSION 0.1.2
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/roknarfx_icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/roknarfx_icon.png"
)

target_sources(RoknarFX
    PRIVATE
        src/Main.cpp
        src/MainComponent.h
        src/MainComponent.cpp
        src/NeonLogoComponent.h
        src/AudioEngine.h
        src/AudioEngine.cpp
        src/ChannelDSP.h
        src/ChannelDSP.cpp
        src/MixerLookAndFeel.h
        src/StripComponents.h
        src/StripComponents.cpp
        src/ProfileManager.h
        src/ProfileManager.cpp
        src/VstHostManager.h
        src/VstHostManager.cpp
)

target_compile_definitions(RoknarFX
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RoknarFX,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RoknarFX,JUCE_VERSION>"
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=1
        JUCE_PLUGINHOST_VST3=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(RoknarFX
    PRIVATE
        RoknarFXAssets
        rnnoise
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

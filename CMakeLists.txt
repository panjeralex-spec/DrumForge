cmake_minimum_required(VERSION 3.22)

# Static C++ runtime on Windows, so the exe runs without installing the Visual C++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(DrumForge VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE version, change here if you want a different one
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(DrumForge
    PRODUCT_NAME "DrumForge"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(DrumForge
    PRIVATE
        Source/Main.cpp
        Source/MainComponent.cpp
        Source/DrumEngine.cpp
        Source/Kit.cpp
        Source/KitView.cpp
        Source/PadEditor.cpp)

target_compile_definitions(DrumForge
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_ASIO=1)                    # lets FlexASIO or ASIO4ALL drivers be used for low latency

target_link_libraries(DrumForge
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags)

cmake_minimum_required(VERSION 3.22)
project(FelixDAW VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${CMAKE_SOURCE_DIR}/third_party/webview2_packages"
        CACHE PATH "Directory containing Microsoft.Web.WebView2 NuGet package")
endif()

add_subdirectory(third_party/JUCE)

juce_add_gui_app(FelixDAW
    PRODUCT_NAME "Sonar"
    COMPANY_NAME "Felix"
    ICON_BIG "${CMAKE_SOURCE_DIR}/assets/sonar_icon_256.png"
    NEEDS_WEBVIEW2 TRUE
)

target_sources(FelixDAW PRIVATE
    engine/Main.cpp
    engine/core/ProjectModel.cpp
    engine/core/AudioEngine.cpp
    engine/hosting/PluginHostManager.cpp
    engine/bridge/WebViewBridge.cpp
    engine/tests/SelfVerifier.cpp
)

target_include_directories(FelixDAW PRIVATE
    "${CMAKE_SOURCE_DIR}/engine"
)

target_compile_definitions(FelixDAW PRIVATE
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_ASIO=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:FelixDAW,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:FelixDAW,JUCE_VERSION>"
    FELIX_UI_DIST_DIR="${CMAKE_SOURCE_DIR}/ui/dist"
)

target_link_libraries(FelixDAW PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if(MSVC)
    target_compile_options(FelixDAW PRIVATE /bigobj /utf-8)
endif()

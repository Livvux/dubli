# SPDX-License-Identifier: AGPL-3.0-only

# Without a microphone usage description macOS hands the app silence from
# every input, with no prompt and no error.
juce_add_gui_app(DubliApp
    PRODUCT_NAME "Dubli"
    COMPANY_NAME "Dubli"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Dubli listens to your voice or instrument to turn it into MIDI notes. Audio stays on this computer.")

target_sources(DubliApp PRIVATE
    Main.cpp
    StandaloneApp.cpp StandaloneApp.h)

target_include_directories(DubliApp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../plugin)

target_compile_definitions(DubliApp PRIVATE
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(DubliApp PRIVATE
    Dubli                       # the plugin's shared code: processor and editor
    dubli_engine
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

if(WIN32)
    # juce_add_gui_app has no NEEDS_WEBVIEW2 option, so JUCE does not link
    # WebView2 for this target the way it does for the plugin. The editor uses
    # juce::WebBrowserComponent, which needs those headers on Windows, so ask
    # for the package and link it by hand. JUCE keeps its find module in its
    # own CMake directory, which is not on the module path down here. The
    # static-linking define arrives from the Dubli target, which declares it
    # PUBLIC.
    list(APPEND CMAKE_MODULE_PATH "${juce_SOURCE_DIR}/extras/Build/CMake")
    find_package(WebView2 REQUIRED)
    target_link_libraries(DubliApp PRIVATE juce::juce_webview2)
endif()


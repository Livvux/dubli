# SPDX-License-Identifier: AGPL-3.0-only

juce_add_gui_app(DubliApp
    PRODUCT_NAME "Dubli"
    COMPANY_NAME "Dubli")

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

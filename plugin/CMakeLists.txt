# SPDX-License-Identifier: AGPL-3.0-only

if(APPLE)
    set(DUBLI_PLUGIN_FORMATS VST3 AU)
else()
    set(DUBLI_PLUGIN_FORMATS VST3)
endif()

# JUCE's CMake support needs this to link the WebView2 loader on Windows.
set(DUBLI_WEBVIEW_ARGS "")
if(WIN32)
    list(APPEND DUBLI_WEBVIEW_ARGS NEEDS_WEBVIEW2 TRUE)
endif()

# Web assets: JUCE's own interop module, served at /index.js, plus the built
# interface, served at /. The interop module comes from this exact JUCE checkout
# so the frontend and backend versions can never disagree.
set(DUBLI_INTEROP_JS
    "${juce_SOURCE_DIR}/modules/juce_gui_extra/native/typescript/webview-interop/dist/index.js")

set(DUBLI_UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../ui)
set(DUBLI_UI_OUTPUT ${DUBLI_UI_DIR}/dist/index.html)

if(NOT EXISTS ${DUBLI_UI_DIR}/node_modules)
    message(FATAL_ERROR
        "The interface dependencies are missing.\n"
        "Run:  cd ui && npm install\n"
        "Or configure with -DDUBLI_BUILD_PLUGIN=OFF to build only the engine.")
endif()

# Every interface source is a dependency, so editing the interface rebuilds the
# plugin. Without this the output file simply exists and the build never reruns,
# which silently embeds a stale interface.
file(GLOB_RECURSE DUBLI_UI_SOURCES CONFIGURE_DEPENDS
    ${DUBLI_UI_DIR}/src/*.ts
    ${DUBLI_UI_DIR}/src/*.tsx
    ${DUBLI_UI_DIR}/src/*.css
    ${DUBLI_UI_DIR}/index.html
    ${DUBLI_UI_DIR}/package.json
    ${DUBLI_UI_DIR}/tsconfig.json
    ${DUBLI_UI_DIR}/vite.config.ts)

add_custom_command(
    OUTPUT ${DUBLI_UI_OUTPUT}
    COMMAND npm run build
    WORKING_DIRECTORY ${DUBLI_UI_DIR}
    DEPENDS ${DUBLI_UI_SOURCES}
    COMMENT "Building the Dubli interface"
    VERBATIM)

add_custom_target(DubliUi DEPENDS ${DUBLI_UI_OUTPUT})

juce_add_binary_data(DubliWebData
    SOURCES
        "${DUBLI_UI_OUTPUT}"
        "${DUBLI_INTEROP_JS}")

add_dependencies(DubliWebData DubliUi)

juce_add_plugin(Dubli
    PRODUCT_NAME             "Dubli"
    COMPANY_NAME             "Dubli"
    PLUGIN_MANUFACTURER_CODE Dubl
    PLUGIN_CODE              Dspl
    FORMATS                  ${DUBLI_PLUGIN_FORMATS}
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        TRUE
    IS_SYNTH                 FALSE
    IS_MIDI_EFFECT           FALSE
    VST3_CATEGORIES          Fx Analyzer Tools
    ${DUBLI_WEBVIEW_ARGS}
    COPY_PLUGIN_AFTER_BUILD  FALSE)   # never install into the user's plugin folders

target_sources(Dubli PRIVATE
    PluginProcessor.cpp PluginProcessor.h
    ParameterLayout.cpp ParameterLayout.h
    PluginEditor.cpp PluginEditor.h)

target_compile_definitions(Dubli PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0)

# Link the WebView2 loader statically so the Windows artefact does not need a
# separate WebView2Loader.dll next to it.
if(WIN32)
    target_compile_definitions(Dubli PUBLIC JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
endif()

target_link_libraries(Dubli PRIVATE
    DubliWebData
    dubli_engine
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# SPDX-License-Identifier: AGPL-3.0-only
#
# The engine as a standalone WebAssembly module for the browser shell. No
# Emscripten JavaScript runtime: the page and the AudioWorklet instantiate the
# .wasm directly, so it loads in an AudioWorkletGlobalScope, which has neither
# fetch nor importScripts. Configure with emcmake:
#
#   emcmake cmake -S . -B build-wasm -DDUBLI_BUILD_PLUGIN=OFF
#   cmake --build build-wasm --target dubli_web

add_executable(dubli_web DubliWeb.cpp)

target_link_libraries(dubli_web PRIVATE dubli_engine)

set_target_properties(dubli_web PROPERTIES
    OUTPUT_NAME dubli
    SUFFIX .wasm
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/ui/src/web/generated)

target_link_options(dubli_web PRIVATE
    --no-entry
    -sSTANDALONE_WASM=1
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=16MB
    -sFILESYSTEM=0)

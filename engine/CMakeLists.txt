# SPDX-License-Identifier: AGPL-3.0-only

add_library(dubli_engine STATIC
    src/NoteMath.cpp
    src/Fft.cpp
    src/YinWindow.cpp
    src/AdaptiveYinEstimator.cpp
    src/ScriptedEstimator.cpp
    src/InputConditioner.cpp
    src/OnsetDetector.cpp
    src/NoteTracker.cpp
    src/ScaleMapper.cpp
    src/SmfWriter.cpp
    src/Engine.cpp
    src/ParameterDescriptors.cpp
    src/MonitorSynth.cpp
    src/Recorder.cpp
    src/ScaleTables.cpp
    src/PresetStore.cpp)

target_include_directories(dubli_engine PUBLIC include)

target_compile_features(dubli_engine PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(dubli_engine PRIVATE /W4 /permissive-)
else()
    target_compile_options(dubli_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

# No fused multiply-adds, so every target computes the same numbers: clang on
# arm64 fuses a*b+c by default, x64 MSVC and WebAssembly do not, and the
# difference is enough to move a pitch-bend value by one step. web/parity.sh
# depends on this.
if(NOT MSVC)
    target_compile_options(dubli_engine PRIVATE -ffp-contract=off)
endif()

# SPDX-License-Identifier: AGPL-3.0-only
#
# Drives the real plugin processor, the same code a host loads, without a host:
# the checks that only make sense with the JUCE layer around the engine.

add_executable(dubli_plugin_tests
    main.cpp
    test_processor.cpp
    ../alloc_counter.cpp
    ../signals.cpp)

# The plugin links JUCE privately, so take its headers and definitions from it
# rather than linking the JUCE modules a second time.
target_include_directories(dubli_plugin_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_SOURCE_DIR}/plugin
    $<TARGET_PROPERTY:Dubli,INCLUDE_DIRECTORIES>)

target_compile_definitions(dubli_plugin_tests PRIVATE
    $<TARGET_PROPERTY:Dubli,COMPILE_DEFINITIONS>)

target_link_libraries(dubli_plugin_tests PRIVATE Dubli doctest::doctest)

add_test(NAME dubli_plugin_tests COMMAND dubli_plugin_tests)

# Reference renderer for the browser build's parity check (web/parity.sh).
add_executable(dubli_render dubli_render.cpp)

target_include_directories(dubli_render PRIVATE
    ${CMAKE_SOURCE_DIR}/plugin
    $<TARGET_PROPERTY:Dubli,INCLUDE_DIRECTORIES>)

target_compile_definitions(dubli_render PRIVATE
    $<TARGET_PROPERTY:Dubli,COMPILE_DEFINITIONS>)

target_link_libraries(dubli_render PRIVATE Dubli)

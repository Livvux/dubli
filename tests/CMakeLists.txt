# SPDX-License-Identifier: AGPL-3.0-only

include(FetchContent)

set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE)

FetchContent_MakeAvailable(doctest)

add_executable(dubli_tests
    main.cpp
    alloc_counter.cpp
    signals.cpp
    test_note_math.cpp
    test_input_conditioner.cpp
    test_yin_window.cpp
    test_adaptive_estimator.cpp
    test_scripted_estimator.cpp
    test_onset_detector.cpp
    test_note_tracker.cpp
    test_scale_mapper.cpp
    test_triple_buffer.cpp
    test_engine.cpp
    test_smf_writer.cpp
    test_parameter_descriptors.cpp
    test_monitor_synth.cpp
    test_spsc_queue.cpp
    test_recorder.cpp
    test_preset_store.cpp
    test_stuck_notes.cpp)

find_package(Threads REQUIRED)

target_include_directories(dubli_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(dubli_tests PRIVATE dubli_engine doctest::doctest Threads::Threads)

add_test(NAME dubli_tests COMMAND dubli_tests)

add_executable(dubli_bench
    bench/dubli_bench.cpp
    signals.cpp)

target_include_directories(dubli_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(dubli_bench PRIVATE dubli_engine)

# Real-voice scoring; needs the vocadito dataset, so it is not a ctest.
add_executable(dubli_accuracy
    bench/dubli_accuracy.cpp)

target_link_libraries(dubli_accuracy PRIVATE dubli_engine)

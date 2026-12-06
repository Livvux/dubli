cmake_minimum_required(VERSION 3.22)
project(Dubli VERSION 0.1.0 LANGUAGES C CXX)

# The engine (engine/) and its tests are deliberately free of JUCE so they build
# in seconds and run without a DAW. The plugin and standalone shells, which do
# need JUCE, are behind DUBLI_BUILD_PLUGIN.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# CMake 4 dropped compatibility with dependencies that declare a very old
# cmake_minimum_required. doctest does, and JUCE's own CMake files may too, so
# opt into the compatibility behaviour here rather than forcing every developer
# to pass -DCMAKE_POLICY_VERSION_MINIMUM on the command line.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Oldest policy version accepted from dependencies")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(DUBLI_BUILD_TESTS  "Build the engine tests" ON)
option(DUBLI_BUILD_BENCH  "Build the engine benchmark" ON)
option(DUBLI_BUILD_PLUGIN "Build the VST3/AU plugin and the standalone app (needs JUCE)" ON)

add_subdirectory(engine)

if(EMSCRIPTEN)
    add_subdirectory(web)
endif()

if(DUBLI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(DUBLI_BUILD_PLUGIN)
    include(FetchContent)

    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    TRUE)

    FetchContent_MakeAvailable(JUCE)

    add_subdirectory(plugin)
    add_subdirectory(app)

    if(DUBLI_BUILD_TESTS)
        add_subdirectory(tests/plugin)
    endif()
endif()

cmake_minimum_required(VERSION 3.25)
project(gmv VERSION 1.0.0 LANGUAGES CXX)

include(FetchContent)
option(GMV_TESTS "Build the RC verification suite" ${PROJECT_IS_TOP_LEVEL})
option(GMV_SANITIZE "Enable ASan and, where supported, UBSan" OFF)
set(GMV_ISA "baseline" CACHE STRING "Target ISA: baseline, scalar, sse42, avx2, avx512, arm64, sve")
set_property(CACHE GMV_ISA PROPERTY STRINGS baseline scalar sse42 avx2 avx512 arm64 sve)

set(FETCHCONTENT_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third-party")
add_library(gmv INTERFACE)
add_library(gmv::gmv ALIAS gmv)
target_compile_features(gmv INTERFACE cxx_std_17)
target_include_directories(gmv INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
if(GMV_ISA STREQUAL "scalar")
    target_compile_definitions(gmv INTERFACE GMV_FORCE_SCALAR=1)
else()
    FetchContent_Declare(xsimd
        URL https://codeload.github.com/xtensor-stack/xsimd/tar.gz/refs/tags/14.0.0
        URL_HASH SHA256=17de0236954955c10c09d6938d4c5f3a3b92d31be5dadd1d5d09fc1b15490dce
        BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/xsimd"
        SYSTEM)
    FetchContent_MakeAvailable(xsimd)
    target_link_libraries(gmv INTERFACE xsimd)
    install(DIRECTORY "${xsimd_SOURCE_DIR}/include/xsimd" DESTINATION include COMPONENT gmv)
    install(FILES "${xsimd_SOURCE_DIR}/LICENSE" DESTINATION share/licenses/xsimd COMPONENT gmv)
endif()

install(DIRECTORY inc/gmv DESTINATION include COMPONENT gmv)
install(FILES LICENSE DESTINATION share/licenses/gmv COMPONENT gmv)
add_custom_target(dist
    COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_CURRENT_BINARY_DIR}"
            --prefix "${CMAKE_CURRENT_SOURCE_DIR}/dist" --component gmv
    VERBATIM)

if(NOT MSVC)
    # Plane classification must round in the same order across lanes and tails.
    target_compile_options(gmv INTERFACE -ffp-contract=off)
endif()

if(GMV_ISA STREQUAL "sse42" AND MSVC)
    if(MSVC_VERSION LESS 1944)
        message(FATAL_ERROR "The SSE4.2 profile requires a recent MSVC with /arch:SSE4.2")
    endif()
    target_compile_options(gmv INTERFACE /arch:SSE4.2)
elseif(GMV_ISA STREQUAL "sse42")
    target_compile_options(gmv INTERFACE -msse4.2)
elseif(GMV_ISA MATCHES "^avx(2|512)$")
    if(MSVC)
        string(TOUPPER "${GMV_ISA}" arch)
        target_compile_options(gmv INTERFACE "/arch:${arch}")
    elseif(GMV_ISA STREQUAL "avx2")
        target_compile_options(gmv INTERFACE -mavx2 -mfma)
    else()
        target_compile_options(gmv INTERFACE -march=skylake-avx512)
    endif()
elseif(GMV_ISA STREQUAL "arm64" AND NOT MSVC)
    target_compile_options(gmv INTERFACE -march=armv8-a)
elseif(GMV_ISA STREQUAL "sve" AND NOT MSVC)
    target_compile_options(gmv INTERFACE -march=armv8-a+sve -msve-vector-bits=256)
elseif(NOT GMV_ISA MATCHES "^(baseline|scalar)$")
    message(FATAL_ERROR "Unsupported GMV_ISA for this compiler: ${GMV_ISA}")
endif()

add_custom_target(build-deps)
add_custom_target(clean-deps
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/clean-deps.cmake"
    VERBATIM)
if(GMV_TESTS)
    enable_testing()
    FetchContent_Declare(Catch2
        URL https://codeload.github.com/catchorg/Catch2/tar.gz/refs/tags/v3.8.1
        URL_HASH SHA256=18b3f70ac80fccc340d8c6ff0f339b2ae64944782f8d2fca2bd705cf47cadb79
        BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/catch2"
        SYSTEM)
    FetchContent_Declare(glm
        URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
        URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c
        SOURCE_SUBDIR glm/detail)
    FetchContent_MakeAvailable(Catch2 glm)
    add_dependencies(build-deps Catch2WithMain)

    add_executable(gmv_tests tests/test_gmv_oracle.cc tests/test_gmv_edges.cc tests/test_gmv_glm.cc)
    target_include_directories(gmv_tests SYSTEM PRIVATE "${glm_SOURCE_DIR}")
    target_link_libraries(gmv_tests PRIVATE gmv::gmv Catch2::Catch2WithMain)
    set_target_properties(gmv_tests PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(gmv_tests PRIVATE /W4 /permissive- /fp:precise)
    else()
        target_compile_options(gmv_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_executable(gmv_bench tools/benchmark.cc)
    target_link_libraries(gmv_bench PRIVATE gmv::gmv)
    if(ANDROID)
        foreach(target IN ITEMS gmv_tests gmv_bench)
            add_test(NAME ${target} COMMAND "${CMAKE_COMMAND}" "-Dprogram=$<TARGET_FILE:${target}>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/run-android.cmake")
        endforeach()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND CMAKE_OSX_SYSROOT MATCHES "iphonesimulator")
        foreach(target IN ITEMS gmv_tests gmv_bench)
            add_test(NAME ${target} COMMAND xcrun simctl spawn booted "$<TARGET_FILE:${target}>")
        endforeach()
    elseif(NOT CMAKE_CROSSCOMPILING)
        add_test(NAME oracle COMMAND gmv_tests)
        add_test(NAME batch COMMAND gmv_bench)
        add_custom_target(benchmark COMMAND gmv_bench DEPENDS gmv_bench VERBATIM)
    endif()
    if(NOT CMAKE_CROSSCOMPILING AND CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_executable(gmv_assert tests/test_gmv_assert.cc)
        target_link_libraries(gmv_assert PRIVATE gmv::gmv)
        foreach(operation IN ITEMS projection inverse inverse-repeated)
            add_test(NAME "assert-${operation}" COMMAND "${CMAKE_COMMAND}"
                "-Dprobe=$<TARGET_FILE:gmv_assert>" "-Doperation=${operation}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_assert.cmake")
        endforeach()
    endif()
    if(GMV_SANITIZE)
        if(MSVC)
            # Match the MSVC STL container annotations across all linked objects.
            target_compile_options(Catch2 PRIVATE /fsanitize=address)
            target_compile_options(Catch2WithMain PRIVATE /fsanitize=address)
        endif()
        foreach(target IN ITEMS gmv_tests gmv_bench)
            if(MSVC)
                target_compile_options(${target} PRIVATE /fsanitize=address)
                target_link_options(${target} PRIVATE /INCREMENTAL:NO)
            else()
                target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
                target_link_options(${target} PRIVATE -fsanitize=address,undefined)
            endif()
        endforeach()
    endif()
endif()

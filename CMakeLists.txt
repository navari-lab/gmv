cmake_minimum_required(VERSION 3.25)
project(gmv VERSION 1.0.0 LANGUAGES CXX)

include(FetchContent)
option(GMV_TESTS "Build the RC verification suite" ${PROJECT_IS_TOP_LEVEL})
option(GMV_SANITIZE "Enable ASan and, where supported, UBSan" OFF)
set(GMV_ISA "baseline" CACHE STRING "Target ISA: baseline, scalar, sse42, avx2, avx512, arm64, sve, wasm")
set_property(CACHE GMV_ISA PROPERTY STRINGS baseline scalar sse42 avx2 avx512 arm64 sve wasm)

set(FETCHCONTENT_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third-party")
# Presets share the fetched sources. A download step only works with the
# generator that created it, so each generator gets its own.
string(MAKE_C_IDENTIFIER "${CMAKE_GENERATOR}" generator)
add_library(gmv INTERFACE)
add_library(gmv::gmv ALIAS gmv)
target_compile_features(gmv INTERFACE cxx_std_17)
target_include_directories(gmv INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>" "$<INSTALL_INTERFACE:include>")
if(GMV_ISA STREQUAL "scalar")
    target_compile_definitions(gmv INTERFACE "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:GMV_FORCE_SCALAR=1>")
else()
    FetchContent_Declare(xsimd
        URL https://codeload.github.com/xtensor-stack/xsimd/tar.gz/refs/tags/14.0.0
        URL_HASH SHA256=17de0236954955c10c09d6938d4c5f3a3b92d31be5dadd1d5d09fc1b15490dce
        SUBBUILD_DIR "${FETCHCONTENT_BASE_DIR}/xsimd-subbuild-${generator}"
        # Only fetch the headers. The CMake project of xsimd needs a C compiler,
        # reads BUILD_TESTS from the cache and installs more files.
        SOURCE_SUBDIR include)
    FetchContent_MakeAvailable(xsimd)
    target_include_directories(gmv SYSTEM INTERFACE "$<BUILD_INTERFACE:${xsimd_SOURCE_DIR}/include>")
    install(DIRECTORY "${xsimd_SOURCE_DIR}/include/xsimd" DESTINATION include COMPONENT gmv)
    install(FILES "${xsimd_SOURCE_DIR}/LICENSE" DESTINATION share/licenses/xsimd COMPONENT gmv)
endif()

install(DIRECTORY inc/gmv DESTINATION include COMPONENT gmv)
install(FILES LICENSE DESTINATION share/licenses/gmv COMPONENT gmv)

# The package for find_package(gmv). A parent project that exports a library with
# gmv in its interface needs the export set as well.
include(CMakePackageConfigHelpers)
set(package "${CMAKE_CURRENT_BINARY_DIR}/package")
configure_file(cmake/gmv-config.cmake.in "${package}/gmv-config.cmake" @ONLY)
write_basic_package_version_file("${package}/gmv-config-version.cmake"
    COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
install(FILES cmake/gmv-options.cmake "${package}/gmv-config.cmake" "${package}/gmv-config-version.cmake"
    DESTINATION share/cmake/gmv COMPONENT gmv)
install(TARGETS gmv EXPORT gmv-targets)
install(EXPORT gmv-targets NAMESPACE gmv:: DESTINATION share/cmake/gmv COMPONENT gmv)

include(cmake/gmv-options.cmake)
gmv_compile_options("${GMV_ISA}" options error)
if(error)
    message(FATAL_ERROR "${error}")
endif()
target_compile_options(gmv INTERFACE "$<BUILD_INTERFACE:${options}>")
# The target property GMV_FAST_MATH also defines the macro for the headers, because
# some compilers do not report every fast-math option.
set(fast "$<BOOL:$<GENEX_EVAL:$<TARGET_PROPERTY:GMV_FAST_MATH>>>")
target_compile_definitions(gmv INTERFACE
    "$<$<AND:$<COMPILE_LANGUAGE:CXX,OBJCXX>,${fast}>:GMV_FAST_MATH=1>")

if(PROJECT_IS_TOP_LEVEL)
    add_custom_target(dist
        COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_CURRENT_BINARY_DIR}"
                --prefix "${CMAKE_CURRENT_SOURCE_DIR}/dist" --component gmv
        VERBATIM)
    add_custom_target(build-deps)
    add_custom_target(clean-deps
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/clean-deps.cmake"
        VERBATIM)
endif()
if(GMV_TESTS)
    enable_testing()
    FetchContent_Declare(Catch2
        URL https://codeload.github.com/catchorg/Catch2/tar.gz/refs/tags/v3.8.1
        URL_HASH SHA256=18b3f70ac80fccc340d8c6ff0f339b2ae64944782f8d2fca2bd705cf47cadb79
        SUBBUILD_DIR "${FETCHCONTENT_BASE_DIR}/catch2-subbuild-${generator}"
        BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/catch2")
    FetchContent_Declare(glm
        URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
        URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c
        SUBBUILD_DIR "${FETCHCONTENT_BASE_DIR}/glm-subbuild-${generator}"
        SOURCE_SUBDIR glm/detail)
    FetchContent_MakeAvailable(Catch2 glm)
    # FetchContent_Declare(SYSTEM) fails before CMake 3.25.2. The property works.
    set_target_properties(Catch2 Catch2WithMain PROPERTIES SYSTEM ON)
    if(TARGET build-deps)
        add_dependencies(build-deps Catch2WithMain)
    endif()

    # One file uses fast math. The tests compare it with the rest of the program.
    add_library(gmv_fast_math OBJECT tests/fast_math_calls.cc)
    target_link_libraries(gmv_fast_math PRIVATE gmv::gmv)
    add_executable(gmv_tests tests/test_gmv_oracle.cc tests/test_gmv_edges.cc tests/test_gmv_glm.cc
        tests/test_gmv_fast_math.cc $<TARGET_OBJECTS:gmv_fast_math>)
    target_include_directories(gmv_tests SYSTEM PRIVATE "${glm_SOURCE_DIR}")
    target_link_libraries(gmv_tests PRIVATE gmv::gmv Catch2::Catch2WithMain)
    # The property takes generator expressions. An unevaluated one would count as ON.
    set_target_properties(gmv_tests PROPERTIES CXX_EXTENSIONS OFF GMV_FAST_MATH "$<BOOL:OFF>")
    set_target_properties(gmv_fast_math PROPERTIES CXX_EXTENSIONS OFF GMV_FAST_MATH ON)
    if(MSVC)
        target_compile_options(gmv_tests PRIVATE /W4 /permissive- /fp:precise)
        target_compile_options(gmv_fast_math PRIVATE /W4 /permissive- /fp:fast)
    else()
        target_compile_options(gmv_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(gmv_fast_math PRIVATE -Wall -Wextra -Wpedantic -ffast-math)
    endif()
    # An explicit profile must not fall back to another backend unnoticed.
    set(backend_sse42 sse4.2)
    set(backend_avx2 fma3+avx2)
    set(backend_avx512 avx512bw)
    set(backend_arm64 arm64+neon)
    set(backend_sve arm64+sve)
    set(backend_wasm wasm)
    if(DEFINED backend_${GMV_ISA})
        target_compile_definitions(gmv_tests PRIVATE "GMV_EXPECTED_BACKEND=\"${backend_${GMV_ISA}}\"")
    endif()
    add_executable(gmv_bench tools/benchmark.cc)
    target_link_libraries(gmv_bench PRIVATE gmv::gmv)
    if(EMSCRIPTEN)
        # The benchmark arrays need more than the default fixed heap.
        target_link_options(gmv_bench PRIVATE -sALLOW_MEMORY_GROWTH)
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME oracle COMMAND gmv_tests)
        add_test(NAME batch COMMAND gmv_bench)
    elseif(ANDROID)
        foreach(target IN ITEMS gmv_tests gmv_bench)
            add_test(NAME ${target} COMMAND "${CMAKE_COMMAND}" "-Dprogram=$<TARGET_FILE:${target}>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/run-android.cmake")
        endforeach()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
        foreach(target IN ITEMS gmv_tests gmv_bench)
            add_test(NAME ${target} COMMAND xcrun simctl spawn booted "$<TARGET_FILE:${target}>")
        endforeach()
    endif()
    if(NOT CMAKE_CROSSCOMPILING)
        if(PROJECT_IS_TOP_LEVEL)
            add_custom_target(benchmark COMMAND gmv_bench DEPENDS gmv_bench VERBATIM)
        endif()
        # A second project finds the installed package with the same tools.
        set(settings)
        foreach(entry IN ITEMS CMAKE_CXX_COMPILER CMAKE_CXX_FLAGS CMAKE_MAKE_PROGRAM CMAKE_TOOLCHAIN_FILE
                CMAKE_GENERATOR_PLATFORM CMAKE_GENERATOR_TOOLSET CMAKE_OSX_ARCHITECTURES)
            if(${entry})
                list(APPEND settings "-D${entry}=${${entry}}")
            endif()
        endforeach()
        if(xsimd_SOURCE_DIR)
            list(APPEND settings "-DFETCHCONTENT_SOURCE_DIR_XSIMD=${xsimd_SOURCE_DIR}")
        endif()
        add_test(NAME package COMMAND "${CMAKE_COMMAND}" "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dbuild=${CMAKE_CURRENT_BINARY_DIR}" "-Dconfig=$<CONFIG>" "-Dgenerator=${CMAKE_GENERATOR}"
            "-Dsettings=${settings}" "-Disa=${GMV_ISA}" "-Dbackend=${backend_${GMV_ISA}}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_package.cmake")
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            add_executable(gmv_assert tests/test_gmv_assert.cc)
            target_link_libraries(gmv_assert PRIVATE gmv::gmv)
            foreach(operation IN ITEMS projection inverse inverse-repeated inverse-range inverse-limit frustum to_quat)
                add_test(NAME "assert-${operation}" COMMAND "${CMAKE_COMMAND}"
                    "-Dprobe=$<TARGET_FILE:gmv_assert>" "-Doperation=${operation}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_assert.cmake")
            endforeach()
        endif()
    endif()
    if(GMV_SANITIZE)
        if(MSVC)
            # Match the MSVC STL container annotations across all linked objects.
            target_compile_options(Catch2 PRIVATE /fsanitize=address)
            target_compile_options(Catch2WithMain PRIVATE /fsanitize=address)
        endif()
        foreach(target IN ITEMS gmv_tests gmv_fast_math gmv_bench)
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

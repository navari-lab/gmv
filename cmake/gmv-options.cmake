# Finds the compiler options for a target that uses gmv. CMakeLists.txt calls this
# for a source build and gmv-config.cmake for an installed package. The options
# therefore fit the compiler of the project, not the one that built the package.
#
# isa is a value of GMV_ISA. The function stores the result in the variable that
# options names, or the reason for a failure in the one that error names.
function(gmv_compile_options isa options error)
    set(${error} "" PARENT_SCOPE)
    set(clang_cl OFF)
    if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(clang_cl ON)
    endif()

    # Plane classification must round in the same order across lanes and tails. A
    # target with fast math does not need the option. It can set the target property
    # GMV_FAST_MATH, so the compiler may still fuse in the other code of that target.
    # The value may be a generator expression such as $<CONFIG:Release>.
    set(flags)
    set(precise "$<NOT:$<BOOL:$<GENEX_EVAL:$<TARGET_PROPERTY:GMV_FAST_MATH>>>>")
    if(clang_cl)
        list(APPEND flags "$<${precise}:/clang:-ffp-contract=off>")
    elseif(NOT MSVC)
        list(APPEND flags "$<${precise}:-ffp-contract=off>")
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # Clang warns if that option changes a part of -ffast-math or -ffp-model. The
        # warning had another name before Clang 18.
        include(CheckCXXCompilerFlag)
        foreach(name IN ITEMS overriding-option overriding-t-option)
            string(MAKE_C_IDENTIFIER "GMV_WNO_${name}" known)
            check_cxx_compiler_flag(-Wno-${name} ${known})
            if(${known})
                list(APPEND flags "$<${precise}:-Wno-${name}>")
                break()
            endif()
        endforeach()
    endif()

    if(isa STREQUAL "sse42" AND MSVC AND NOT clang_cl)
        if(MSVC_VERSION LESS 1944)
            set(${error} "The SSE4.2 profile requires a recent MSVC with /arch:SSE4.2" PARENT_SCOPE)
        endif()
        # MSVC defines no macro for SSE4.2, and xsimd tests the one of GCC and Clang.
        list(APPEND flags /arch:SSE4.2 /D__SSE4_2__)
    elseif(isa STREQUAL "sse42")
        list(APPEND flags -msse4.2)
    elseif(isa MATCHES "^avx(2|512)$" AND MSVC)
        string(TOUPPER "${isa}" arch)
        list(APPEND flags "/arch:${arch}")
    elseif(isa STREQUAL "avx2")
        list(APPEND flags -mavx2 -mfma)
    elseif(isa STREQUAL "avx512")
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 10)
            set(${error} "The AVX-512 profile requires GCC 10 or later" PARENT_SCOPE)
        endif()
        list(APPEND flags -march=skylake-avx512)
    elseif(isa STREQUAL "arm64" AND NOT MSVC)
        list(APPEND flags -march=armv8-a)
    elseif(isa STREQUAL "sve" AND NOT MSVC)
        list(APPEND flags -march=armv8-a+sve -msve-vector-bits=256)
    elseif(isa STREQUAL "wasm" AND EMSCRIPTEN)
        list(APPEND flags -msimd128)
    elseif(NOT isa MATCHES "^(baseline|scalar)$")
        set(${error} "Unsupported GMV_ISA for this compiler: ${isa}" PARENT_SCOPE)
    endif()
    # Only C++ sources take these flags. A consumer may also contain NASM or Swift.
    set(${options} "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${flags}>" PARENT_SCOPE)
endfunction()

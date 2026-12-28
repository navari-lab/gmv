# Installs gmv to a scratch folder and builds the project in tests/package with it.
# source, build and config describe the build of gmv, settings holds the cache
# entries that both builds share, and backend is empty or the expected backend.
cmake_minimum_required(VERSION 3.25)
set(work "${build}/package-test")
file(REMOVE_RECURSE "${work}")

function(run)
    execute_process(COMMAND ${ARGV} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        list(JOIN ARGV " " command)
        message(FATAL_ERROR "${command}\n${output}")
    endif()
endfunction()

run("${CMAKE_COMMAND}" --install "${build}" --prefix "${work}/gmv" --component gmv --config "${config}")
set(configure "${CMAKE_COMMAND}" -S "${source}/tests/package" -G "${generator}" ${settings}
    "-DCMAKE_BUILD_TYPE=${config}")
set(find_package "-DCMAKE_PREFIX_PATH=${work}/gmv")

# The instruction set of the package, then another one that the project selects
if(isa STREQUAL "scalar")
    set(backend scalar)
endif()
run(${configure} -B "${work}/default" "${find_package}" "-DGMV_EXPECTED_BACKEND=${backend}")
run("${CMAKE_COMMAND}" --build "${work}/default" --config "${config}")
run(${configure} -B "${work}/scalar" "${find_package}" -DGMV_ISA=scalar -DGMV_EXPECTED_BACKEND=scalar)
run("${CMAKE_COMMAND}" --build "${work}/scalar" --config "${config}")

# A parent project can export a library that links gmv from the source tree.
run(${configure} -B "${work}/subproject" "-DGMV_SOURCE=${source}" "-DGMV_ISA=${isa}")

# A wrong instruction set gives a reason and not a broken target.
function(expect_error isa reason)
    execute_process(COMMAND ${configure} -B "${work}/error" "${find_package}" "-DGMV_ISA=${isa}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(result EQUAL 0 OR NOT output MATCHES "${reason}")
        message(FATAL_ERROR "Expected \"${reason}\" for GMV_ISA=${isa}, got ${result}: ${output}")
    endif()
endfunction()
expect_error(mmx "Unsupported GMV_ISA")
if(isa STREQUAL "scalar")
    expect_error(baseline "no SIMD backend")
endif()

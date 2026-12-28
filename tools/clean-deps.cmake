# Run between builds. Reconfigure each affected preset before building again.
foreach(name IN ITEMS xsimd catch2 glm)
    file(GLOB dirs LIST_DIRECTORIES true "${CMAKE_CURRENT_LIST_DIR}/../third-party/${name}-*")
    if(dirs)
        file(REMOVE_RECURSE ${dirs})
    endif()
endforeach()

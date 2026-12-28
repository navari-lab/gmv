# Run between builds. Reconfigure each affected preset before building again.
set(deps "${CMAKE_CURRENT_LIST_DIR}/../third-party")
foreach(name IN ITEMS xsimd catch2 glm)
    file(REMOVE_RECURSE "${deps}/${name}-src" "${deps}/${name}-subbuild" "${deps}/${name}-build")
endforeach()

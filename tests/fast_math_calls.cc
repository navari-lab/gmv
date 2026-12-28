// CMakeLists.txt compiles this file with fast math, like a part of a game engine.
// It returns results without judging them, because checks for NaN do not work here.

// The headers must recognize fast math without the macro that CMake defines.
#undef GMV_FAST_MATH
#include "gmv_calls.h"

#include <limits>

#if !GMV_DETAIL_FAST_MATH
#error "This file needs fast math"
#endif

// The linker would merge these functions with the ones in the other files if they
// had no names of their own.
using gmv::batch::fast_math::distance_sq;
using gmv::fast_math::inverse;

const GmvCalls& fast_math_calls() {
    static const GmvCalls calls = make_gmv_calls();
    return calls;
}

// The compiler sees these inputs and could evaluate the calls itself. All of them
// are finite, because it may drop a NaN or infinity that it knows.
void fast_math_constants(gmv::vec3 (&vectors)[2], gmv::quat& rotation, gmv::mat4& view, gmv::vec4& midpoint) {
    constexpr float max = std::numeric_limits<float>::max();
    vectors[0] = gmv::normalize(gmv::vec3(0, 0, 1e-7f));
    vectors[1] = gmv::normalize(gmv::vec3(0, -0x1p100f, 0));
    rotation = gmv::nlerp(gmv::quat(0, 0, 0, 0), gmv::quat(0, 0, 0, 0), 0.5f);
    view = gmv::look_at(gmv::vec3(max, 0, 0), gmv::vec3(-max, 0, 0), gmv::vec3(0, 1, 0));
    midpoint = gmv::lerp(gmv::vec4(max, -max, 2, 1), gmv::vec4(-max, max, 4, 1), 0.5f);
}

#pragma once

#include <cstddef>
#include <cstdint>

#include "gmv/gmv_batch.h"
#include "gmv/gmv_transform.h"

// Every function that compiles differently with fast math. test_gmv_fast_math.cc
// and fast_math_calls.cc fill the same table with their own compiler options.
struct GmvCalls {
    using vec3 = gmv::vec3;
    using vec4 = gmv::vec4;
    using quat = gmv::quat;
    using mat4 = gmv::mat4;

    bool fast_math;

    vec4 (*add4)(const vec4&, const vec4&);
    vec4 (*subtract4)(const vec4&, const vec4&);
    vec4 (*multiply4)(const vec4&, float);
    vec4 (*negate4)(const vec4&);
    float (*dot4)(const vec4&, const vec4&);
    float (*length4)(const vec4&);
    vec4 (*normalize4)(const vec4&);
    vec4 (*lerp)(const vec4&, const vec4&, float);

    vec3 (*add3)(const vec3&, const vec3&);
    vec3 (*subtract3)(const vec3&, const vec3&);
    vec3 (*multiply3)(const vec3&, float);
    vec3 (*negate3)(const vec3&);
    float (*dot3)(const vec3&, const vec3&);
    float (*length3)(const vec3&);
    vec3 (*cross)(const vec3&, const vec3&);
    vec3 (*normalize3)(const vec3&);
    vec3 (*lerp3)(const vec3&, const vec3&, float);

    float (*dot_quat)(const quat&, const quat&);
    quat (*normalize_quat)(const quat&);
    quat (*conjugate)(const quat&);
    quat (*multiply_quat)(const quat&, const quat&);
    vec3 (*rotate)(const quat&, const vec3&);
    quat (*nlerp)(const quat&, const quat&, float);
    quat (*slerp)(const quat&, const quat&, float);

    mat4 (*transpose)(const mat4&);
    mat4 (*inverse)(const mat4&);
    mat4 (*inverse_above)(const mat4&, float);
    vec4 (*multiply_vector)(const mat4&, const vec4&);
    mat4 (*multiply_matrix)(const mat4&, const mat4&);
    mat4 (*translate)(const vec3&);
    mat4 (*scale)(const vec3&);
    mat4 (*to_mat4)(const quat&);
    quat (*axis_angle)(const vec3&, float);
    quat (*to_quat)(const mat4&);
    mat4 (*trs)(const vec3&, const quat&, const vec3&);
    mat4 (*look_at)(const vec3&, const vec3&, const vec3&);
    mat4 (*perspective_zo)(float, float, float, float);
    mat4 (*perspective_rz)(float, float, float, float);
    mat4 (*perspective_rz_inf)(float, float, float);
    mat4 (*ortho_zo)(float, float, float, float, float, float);
    mat4 (*ortho_rz)(float, float, float, float, float, float);

    decltype(&gmv::batch::frustum_planes) frustum_planes;
    decltype(&gmv::batch::distance_sq) distance_sq;
    decltype(&gmv::batch::frustum_cull_sphere) frustum_cull_sphere;
    decltype(&gmv::batch::trs_update) trs_update;
};

static GmvCalls make_gmv_calls() {
    return {GMV_DETAIL_FAST_MATH != 0,
            gmv::operator+, gmv::operator-, gmv::operator*, gmv::operator-, gmv::dot, gmv::length, gmv::normalize,
            gmv::lerp, gmv::operator+, gmv::operator-, gmv::operator*, gmv::operator-, gmv::dot, gmv::length, gmv::cross,
            gmv::normalize, gmv::lerp, gmv::dot, gmv::normalize, gmv::conjugate, gmv::mul, gmv::rotate,
            gmv::nlerp, gmv::slerp, gmv::transpose, gmv::inverse, gmv::inverse, gmv::mul, gmv::mul, gmv::translate,
            gmv::scale, gmv::to_mat4, gmv::axis_angle, gmv::to_quat, gmv::trs, gmv::look_at, gmv::perspective_zo, gmv::perspective_rz, gmv::perspective_rz_inf,
            gmv::ortho_zo, gmv::ortho_rz,
            gmv::batch::frustum_planes, gmv::batch::distance_sq, gmv::batch::frustum_cull_sphere, gmv::batch::trs_update};
}

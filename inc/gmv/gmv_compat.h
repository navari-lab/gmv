// gmv/gmv_compat.h
// Tier-1 gmVulkan (gmv) GLM Compatibility Shim
// Standard: C++17 | Target: Vulkan 1.1+
//
// ============================================================================
// AGENT & DEVELOPER CONTRACT (READ BEFORE MODIFYING):
// 1. Right-Handed, Y-Up (+X right, +Y up, -Z forward).
// 2. Clip-space depth is [0, 1] NATIVE by default (perspective -> perspective_zo).
//    Use perspective_rz() or perspective_rz_inf() explicitly for Reverse-Z.
// 3. Column-major matrices (m[col][row]), matching SPIR-V/Slang/WGSL identically.
// 4. Quaternions are scalar-last (x, y, z, w).
// 5. BANNED: gmv::vec3 inside UBO/SSBO structs (use gmv::vec4).
// 6. BANNED: #define GLM_FORCE_* macros (not used, not needed).
// 7. Use direct aliases or short forwards to Tier A gmv::.
//    Unsupported GLM gtx/ extensions intentionally fail to compile.
// ============================================================================

#pragma once

#include "gmv_ops.h"
#include "gmv_transform.h"
#include "gmv_types.h"

namespace gmv::compat {

// Core type aliases
using vec2 = gmv::vec2;
using vec3 = gmv::vec3;
using vec4 = gmv::vec4;
using quat = gmv::quat;
using mat4 = gmv::mat4;

// Re-export identical signatures to avoid duplicate overloads through ADL.
using gmv::radians;
using gmv::degrees;
using gmv::dot;
using gmv::cross;
using gmv::length;
using gmv::normalize;
using gmv::rotate;
using gmv::slerp;
using gmv::transpose;
using gmv::inverse;
using gmv::value_ptr;

GMV_DETAIL_BEGIN_FUNCTIONS

[[nodiscard]] inline vec3 mix(const vec3& a, const vec3& b, float t) noexcept { return gmv::lerp(a, b, t); }
[[nodiscard]] inline vec4 mix(const vec4& a, const vec4& b, float t) noexcept { return gmv::lerp(a, b, t); }
[[nodiscard]] inline quat angleAxis(float angle, const vec3& axis) noexcept { return gmv::axis_angle(axis, angle); }
[[nodiscard]] inline quat quat_cast(const mat4& m) noexcept { return gmv::to_quat(m); }
[[nodiscard]] inline mat4 mat4_cast(const quat& q) noexcept { return gmv::to_mat4(q); }

[[nodiscard]] inline mat4 translate(const mat4& m, const vec3& t) noexcept {
    return gmv::mul(m, gmv::translate(t));
}

[[nodiscard]] inline mat4 scale(const mat4& m, const vec3& s) noexcept {
    return gmv::mul(m, gmv::scale(s));
}

[[nodiscard]] inline mat4 lookAt(const vec3& eye, const vec3& target, const vec3& up) noexcept {
    return gmv::look_at(eye, target, up);
}

GMV_DETAIL_END_FUNCTIONS

}  // namespace gmv::compat

namespace gmv {

GMV_DETAIL_BEGIN_FUNCTIONS

// Vulkan-native [0, 1] default projections.
[[nodiscard]] inline mat4 perspective(float fov_y_rad, float aspect, float z_near, float z_far) noexcept {
    return gmv::perspective_zo(fov_y_rad, aspect, z_near, z_far);
}

[[nodiscard]] inline mat4 ortho(float left, float right, float bottom, float top,
                                float z_near, float z_far) noexcept {
    return gmv::ortho_zo(left, right, bottom, top, z_near, z_far);
}

GMV_DETAIL_END_FUNCTIONS

}  // namespace gmv

namespace gmv::compat {

using gmv::perspective;
using gmv::ortho;

}  // namespace gmv::compat

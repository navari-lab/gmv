// gmv/gmv_transform.h
// gmVulkan (gmv) Transform & Projection Kernels
// Standard: C++17 | Target: Vulkan 1.1+ | SIMD: xsimd (Locked 128-bit 4-lane)
//
// All projections output Right-Handed, [0, 1] NDC depth (or Reverse-Z [1, 0]).
// Framebuffer Y-flip is handled by Vulkan 1.1 core negative viewport height:
//   viewport.y = static_cast<float>(extent.height);
//   viewport.height = -static_cast<float>(extent.height);

#pragma once

#include <cassert>
#include <cmath>
#include <limits>

#include "gmv_ops.h"

namespace gmv {

// -----------------------------------------------------------------------------
// Tier A Vector Helpers
// -----------------------------------------------------------------------------
[[nodiscard]] inline vec3 operator-(const vec3& a, const vec3& b) noexcept {
    return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

[[nodiscard]] inline float dot(const vec3& a, const vec3& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] inline float length_sq(const vec3& v) noexcept {
    return dot(v, v);
}

[[nodiscard]] inline vec3 cross(const vec3& a, const vec3& b) noexcept {
    return vec3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

// Safe normalize: returns (0,0,0) if length_sq <= 1e-12f (never emits NaN).
[[nodiscard]] inline vec3 normalize(const vec3& v) noexcept {
    const f32x4 unit = detail::normalized(f32x4(v.x, v.y, v.z, 0.0f), f32x4(0.0f));
    return vec3(unit.get(0), unit.get(1), unit.get(2));
}

// -----------------------------------------------------------------------------
// Tier A 4-Wide xsimd Matrix Multiplication
// -----------------------------------------------------------------------------
[[nodiscard]] inline vec4 mul(const mat4& m, const vec4& v) noexcept {
    const f32x4 c0 = m.cols[0].load();
    const f32x4 c1 = m.cols[1].load();
    const f32x4 c2 = m.cols[2].load();
    const f32x4 c3 = m.cols[3].load();

    f32x4 res = c0 * f32x4(v.x);
    res = detail::fma(c1, f32x4(v.y), res);
    res = detail::fma(c2, f32x4(v.z), res);
    res = detail::fma(c3, f32x4(v.w), res);
    return vec4::from_batch(res);
}

[[nodiscard]] inline mat4 mul(const mat4& a, const mat4& b) noexcept {
    return mat4(
        mul(a, b.cols[0]),
        mul(a, b.cols[1]),
        mul(a, b.cols[2]),
        mul(a, b.cols[3])
    );
}

// -----------------------------------------------------------------------------
// Translation / Scale / Rotation / TRS
// -----------------------------------------------------------------------------
[[nodiscard]] inline mat4 translate(const vec3& t) noexcept {
    mat4 out = mat4::identity();
    out[3] = vec4(t.x, t.y, t.z, 1.0f);
    return out;
}

[[nodiscard]] inline mat4 scale(const vec3& s) noexcept {
    mat4 out = mat4::zero();
    out[0][0] = s.x;
    out[1][1] = s.y;
    out[2][2] = s.z;
    out[3][3] = 1.0f;
    return out;
}

// Caller contract: q MUST be unit length (documented in SPEC_EDGE_CASES.md).
[[nodiscard]] inline mat4 to_mat4(const quat& q) noexcept {
    const float xx = q.x * q.x;
    const float yy = q.y * q.y;
    const float zz = q.z * q.z;
    const float xy = q.x * q.y;
    const float xz = q.x * q.z;
    const float yz = q.y * q.z;
    const float wx = q.w * q.x;
    const float wy = q.w * q.y;
    const float wz = q.w * q.z;

    return mat4(
        vec4(1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz),        2.0f * (xz - wy),        0.0f),
        vec4(2.0f * (xy - wz),        1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx),        0.0f),
        vec4(2.0f * (xz + wy),        2.0f * (yz - wx),        1.0f - 2.0f * (xx + yy), 0.0f),
        vec4(0.0f,                    0.0f,                    0.0f,                    1.0f)
    );
}

[[nodiscard]] inline mat4 trs(const vec3& t, const quat& q, const vec3& s) noexcept {
    mat4 r = to_mat4(q);
    r[0].store(r[0].load() * f32x4(s.x));
    r[1].store(r[1].load() * f32x4(s.y));
    r[2].store(r[2].load() * f32x4(s.z));
    r[3] = vec4(t.x, t.y, t.z, 1.0f);
    return r;
}

// -----------------------------------------------------------------------------
// View Matrix: look_at (RH, Y-Up)
// Edge-case guards: returns identity if eye == target; falls back up axis to
// +Z if forward is collinear with up.
// -----------------------------------------------------------------------------
[[nodiscard]] inline mat4 look_at(const vec3& eye, const vec3& target, const vec3& up) noexcept {
    vec3 direction = target - eye;
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z)) {
        // A finite separation may exceed float range. Halve both endpoints
        // before subtraction to preserve its direction without overflowing.
        direction = vec3(target.x * 0.5f - eye.x * 0.5f,
                         target.y * 0.5f - eye.y * 0.5f,
                         target.z * 0.5f - eye.z * 0.5f);
    }
    const vec3 f = normalize(direction);
    if (length_sq(f) == 0.0f) {
        return mat4::identity();
    }

    vec3 safe_up = normalize(up);
    if (length_sq(safe_up) <= kEpsilonSq || std::fabs(dot(f, safe_up)) > 0.9999f) {
        safe_up = (std::fabs(f.z) < 0.9f) ? vec3(0.0f, 0.0f, 1.0f) : vec3(1.0f, 0.0f, 0.0f);
    }

    const vec3 s = normalize(cross(f, safe_up));
    const vec3 u = cross(s, f);

    const auto project = [&eye](const vec3& axis) {
        return double(axis.x) * double(eye.x) + double(axis.y) * double(eye.y) +
               double(axis.z) * double(eye.z);
    };
    const double x = -project(s), y = -project(u), z = project(f);
    const double limit = double((std::numeric_limits<float>::max)());
    if (std::fabs(x) > limit || std::fabs(y) > limit || std::fabs(z) > limit) {
        return mat4::identity();
    }
    return mat4(
        vec4(s.x, u.x, -f.x, 0.0f),
        vec4(s.y, u.y, -f.y, 0.0f),
        vec4(s.z, u.z, -f.z, 0.0f),
        vec4(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), 1.0f)
    );
}

// -----------------------------------------------------------------------------
// Vulkan Native Projections (Column-Major, RH)
// -----------------------------------------------------------------------------

namespace detail {

[[nodiscard]] inline mat4 invalid_projection() noexcept {
    assert(false && "gmv projection parameters or coefficients out of range");
    return mat4::identity();
}

[[nodiscard]] inline bool fits_float(double v) noexcept {
    return std::fabs(v) <= double((std::numeric_limits<float>::max)()) &&
           (v == 0.0 || static_cast<float>(v) != 0.0f);
}

[[nodiscard]] inline mat4 perspective(float fov, float aspect, float z_near, float z_far,
                                      bool reverse, bool infinite) noexcept {
    if (!(fov > 0.0f && fov < kPi && aspect > kEpsilon && std::isfinite(aspect) &&
          z_near > 0.0f && std::isfinite(z_near) && (infinite || (z_far > z_near && std::isfinite(z_far))))) {
        return invalid_projection();
    }

    const double n = double(z_near);
    const double f = double(z_far);
    const double y = 1.0 / std::tan(0.5 * double(fov));
    const double x = y / double(aspect);
    const double z = infinite ? 0.0 : (reverse ? n : -f) / (f - n);
    const double offset = infinite ? n : (reverse ? 1.0 : -1.0) * n * f / (f - n);
    if (!fits_float(x) || !fits_float(y) || !fits_float(z) || !fits_float(offset)) {
        return invalid_projection();
    }
    return mat4(
        vec4(static_cast<float>(x), 0.0f, 0.0f, 0.0f),
        vec4(0.0f, static_cast<float>(y), 0.0f, 0.0f),
        vec4(0.0f, 0.0f, static_cast<float>(z), -1.0f),
        vec4(0.0f, 0.0f, static_cast<float>(offset), 0.0f)
    );
}

[[nodiscard]] inline mat4 ortho(float left, float right, float bottom, float top,
                                float z_near, float z_far, bool reverse) noexcept {
    const double width = double(right) - double(left);
    const double height = double(top) - double(bottom);
    const double depth = double(z_far) - double(z_near);
    if (width == 0.0 || height == 0.0 || depth <= 0.0 ||
        !std::isfinite(width) || !std::isfinite(height) || !std::isfinite(depth)) {
        return invalid_projection();
    }
    const double x = 2.0 / width;
    const double y = 2.0 / height;
    const double z = (reverse ? 1.0 : -1.0) / depth;
    const double tx = -(double(right) + double(left)) / width;
    const double ty = -(double(top) + double(bottom)) / height;
    const double tz = double(reverse ? z_far : -z_near) / depth;
    if (!fits_float(x) || !fits_float(y) || !fits_float(z) ||
        !fits_float(tx) || !fits_float(ty) || !fits_float(tz)) {
        return invalid_projection();
    }
    return mat4(
        vec4(static_cast<float>(x), 0.0f, 0.0f, 0.0f),
        vec4(0.0f, static_cast<float>(y), 0.0f, 0.0f),
        vec4(0.0f, 0.0f, static_cast<float>(z), 0.0f),
        vec4(static_cast<float>(tx), static_cast<float>(ty), static_cast<float>(tz), 1.0f)
    );
}

}  // namespace detail

[[nodiscard]] inline mat4 perspective_zo(float fov_y_rad, float aspect, float z_near, float z_far) noexcept {
    return detail::perspective(fov_y_rad, aspect, z_near, z_far, false, false);
}

[[nodiscard]] inline mat4 perspective_rz(float fov_y_rad, float aspect, float z_near, float z_far) noexcept {
    return detail::perspective(fov_y_rad, aspect, z_near, z_far, true, false);
}

[[nodiscard]] inline mat4 perspective_rz_inf(float fov_y_rad, float aspect, float z_near) noexcept {
    return detail::perspective(fov_y_rad, aspect, z_near, 0.0f, true, true);
}

[[nodiscard]] inline mat4 ortho_zo(float left, float right, float bottom, float top,
                                   float z_near, float z_far) noexcept {
    return detail::ortho(left, right, bottom, top, z_near, z_far, false);
}

[[nodiscard]] inline mat4 ortho_rz(float left, float right, float bottom, float top,
                                   float z_near, float z_far) noexcept {
    return detail::ortho(left, right, bottom, top, z_near, z_far, true);
}

}  // namespace gmv

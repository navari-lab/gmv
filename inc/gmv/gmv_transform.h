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

#include "gmv_ops.h"

namespace gmv {

GMV_DETAIL_BEGIN_FUNCTIONS

// -----------------------------------------------------------------------------
// Tier A Vector Helpers
// -----------------------------------------------------------------------------
[[nodiscard]] inline vec3 operator+(const vec3& a, const vec3& b) noexcept {
    return vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

[[nodiscard]] inline vec3 operator-(const vec3& a, const vec3& b) noexcept {
    return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

[[nodiscard]] inline vec3 operator*(const vec3& v, float s) noexcept {
    return vec3(v.x * s, v.y * s, v.z * s);
}

[[nodiscard]] inline vec3 operator*(float s, const vec3& v) noexcept {
    return v * s;
}

[[nodiscard]] inline vec3 operator-(const vec3& v) noexcept {
    return vec3(-v.x, -v.y, -v.z);
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE float dot(const vec3& a, const vec3& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE float length_sq(const vec3& v) noexcept {
    return dot(v, v);
}

[[nodiscard]] inline float length(const vec3& v) noexcept {
    return detail::square_root(length_sq(v));
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE vec3 cross(const vec3& a, const vec3& b) noexcept {
    return vec3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

// Safe normalize: returns (0,0,0) if length_sq <= 1e-12f (never emits NaN).
[[nodiscard]] GMV_DETAIL_SIMD_INLINE vec3 normalize(const vec3& v) noexcept {
    const f32x4 unit = detail::normalized(f32x4(v.x, v.y, v.z, 0.0f), f32x4(0.0f));
    return vec3(unit.get(0), unit.get(1), unit.get(2));
}

[[nodiscard]] inline vec3 lerp(const vec3& a, const vec3& b, float t) noexcept {
    const vec4 blended = lerp(vec4(a, 0.0f), vec4(b, 0.0f), t);
    return vec3(blended.x, blended.y, blended.z);
}

namespace detail {

// Cross product of the first three lanes. The last lane is zero.
[[nodiscard]] inline f32x4 cross(const f32x4& a, const f32x4& b) noexcept {
    return pick<1, 2, 0, 3>(a * pick<1, 2, 0, 3>(b) - pick<1, 2, 0, 3>(a) * b);
}

}  // namespace detail

// Rotates v by q, like mul(to_mat4(q), vec4(v, 0)) but without the matrix.
// Caller contract: q MUST be unit length (documented in SPEC_EDGE_CASES.md).
[[nodiscard]] inline vec3 rotate(const quat& q, const vec3& v) noexcept {
    const f32x4 axis = q.load();
    const f32x4 from(v.x, v.y, v.z, 0.0f);
    const f32x4 side = detail::cross(axis, from);
    const f32x4 half = side * f32x4(q.w) + detail::cross(axis, side);
    const f32x4 to = from + (half + half);
    return vec3(to.get(0), to.get(1), to.get(2));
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

GMV_DETAIL_PRECISE_PUSH

// Rotates by the angle in radians around the axis, counterclockwise when the axis
// points at the viewer. The axis may have any length. Without a usable axis or
// angle the result is the identity. The fast sine of MSVC fails for huge angles, so
// this function uses precise math as well.
[[nodiscard]] inline quat axis_angle(const vec3& axis, float angle) noexcept {
    const float half = detail::opaque(0.5f * angle);
    const vec3 n = normalize(axis);
    if (!detail::is_finite(half) || detail::opaque(dot(n, n)) == 0.0f) {
        return quat::identity();
    }
    const float s = std::sin(half);
    return quat(n.x * s, n.y * s, n.z * s, std::cos(half));
}

// The rotation of a matrix from to_mat4 or trs, with w >= 0. The function removes
// any positive scale and ignores the translation. A mirrored or flattened matrix
// has no rotation and gives the identity.
[[nodiscard]] inline quat to_quat(const mat4& m) noexcept {
    double a[3][3];
    for (std::size_t c = 0; c < 3; ++c) {
        double sum = 0.0;
        for (std::size_t r = 0; r < 3; ++r) {
            const float entry = detail::opaque(m[c][r]);
            if (!detail::is_finite(entry)) {
                assert(false && "gmv::to_quat requires finite entries");
                return quat::identity();
            }
            a[c][r] = double(entry);
            sum += a[c][r] * a[c][r];
        }
        const double length = sum > 0.0 ? std::sqrt(sum) : 1.0;
        for (double& entry : a[c]) {
            entry /= length;
        }
    }
    const double volume = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) +
                          a[0][1] * (a[1][2] * a[2][0] - a[1][0] * a[2][2]) +
                          a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    if (volume <= static_cast<double>(kEpsilon)) {
        assert(false && "gmv::to_quat requires a rotation without a mirrored or flat axis");
        return quat::identity();
    }

    // 4 * q * (x, y, z or w), for the largest of the four components. Its square
    // is at least 1/4, so no digits cancel.
    const double xy = a[0][1] + a[1][0], xz = a[0][2] + a[2][0], yz = a[1][2] + a[2][1];
    const double wx = a[1][2] - a[2][1], wy = a[2][0] - a[0][2], wz = a[0][1] - a[1][0];
    const double xx = 1.0 + a[0][0] - a[1][1] - a[2][2];
    const double yy = 1.0 - a[0][0] + a[1][1] - a[2][2];
    const double zz = 1.0 - a[0][0] - a[1][1] + a[2][2];
    const double ww = 1.0 + a[0][0] + a[1][1] + a[2][2];
    double x = wx, y = wy, z = wz, w = ww;
    if (xx > ww && xx >= yy && xx >= zz) {
        x = xx, y = xy, z = xz, w = wx;
    } else if (yy > ww && yy >= zz) {
        x = xy, y = yy, z = yz, w = wy;
    } else if (zz > ww) {
        x = xz, y = yz, z = zz, w = wz;
    }
    const double length = std::sqrt(x * x + y * y + z * z + w * w);
    const double scale = w < 0.0 ? -1.0 / length : 1.0 / length;
    return quat(static_cast<float>(x * scale), static_cast<float>(y * scale),
                static_cast<float>(z * scale), static_cast<float>(w * scale));
}

GMV_DETAIL_MATH_POP

[[nodiscard]] inline mat4 trs(const vec3& t, const quat& q, const vec3& s) noexcept {
    mat4 r = to_mat4(q);
    r[0].store(r[0].load() * f32x4(s.x));
    r[1].store(r[1].load() * f32x4(s.y));
    r[2].store(r[2].load() * f32x4(s.z));
    r[3] = vec4(t.x, t.y, t.z, 1.0f);
    return r;
}

GMV_DETAIL_PRECISE_PUSH

// -----------------------------------------------------------------------------
// View Matrix: look_at (RH, Y-Up)
// Edge-case guards: returns identity if eye == target; falls back up axis to
// +Z if forward is collinear with up.
// -----------------------------------------------------------------------------
[[nodiscard]] inline mat4 look_at(const vec3& eye, const vec3& target, const vec3& up) noexcept {
    const f32x4 from = GMV_DETAIL_OPAQUE(f32x4(eye.x, eye.y, eye.z, 0.0f));
    const f32x4 to = GMV_DETAIL_OPAQUE(f32x4(target.x, target.y, target.z, 0.0f));
#if GMV_DETAIL_SIMD || GMV_DETAIL_BARRIERS
    f32x4 direction = to - from;
#else
    f32x4 direction(target.x - eye.x, target.y - eye.y, target.z - eye.z, 0.0f);
#endif
    if (!detail::all_finite(direction)) {
        // A finite separation may exceed float range. Halve both endpoints
        // before subtraction to preserve its direction without overflowing.
        direction = detail::scaled(to, 0.5f) - detail::scaled(from, 0.5f);
    }
    direction = detail::normalized(direction, f32x4(0.0f));
    const vec3 f(direction.get(0), direction.get(1), direction.get(2));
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
    const double limit = double(detail::kFloatMax);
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

[[nodiscard]] GMV_DETAIL_FORCE_INLINE bool fits_float(double v) noexcept {
    return std::fabs(v) <= double(kFloatMax) &&
           (v == 0.0 || opaque(static_cast<float>(v)) != 0.0f);
}

[[nodiscard]] inline mat4 perspective(float fov, float aspect, float z_near, float z_far,
                                      bool reverse, bool infinite) noexcept {
    if (!is_finite(fov) || !is_finite(aspect) || !is_finite(z_near) || !is_finite(z_far) ||
        !(fov > 0.0f && fov < kPi && aspect > kEpsilon && z_near > 0.0f && (infinite || z_far > z_near))) {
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
    if (!is_finite(left) || !is_finite(right) || !is_finite(bottom) ||
        !is_finite(top) || !is_finite(z_near) || !is_finite(z_far)) {
        return invalid_projection();
    }
    const double width = double(right) - double(left);
    const double height = double(top) - double(bottom);
    const double depth = double(z_far) - double(z_near);
    if (width == 0.0 || height == 0.0 || depth <= 0.0) {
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

GMV_DETAIL_MATH_POP

GMV_DETAIL_END_FUNCTIONS

}  // namespace gmv

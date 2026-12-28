// gmv/gmv_ops.h
// gmVulkan (gmv) Core Vector, Quaternion & Matrix Operations
// Standard: C++17 | Target: Vulkan 1.1+ | SIMD: xsimd (Locked 128-bit 4-lane)
//
// Edge-Case Guarantees (SPEC_EDGE_CASES.md):
// - normalize(v): returns zero vector if length_sq <= 1e-12f (no NaN/Inf).
// - slerp(a, b, t): negates b if dot < 0 (shortest arc); falls back to nlerp
//   when abs(dot) > 0.9995f to prevent sin(theta) -> 0 division blowup.
// - inverse(m): returns mat4::identity() if det cannot be told apart from zero in
//   double precision. No fixed cutoff applies, so tiny scales are valid.
// - inverse(m, min_determinant): also returns it if abs(det) <= min_determinant.

#pragma once

#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>

#include "detail/fast_math.h"
#include "gmv_types.h"

namespace gmv {

GMV_DETAIL_BEGIN_FUNCTIONS

// Functions that check for NaN or infinity pass their inputs through opaque().
// Fast math would otherwise evaluate a constant input at compile time.
namespace detail {

GMV_DETAIL_PRECISE_PUSH

// Fast math could move the factor behind a product that overflows.
[[nodiscard]] inline f32x4 scaled(const f32x4& v, float factor) noexcept {
    return opaque(v * f32x4(factor));
}

// Fast math could turn this back into va + (vb - va) * t.
[[nodiscard]] inline f32x4 weighted(const f32x4& va, const f32x4& vb, float t) noexcept {
    return va * opaque(f32x4(1.0f - t)) + vb * opaque(f32x4(t));
}

GMV_DETAIL_MATH_POP

// The squared length overflows only if a component reaches 2^63. One exact
// power-of-two scale then brings every finite input back into range. NaN and
// infinity stay nonfinite and select the fallback. MSVC would call this function
// from look_at in a file with fast math, which takes 1.7 times as long.
[[nodiscard]] GMV_DETAIL_SIMD_INLINE f32x4 normalized(f32x4 v, const f32x4& fallback) noexcept {
    v = GMV_DETAIL_OPAQUE(v);
    float len_sq = reduce_add(v * v);
    if (!is_finite_above(len_sq, kEpsilonSq)) {
        if (is_finite(len_sq)) {
            return fallback;
        }
        v = scaled(v, 0x1p-66f);
        len_sq = reduce_add(v * v);
        if (!is_finite_above(len_sq, kEpsilonSq)) {
            return fallback;
        }
    }
    return v * f32x4(1.0f / square_root(len_sq));
}

}  // namespace detail

// -----------------------------------------------------------------------------
// vec4 Tier A (4-wide xsimd) Operations
// -----------------------------------------------------------------------------
[[nodiscard]] inline vec4 operator+(const vec4& a, const vec4& b) noexcept {
    return vec4::from_batch(a.load() + b.load());
}

[[nodiscard]] inline vec4 operator-(const vec4& a, const vec4& b) noexcept {
    return vec4::from_batch(a.load() - b.load());
}

[[nodiscard]] inline vec4 operator*(const vec4& v, float s) noexcept {
    return vec4::from_batch(v.load() * f32x4(s));
}

[[nodiscard]] inline vec4 operator*(float s, const vec4& v) noexcept {
    return v * s;
}

[[nodiscard]] inline vec4 operator-(const vec4& v) noexcept {
    return vec4::from_batch(-v.load());
}

[[nodiscard]] inline float dot(const vec4& a, const vec4& b) noexcept {
    return detail::reduce_add(a.load() * b.load());
}

[[nodiscard]] inline float length_sq(const vec4& v) noexcept {
    return dot(v, v);
}

[[nodiscard]] inline float length(const vec4& v) noexcept {
    return detail::square_root(length_sq(v));
}

[[nodiscard]] inline vec4 normalize(const vec4& v) noexcept {
    return vec4::from_batch(detail::normalized(v.load(), f32x4(0.0f)));
}

[[nodiscard]] inline vec4 lerp(const vec4& a, const vec4& b, float t) noexcept {
    if (t == 0.0f) {
        return a;
    }
    if (t == 1.0f) {
        return b;
    }
    const f32x4 va = GMV_DETAIL_OPAQUE(a.load());
    const f32x4 vb = GMV_DETAIL_OPAQUE(b.load());
    const f32x4 delta = vb - va;
    // Opposite finite endpoints can overflow the difference even at the midpoint.
    if (!detail::all_finite(delta)) {
        return vec4::from_batch(detail::weighted(va, vb, t));
    }
    return vec4::from_batch(detail::fma(delta, f32x4(t), va));
}

// -----------------------------------------------------------------------------
// quat Operations (Scalar-Last: x, y, z, w)
// -----------------------------------------------------------------------------
[[nodiscard]] inline float dot(const quat& a, const quat& b) noexcept {
    return detail::reduce_add(a.load() * b.load());
}

[[nodiscard]] inline quat normalize(const quat& q) noexcept {
    return quat::from_batch(detail::normalized(q.load(), quat::identity().load()));
}

[[nodiscard]] inline quat conjugate(const quat& q) noexcept {
    return quat(-q.x, -q.y, -q.z, q.w);
}

// Hamilton product. The right operand rotates first, as in mul(mat4, mat4).
// The grouping keeps the vector part of mul(conjugate(q), q) exactly zero.
[[nodiscard]] inline quat mul(const quat& a, const quat& b) noexcept {
    using detail::pick;
    const f32x4 va = a.load();
    const f32x4 vb = b.load();
    // The last lane holds -w. All four lanes then add and subtract alike.
    const f32x4 sum =
        (pick<3, 3, 3, 1>(va) * pick<0, 1, 2, 1>(vb) + pick<0, 1, 2, 2>(va) * pick<3, 3, 3, 2>(vb)) +
        (pick<1, 2, 0, 0>(va) * pick<2, 0, 1, 0>(vb) - pick<2, 0, 1, 3>(va) * pick<1, 2, 0, 3>(vb));
    return quat::from_batch(sum * f32x4(1.0f, 1.0f, 1.0f, -1.0f));
}

[[nodiscard]] inline quat nlerp(const quat& a, const quat& b, float t) noexcept {
    t = detail::opaque(t);
    const f32x4 va = GMV_DETAIL_OPAQUE(a.load());
    f32x4 vb = GMV_DETAIL_OPAQUE(b.load());
    if (detail::reduce_add(va * vb) < 0.0f) {
        vb = -vb;
    }
    const f32x4 blended = detail::fma(vb - va, f32x4(t), va);
    return quat::from_batch(detail::normalized(blended, f32x4(0.0f, 0.0f, 0.0f, 1.0f)));
}

// Shortest-arc spherical linear interpolation with nlerp fallback.
[[nodiscard]] inline quat slerp(const quat& a, const quat& b, float t) noexcept {
    const f32x4 va = GMV_DETAIL_OPAQUE(a.load());
    f32x4 vb = GMV_DETAIL_OPAQUE(b.load());
    float cos_theta = detail::reduce_add(va * vb);

    if (!detail::is_finite(cos_theta) || !detail::is_finite(t)) {
        return quat::identity();
    }

    // Enforce shortest path
    if (cos_theta < 0.0f) {
        vb = -vb;
        cos_theta = -cos_theta;
    }

    // The linear branch also handles rounding slightly above one.
    if (cos_theta > 0.9995f) {
        const f32x4 blended = detail::fma(vb - va, f32x4(t), va);
        return quat::from_batch(detail::normalized(blended, f32x4(0.0f, 0.0f, 0.0f, 1.0f)));
    }

    const float theta = std::acos(cos_theta);
    const float angle0 = (1.0f - t) * theta;
    const float angle1 = t * theta;
    // A weight near the end of the float range overflows, and sin(infinity) is NaN.
    if (!detail::is_finite(angle0) || !detail::is_finite(angle1)) {
        return quat::identity();
    }
    const float inv_sin = 1.0f / std::sin(theta);
    const float w0 = std::sin(angle0) * inv_sin;
    const float w1 = std::sin(angle1) * inv_sin;

    return quat::from_batch(detail::fma(vb, f32x4(w1), va * f32x4(w0)));
}

// -----------------------------------------------------------------------------
// mat4 Transpose & Safe Inverse (Column-Major)
// -----------------------------------------------------------------------------
[[nodiscard]] inline mat4 transpose(const mat4& m) noexcept {
    return mat4(
        vec4(m[0][0], m[1][0], m[2][0], m[3][0]),
        vec4(m[0][1], m[1][1], m[2][1], m[3][1]),
        vec4(m[0][2], m[1][2], m[2][2], m[3][2]),
        vec4(m[0][3], m[1][3], m[2][3], m[3][3])
    );
}

GMV_DETAIL_PRECISE_PUSH

// Adjugate over determinant, in double. The product of two floats is exact in
// double, so each 2x2 minor carries one rounding and the determinant at most
// eight, measured against the summed magnitudes of its six terms. That bound
// scales with the matrix. It catches every exactly singular input and leaves tiny
// matrices and very different axis scales alone. A product of four floats cannot
// leave the range of double.
//
// min_determinant adds a lower limit in the units of the caller. Zero or a
// negative value adds none.
[[nodiscard]] inline mat4 inverse(const mat4& m, float min_determinant) noexcept {
    if (!detail::is_finite(min_determinant)) {
        assert(false && "gmv::inverse requires a finite limit");
        return mat4::identity();
    }
    double a[4][4];
    for (std::size_t c = 0; c < 4; ++c) {
        for (std::size_t r = 0; r < 4; ++r) {
            a[c][r] = static_cast<double>(m[c][r]);
            if (!detail::is_finite(m[c][r])) {
                assert(false && "gmv::inverse requires finite entries");
                return mat4::identity();
            }
        }
    }

    // Minors of columns 0-1 (s) and 2-3 (t) for row pairs 01, 02, 03, 12, 13, 23.
    const auto det2 = [&a](std::size_t c, std::size_t i, std::size_t j) {
        return a[c][i] * a[c + 1][j] - a[c + 1][i] * a[c][j];
    };
    const double s[6] = {det2(0, 0, 1), det2(0, 0, 2), det2(0, 0, 3),
                         det2(0, 1, 2), det2(0, 1, 3), det2(0, 2, 3)};
    const double t[6] = {det2(2, 0, 1), det2(2, 0, 2), det2(2, 0, 3),
                         det2(2, 1, 2), det2(2, 1, 3), det2(2, 2, 3)};

    const double terms[6] = {s[0] * t[5], -s[1] * t[4], s[2] * t[3],
                             s[3] * t[2], -s[4] * t[1], s[5] * t[0]};
    double det = 0.0;
    double magnitude = 0.0;
    for (const double term : terms) {
        det += term;
        magnitude += std::fabs(term);
    }
    constexpr double rounding = 8.0 * std::numeric_limits<double>::epsilon();
    if (std::fabs(det) <= rounding * magnitude || std::fabs(det) <= static_cast<double>(min_determinant)) {
        assert(false && "gmv::inverse requires a nonsingular matrix");
        return mat4::identity();
    }

    const double adjugate[4][4] = {
        { a[1][1] * t[5] - a[1][2] * t[4] + a[1][3] * t[3],
         -a[0][1] * t[5] + a[0][2] * t[4] - a[0][3] * t[3],
          a[3][1] * s[5] - a[3][2] * s[4] + a[3][3] * s[3],
         -a[2][1] * s[5] + a[2][2] * s[4] - a[2][3] * s[3]},
        {-a[1][0] * t[5] + a[1][2] * t[2] - a[1][3] * t[1],
          a[0][0] * t[5] - a[0][2] * t[2] + a[0][3] * t[1],
         -a[3][0] * s[5] + a[3][2] * s[2] - a[3][3] * s[1],
          a[2][0] * s[5] - a[2][2] * s[2] + a[2][3] * s[1]},
        { a[1][0] * t[4] - a[1][1] * t[2] + a[1][3] * t[0],
         -a[0][0] * t[4] + a[0][1] * t[2] - a[0][3] * t[0],
          a[3][0] * s[4] - a[3][1] * s[2] + a[3][3] * s[0],
         -a[2][0] * s[4] + a[2][1] * s[2] - a[2][3] * s[0]},
        {-a[1][0] * t[3] + a[1][1] * t[1] - a[1][2] * t[0],
          a[0][0] * t[3] - a[0][1] * t[1] + a[0][2] * t[0],
         -a[3][0] * s[3] + a[3][1] * s[1] - a[3][2] * s[0],
          a[2][0] * s[3] - a[2][1] * s[1] + a[2][2] * s[0]}};

    // Adding zero drops the sign of a negative zero, so an affine input keeps an
    // exact (0, 0, 0, 1) row.
    const double zero = detail::opaque(0.0);
    mat4 result;
    for (std::size_t c = 0; c < 4; ++c) {
        for (std::size_t r = 0; r < 4; ++r) {
            const double entry = adjugate[c][r] / det + zero;
            if (!(std::fabs(entry) <= static_cast<double>(detail::kFloatMax))) {
                assert(false && "gmv::inverse result outside float range");
                return mat4::identity();
            }
            result[c][r] = static_cast<float>(entry);
        }
    }
    return result;
}

[[nodiscard]] inline mat4 inverse(const mat4& m) noexcept {
    return inverse(m, 0.0f);
}

GMV_DETAIL_MATH_POP

GMV_DETAIL_END_FUNCTIONS

}  // namespace gmv

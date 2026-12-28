// gmv/gmv_ops.h
// gmVulkan (gmv) Core Vector, Quaternion & Matrix Operations
// Standard: C++17 | Target: Vulkan 1.1+ | SIMD: xsimd (Locked 128-bit 4-lane)
//
// Edge-Case Guarantees (SPEC_EDGE_CASES.md):
// - normalize(v): returns zero vector if length_sq <= 1e-12f (no NaN/Inf).
// - slerp(a, b, t): negates b if dot < 0 (shortest arc); falls back to nlerp
//   when abs(dot) > 0.9995f to prevent sin(theta) -> 0 division blowup.
// - inverse(m): returns mat4::identity() if abs(det) <= 1e-12f.

#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>

#include "gmv_types.h"

namespace gmv {

namespace detail {

// Scale the overflow path before squaring. Keep the normal path four-wide.
[[nodiscard]] inline f32x4 normalized(f32x4 v, const f32x4& fallback) noexcept {
    float len_sq = detail::reduce_add(v * v);
    if (!std::isfinite(len_sq)) {
        float largest = 0.0f;
        for (std::size_t i = 0; i < f32x4::size; ++i) {
            const float lane = v.get(i);
            if (!std::isfinite(lane)) {
                return fallback;
            }
            largest = (std::max)(largest, std::fabs(lane));
        }
        v = v / f32x4(largest);
        len_sq = detail::reduce_add(v * v);
    }
    if (len_sq <= kEpsilonSq) {
        return fallback;
    }
    return v * f32x4(1.0f / std::sqrt(len_sq));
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
    return std::sqrt(length_sq(v));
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
    const f32x4 va = a.load();
    const f32x4 vb = b.load();
    const f32x4 delta = vb - va;
    // Opposite finite endpoints can overflow the difference even at the midpoint.
#if GMV_DETAIL_SIMD
    if (!xsimd::all(xsimd::isfinite(delta))) {
#else
    if (!std::isfinite(delta.get(0)) || !std::isfinite(delta.get(1)) ||
        !std::isfinite(delta.get(2)) || !std::isfinite(delta.get(3))) {
#endif
        return vec4::from_batch(va * f32x4(1.0f - t) + vb * f32x4(t));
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

[[nodiscard]] inline quat nlerp(const quat& a, const quat& b, float t) noexcept {
    const f32x4 va = a.load();
    f32x4 vb = b.load();
    if (detail::reduce_add(va * vb) < 0.0f) {
        vb = -vb;
    }
    const f32x4 blended = detail::fma(vb - va, f32x4(t), va);
    return normalize(quat::from_batch(blended));
}

// Shortest-arc spherical linear interpolation with nlerp fallback.
[[nodiscard]] inline quat slerp(const quat& a, const quat& b, float t) noexcept {
    const f32x4 va = a.load();
    f32x4 vb = b.load();
    float cos_theta = detail::reduce_add(va * vb);

    if (!std::isfinite(cos_theta) || !std::isfinite(t)) {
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
        return normalize(quat::from_batch(blended));
    }

    const float theta = std::acos(cos_theta);
    const float sin_theta = std::sin(theta);
    const float inv_sin = 1.0f / sin_theta;

    const float w0 = std::sin((1.0f - t) * theta) * inv_sin;
    const float w1 = std::sin(t * theta) * inv_sin;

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

// Partial pivoting in double avoids overflow in float cofactors and preserves
// the determinant threshold for matrices with very different axis scales.
[[nodiscard]] inline mat4 inverse(const mat4& m) noexcept {
    double rows[4][8]{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            rows[r][c] = m[c][r];
            if (!std::isfinite(rows[r][c])) {
                assert(false && "gmv::inverse requires finite entries");
                return mat4::identity();
            }
        }
        rows[r][r + 4] = 1.0;
    }

    double det = 1.0;
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r) {
            if (std::fabs(rows[r][c]) > std::fabs(rows[pivot][c])) {
                pivot = r;
            }
        }
        if (rows[pivot][c] == 0.0) {
            assert(false && "gmv::inverse requires a nonsingular matrix");
            return mat4::identity();
        }
        if (pivot != c) {
            std::swap(rows[pivot], rows[c]);
            det = -det;
        }
        const double diagonal = rows[c][c];
        det *= diagonal;
        // Cross-multiply before dividing the remaining coefficients. This
        // preserves cancellation for duplicate rows and columns when the
        // elimination factor would round before multiplication.
        for (int r = 0; r < 4; ++r) {
            if (r == c || rows[r][c] == 0.0) {
                continue;
            }
            const double entry = rows[r][c];
            const double factor = entry / diagonal;
            rows[r][c] = 0.0;
            for (int j = c + 1; j < 4; ++j) {
                rows[r][j] = (rows[r][j] * diagonal - entry * rows[c][j]) / diagonal;
            }
            for (int j = 4; j < 8; ++j) {
                rows[r][j] -= factor * rows[c][j];
            }
        }
        for (int j = c; j < 8; ++j) {
            rows[c][j] /= diagonal;
        }
    }
    if (std::fabs(det) <= kEpsilonSq) {
        assert(false && "gmv::inverse determinant below threshold");
        return mat4::identity();
    }

    mat4 result;
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            const double entry = rows[r][c + 4];
            if (!(std::fabs(entry) <= (std::numeric_limits<float>::max)())) {
                assert(false && "gmv::inverse result outside float range");
                return mat4::identity();
            }
            result[c][r] = static_cast<float>(entry);
        }
    }
    return result;
}

}  // namespace gmv

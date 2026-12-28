// gmv/gmv_types.h
//  gmVulkan (gmv) Core Types & ABI Parity Contract
// Standard: C++17 | Target: Vulkan 1.1+ | SIMD: xsimd (Locked 128-bit 4-lane)
//
// Canonical Contract:
// - Right-Handed Y-Up (+X right, +Y up, -Z forward)
// - Clip-Space Depth: [0, 1] native (explicit _zo / _rz / _rz_inf)
// - Matrix Storage: Column-major (m[col][row]), matching SPIR-V/Slang/WGSL
// - Quaternions: Scalar-last (x, y, z, w) matching glTF 2.0 & Jolt Physics
// - Rule: NEVER place gmv::vec3 inside UBO/SSBO structs; use gmv::vec4.

#pragma once

#include <cassert>
#include <cstddef>
#include <limits>
#include <cstdint>
#include <type_traits>

#include "detail/backend.h"

namespace gmv {

// -----------------------------------------------------------------------------
// Tier A SIMD Batch Type (Strictly 128-bit, 4 floats)
// Guarantees identical ABI across SSE4.2, AVX2, AVX-512, and ARM64 NEON.
// -----------------------------------------------------------------------------

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(f32x4::size == 4, "gmv Tier A requires exactly 4 float lanes.");

// -----------------------------------------------------------------------------
// Mathematical Constants (C++17 inline constexpr)
// -----------------------------------------------------------------------------
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;
inline constexpr float kHalfPi = 1.57079632679489661923f;
inline constexpr float kDegToRad = kPi / 180.0f;
inline constexpr float kRadToDeg = 180.0f / kPi;
inline constexpr float kEpsilon = 1e-6f;
inline constexpr float kEpsilonSq = 1e-12f;

[[nodiscard]] inline constexpr float radians(float degrees) noexcept {
    return degrees * kDegToRad;
}

[[nodiscard]] inline constexpr float degrees(float rads) noexcept {
    return rads * kRadToDeg;
}

// -----------------------------------------------------------------------------
// C++17 GPU Buffer Alignment Trait
// Use static_assert(gmv::is_gpu_aligned_v<MyUBO>); on all UBO/SSBO structs.
// -----------------------------------------------------------------------------
template <typename T>
inline constexpr bool is_gpu_aligned_v =
    (alignof(T) >= 16) &&
    std::is_trivially_copyable_v<T> &&
    std::is_standard_layout_v<T>;

// -----------------------------------------------------------------------------
// vec2 (8 bytes, alignas(8)) — UVs, 2D ground/UI coords, UBO/SSBO safe
// -----------------------------------------------------------------------------
struct alignas(8) vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr vec2() noexcept = default;
    constexpr vec2(float x_, float y_) noexcept : x(x_), y(y_) {}
    explicit constexpr vec2(float s) noexcept : x(s), y(s) {}

    [[nodiscard]] constexpr float& operator[](std::size_t i) noexcept {
        assert(i < 2);
        return i == 0 ? x : y;
    }
    [[nodiscard]] constexpr const float& operator[](std::size_t i) const noexcept {
        assert(i < 2);
        return i == 0 ? x : y;
    }
};

// -----------------------------------------------------------------------------
// vec3 (12 bytes, alignas(4)) — VBO vertex streams & CPU-only positions ONLY
// BANNED inside Vulkan UBO/SSBO structs due to std140/std430 padding rules.
// -----------------------------------------------------------------------------
struct alignas(4) vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr vec3() noexcept = default;
    GMV_DETAIL_FORCE_INLINE constexpr vec3(float x_, float y_, float z_) noexcept : x(x_), y(y_), z(z_) {}
    GMV_DETAIL_FORCE_INLINE explicit constexpr vec3(float s) noexcept : x(s), y(s), z(s) {}

    [[nodiscard]] constexpr float& operator[](std::size_t i) noexcept {
        assert(i < 3);
        return i == 0 ? x : i == 1 ? y : z;
    }
    [[nodiscard]] constexpr const float& operator[](std::size_t i) const noexcept {
        assert(i < 3);
        return i == 0 ? x : i == 1 ? y : z;
    }
};

// -----------------------------------------------------------------------------
// vec4 (16 bytes, alignas(16)) — Shader-facing UBO/SSBO vector & color
// -----------------------------------------------------------------------------
struct alignas(16) vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    constexpr vec4() noexcept = default;
    GMV_DETAIL_FORCE_INLINE constexpr vec4(float x_, float y_, float z_, float w_) noexcept
        : x(x_), y(y_), z(z_), w(w_) {}
    GMV_DETAIL_FORCE_INLINE constexpr vec4(const vec3& v, float w_) noexcept
        : x(v.x), y(v.y), z(v.z), w(w_) {}
    GMV_DETAIL_FORCE_INLINE explicit constexpr vec4(float s) noexcept : x(s), y(s), z(s), w(s) {}

    [[nodiscard]] constexpr float& operator[](std::size_t i) noexcept {
        assert(i < 4);
        return i < 2 ? (i == 0 ? x : y) : (i == 2 ? z : w);
    }
    [[nodiscard]] constexpr const float& operator[](std::size_t i) const noexcept {
        assert(i < 4);
        return i < 2 ? (i == 0 ? x : y) : (i == 2 ? z : w);
    }

    [[nodiscard]] inline f32x4 load() const noexcept {
        return f32x4(x, y, z, w);
    }
    inline void store(const f32x4& v) noexcept {
        *this = from_batch(v);
    }
    [[nodiscard]] static inline vec4 from_batch(const f32x4& v) noexcept {
        alignas(16) float lanes[4];
        v.store_aligned(lanes);
        return vec4(lanes[0], lanes[1], lanes[2], lanes[3]);
    }
};

// -----------------------------------------------------------------------------
// quat (16 bytes, alignas(16)) — Scalar-last (x, y, z, w) rotation
// -----------------------------------------------------------------------------
struct alignas(16) quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr quat() noexcept = default;
    GMV_DETAIL_FORCE_INLINE constexpr quat(float x_, float y_, float z_, float w_) noexcept
        : x(x_), y(y_), z(z_), w(w_) {}

    [[nodiscard]] GMV_DETAIL_FORCE_INLINE static constexpr quat identity() noexcept {
        return quat(0.0f, 0.0f, 0.0f, 1.0f);
    }

    [[nodiscard]] inline f32x4 load() const noexcept {
        return f32x4(x, y, z, w);
    }
    [[nodiscard]] static inline quat from_batch(const f32x4& v) noexcept {
        alignas(16) float lanes[4];
        v.store_aligned(lanes);
        return quat(lanes[0], lanes[1], lanes[2], lanes[3]);
    }
};

// -----------------------------------------------------------------------------
// mat4 (64 bytes, alignas(16)) — Column-major (cols[col][row])
// Exact 1:1 binary match with SPIR-V, Slang, and WGSL mat4.
// -----------------------------------------------------------------------------
struct alignas(16) mat4 {
    vec4 cols[4]{};

    constexpr mat4() noexcept = default;
    GMV_DETAIL_FORCE_INLINE constexpr mat4(const vec4& c0, const vec4& c1, const vec4& c2, const vec4& c3) noexcept
        : cols{c0, c1, c2, c3} {}

    [[nodiscard]] static constexpr mat4 zero() noexcept {
        return mat4(vec4(0.0f), vec4(0.0f), vec4(0.0f), vec4(0.0f));
    }

    [[nodiscard]] GMV_DETAIL_FORCE_INLINE static constexpr mat4 identity() noexcept {
        return mat4(
            vec4(1.0f, 0.0f, 0.0f, 0.0f),
            vec4(0.0f, 1.0f, 0.0f, 0.0f),
            vec4(0.0f, 0.0f, 1.0f, 0.0f),
            vec4(0.0f, 0.0f, 0.0f, 1.0f)
        );
    }

    [[nodiscard]] constexpr vec4& operator[](std::size_t col) noexcept {
        assert(col < 4);
        return cols[col];
    }
    [[nodiscard]] constexpr const vec4& operator[](std::size_t col) const noexcept {
        assert(col < 4);
        return cols[col];
    }
};

// -----------------------------------------------------------------------------
// First component only. Use the object representation for byte uploads.
// -----------------------------------------------------------------------------
[[nodiscard]] inline const float* value_ptr(const vec2& v) noexcept { return &v.x; }
[[nodiscard]] inline float*       value_ptr(vec2& v) noexcept       { return &v.x; }
[[nodiscard]] inline const float* value_ptr(const vec3& v) noexcept { return &v.x; }
[[nodiscard]] inline float*       value_ptr(vec3& v) noexcept       { return &v.x; }
[[nodiscard]] inline const float* value_ptr(const vec4& v) noexcept { return &v.x; }
[[nodiscard]] inline float*       value_ptr(vec4& v) noexcept       { return &v.x; }
[[nodiscard]] inline const float* value_ptr(const quat& q) noexcept { return &q.x; }
[[nodiscard]] inline float*       value_ptr(quat& q) noexcept       { return &q.x; }
[[nodiscard]] inline const float* value_ptr(const mat4& m) noexcept { return &m.cols[0].x; }
[[nodiscard]] inline float*       value_ptr(mat4& m) noexcept       { return &m.cols[0].x; }

// -----------------------------------------------------------------------------
// Compile-Time ABI & GPU Parity Verification Gate
// -----------------------------------------------------------------------------
static_assert(offsetof(vec2, y) == 4);
static_assert(offsetof(vec3, y) == 4 && offsetof(vec3, z) == 8);
static_assert(offsetof(vec4, y) == 4 && offsetof(vec4, z) == 8 && offsetof(vec4, w) == 12);
static_assert(offsetof(quat, y) == 4 && offsetof(quat, z) == 8 && offsetof(quat, w) == 12);
static_assert(offsetof(mat4, cols) == 0);

static_assert(sizeof(vec2) == 8 && alignof(vec2) == 8, "vec2 ABI mismatch");
static_assert(std::is_trivially_copyable_v<vec2> && std::is_standard_layout_v<vec2>);

static_assert(sizeof(vec3) == 12 && alignof(vec3) == 4, "vec3 ABI mismatch");
static_assert(std::is_trivially_copyable_v<vec3> && std::is_standard_layout_v<vec3>);

static_assert(sizeof(vec4) == 16 && alignof(vec4) == 16, "vec4 ABI mismatch");
static_assert(is_gpu_aligned_v<vec4>, "vec4 must satisfy GPU alignment");

static_assert(sizeof(quat) == 16 && alignof(quat) == 16, "quat ABI mismatch");
static_assert(is_gpu_aligned_v<quat>, "quat must satisfy GPU alignment");

static_assert(sizeof(mat4) == 64 && alignof(mat4) == 16, "mat4 ABI mismatch");
static_assert(is_gpu_aligned_v<mat4>, "mat4 must satisfy GPU alignment");

}  // namespace gmv

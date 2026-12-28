#pragma once

#include <cstddef>

#if !defined(GMV_FORCE_SCALAR) && __has_include(<xsimd/xsimd.hpp>) && __has_include(<xsimd/config/xsimd_config.hpp>)
#include <xsimd/config/xsimd_config.hpp>
#if XSIMD_VERSION_MAJOR >= 14 && (XSIMD_WITH_SSE2 || XSIMD_WITH_NEON || XSIMD_WITH_NEON64 || XSIMD_WITH_WASM)
#include <xsimd/xsimd.hpp>
#define GMV_DETAIL_SIMD 1
#endif
#endif

#ifndef GMV_DETAIL_SIMD
#define GMV_DETAIL_SIMD 0
#endif

namespace gmv {

inline constexpr bool kUseSimd = GMV_DETAIL_SIMD != 0;

#if GMV_DETAIL_SIMD
using f32x4 = xsimd::make_sized_batch_t<float, 4>;

namespace detail {
using xsimd::fma;
#if XSIMD_WITH_SSE2 && !XSIMD_WITH_SSE3
// SSE2's horizontal sum groups XZ and YW. Match the scalar and SSE3
// grouping so a one-ULP difference cannot change a normalization decision.
[[nodiscard]] inline float reduce_add(const f32x4& a) noexcept {
    const __m128 pairs = _mm_add_ps(a, _mm_shuffle_ps(a, a, _MM_SHUFFLE(2, 3, 0, 1)));
    return _mm_cvtss_f32(_mm_add_ss(pairs, _mm_movehl_ps(pairs, pairs)));
}
#else
using xsimd::reduce_add;
#endif
}  // namespace detail
#else
// Keep the same four-component load/store interface without a SIMD dependency.
struct alignas(16) f32x4 {
    static constexpr std::size_t size = 4;
    float lanes[4];

    explicit constexpr f32x4(float v) noexcept : lanes{v, v, v, v} {}
    constexpr f32x4(float x, float y, float z, float w) noexcept : lanes{x, y, z, w} {}

    [[nodiscard]] constexpr float get(std::size_t i) const noexcept {
        return lanes[i];
    }

    void store_aligned(float* out) const noexcept {
        for (std::size_t i = 0; i < size; ++i) {
            out[i] = lanes[i];
        }
    }
};

[[nodiscard]] inline f32x4 operator+(f32x4 a, const f32x4& b) noexcept {
    for (std::size_t i = 0; i < a.size; ++i) {
        a.lanes[i] += b.lanes[i];
    }
    return a;
}

[[nodiscard]] inline f32x4 operator-(f32x4 a, const f32x4& b) noexcept {
    for (std::size_t i = 0; i < a.size; ++i) {
        a.lanes[i] -= b.lanes[i];
    }
    return a;
}

[[nodiscard]] inline f32x4 operator-(f32x4 a) noexcept {
    for (float& lane : a.lanes) {
        lane = -lane;
    }
    return a;
}

[[nodiscard]] inline f32x4 operator*(f32x4 a, const f32x4& b) noexcept {
    for (std::size_t i = 0; i < a.size; ++i) {
        a.lanes[i] *= b.lanes[i];
    }
    return a;
}

[[nodiscard]] inline f32x4 operator/(f32x4 a, const f32x4& b) noexcept {
    for (std::size_t i = 0; i < a.size; ++i) {
        a.lanes[i] /= b.lanes[i];
    }
    return a;
}

namespace detail {

[[nodiscard]] inline float reduce_add(const f32x4& a) noexcept {
    return (a.get(0) + a.get(1)) + (a.get(2) + a.get(3));
}

[[nodiscard]] inline f32x4 fma(const f32x4& a, const f32x4& b, const f32x4& c) noexcept {
    return a * b + c;
}

}  // namespace detail
#endif

}  // namespace gmv

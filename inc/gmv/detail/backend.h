#pragma once

#include <cstddef>

// Fast-math lets the compiler assume that NaN and infinity never occur. It then
// removes the guards that normalization, projections and culling depend on.
#if defined(__FAST_MATH__) || defined(_M_FP_FAST) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__)
#error "gmv requires precise floating point. Remove -ffast-math, -ffinite-math-only or /fp:fast."
#endif

// Visual Studio 2019 may fuse a multiply and an add under /fp:precise. Later
// versions do not. GCC and Clang need -ffp-contract=off.
#if defined(_MSC_VER) && _MSC_VER < 1930 && !defined(__clang__)
#pragma fp_contract(off)
#endif

#if !defined(GMV_FORCE_SCALAR) && __has_include(<xsimd/xsimd.hpp>) && __has_include(<xsimd/config/xsimd_config.hpp>)
#include <xsimd/config/xsimd_config.hpp>
// xsimd reports WebAssembly support even when the compiler has SIMD turned off.
#if XSIMD_VERSION_MAJOR >= 14 && (XSIMD_WITH_SSE2 || XSIMD_WITH_NEON || XSIMD_WITH_NEON64 || \
                                  (XSIMD_WITH_WASM && defined(__wasm_simd128__)))
// <windows.h> defines min and max as macros unless NOMINMAX is set, and xsimd
// needs both names.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include <xsimd/xsimd.hpp>
#pragma pop_macro("max")
#pragma pop_macro("min")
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
// xsimd groups XZ and YW in its SSE2 and WebAssembly horizontal sums. Match the
// scalar, SSE3 and NEON grouping, (X + Y) + (Z + W), so a one-ULP difference
// cannot change a normalization decision.
#if XSIMD_WITH_SSE2 && !XSIMD_WITH_SSE3
[[nodiscard]] inline float reduce_add(const f32x4& a) noexcept {
    const __m128 pairs = _mm_add_ps(a, _mm_shuffle_ps(a, a, _MM_SHUFFLE(2, 3, 0, 1)));
    return _mm_cvtss_f32(_mm_add_ss(pairs, _mm_movehl_ps(pairs, pairs)));
}
#elif XSIMD_WITH_WASM
[[nodiscard]] inline float reduce_add(const f32x4& a) noexcept {
    const v128_t pairs = wasm_f32x4_add(a, wasm_i32x4_shuffle(a, a, 1, 0, 3, 2));
    return wasm_f32x4_extract_lane(pairs, 0) + wasm_f32x4_extract_lane(pairs, 2);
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

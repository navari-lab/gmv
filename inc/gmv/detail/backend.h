#pragma once

#include <cstddef>
#include <cstdint>

// Fast math lets the compiler assume that NaN and infinity never occur, reorder
// sums and fuse multiply-adds. fast_math.h keeps the guards and the batch results.
// Clang and older GCC versions define no macro for options like
// -funsafe-math-optimizations. GMV_FAST_MATH reports them by hand.
#if defined(GMV_FAST_MATH) || defined(__FAST_MATH__) || defined(__ASSOCIATIVE_MATH__) || \
    defined(__RECIPROCAL_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__) || defined(_M_FP_FAST)
#define GMV_DETAIL_FAST_MATH 1
#else
#define GMV_DETAIL_FAST_MATH 0
#endif

// The linker keeps one copy of each inline function. Functions compiled with fast
// math get their own names, so files with precise math in the same program never
// call them. The types are the same in both.
#if GMV_DETAIL_FAST_MATH
#define GMV_DETAIL_BEGIN_FUNCTIONS inline namespace fast_math {
#define GMV_DETAIL_END_FUNCTIONS }
#else
#define GMV_DETAIL_BEGIN_FUNCTIONS
#define GMV_DETAIL_END_FUNCTIONS
#endif

// MSVC compiles the functions between PUSH and POP with precise math, or with fast
// math but without fused multiply-add. It calls precise functions instead of
// inlining them into fast code, so small functions stay outside.
#if GMV_DETAIL_FAST_MATH && defined(_MSC_VER) && !defined(__clang__)
#define GMV_DETAIL_PRECISE_PUSH __pragma(float_control(precise, on, push)) __pragma(fp_contract(off))
#define GMV_DETAIL_UNFUSED_PUSH __pragma(float_control(push)) __pragma(fp_contract(off))
#define GMV_DETAIL_MATH_POP __pragma(float_control(pop))
#else
#define GMV_DETAIL_PRECISE_PUSH
#define GMV_DETAIL_UNFUSED_PUSH
#define GMV_DETAIL_MATH_POP
#endif

// MSVC does not inline between fast and precise functions on its own, and GCC
// skips the lambdas of the culling loop at -O2.
#if defined(__GNUC__) || defined(__clang__)
#define GMV_DETAIL_FORCE_INLINE inline __attribute__((always_inline))
#define GMV_DETAIL_FORCE_INLINE_LAMBDA __attribute__((always_inline))
#elif defined(_MSC_VER)
#define GMV_DETAIL_FORCE_INLINE __forceinline
#define GMV_DETAIL_FORCE_INLINE_LAMBDA
#else
#define GMV_DETAIL_FORCE_INLINE inline
#define GMV_DETAIL_FORCE_INLINE_LAMBDA
#endif

// Visual Studio 2019 may fuse a multiply and an add under /fp:precise. Later
// versions do not. GCC and Clang need -ffp-contract=off.
#if defined(_MSC_VER) && _MSC_VER < 1930 && !defined(__clang__) && !GMV_DETAIL_FAST_MATH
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

// For normalization. Its SIMD code is short and gets faster when MSVC inlines it.
// The scalar code gets up to three times slower.
#if GMV_DETAIL_SIMD
#define GMV_DETAIL_SIMD_INLINE GMV_DETAIL_FORCE_INLINE
#else
#define GMV_DETAIL_SIMD_INLINE inline
#endif

namespace gmv {

inline constexpr bool kUseSimd = GMV_DETAIL_SIMD != 0;

#if GMV_DETAIL_SIMD
using f32x4 = xsimd::make_sized_batch_t<float, 4>;

GMV_DETAIL_BEGIN_FUNCTIONS
namespace detail {
using xsimd::fma;

// The lanes X, Y, Z and W of v, in this order.
template <std::uint32_t X, std::uint32_t Y, std::uint32_t Z, std::uint32_t W>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE f32x4 pick(const f32x4& v) noexcept {
    return xsimd::swizzle(v, xsimd::batch_constant<std::uint32_t, f32x4::arch_type, X, Y, Z, W>());
}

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
GMV_DETAIL_END_FUNCTIONS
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

GMV_DETAIL_BEGIN_FUNCTIONS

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

template <std::uint32_t X, std::uint32_t Y, std::uint32_t Z, std::uint32_t W>
[[nodiscard]] inline f32x4 pick(const f32x4& v) noexcept {
    return f32x4(v.get(X), v.get(Y), v.get(Z), v.get(W));
}

}  // namespace detail
GMV_DETAIL_END_FUNCTIONS
#endif

}  // namespace gmv

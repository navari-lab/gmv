#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include "backend.h"

// Keeps the checks for NaN and infinity and the bits of the batch kernels in a
// file with fast math. With precise math these tools add no code.
//
// GCC and Clang cannot look through an asm statement, not even an empty one. They
// then keep the operations before and after it apart. The constraint names the
// registers that already hold the value, so the statement costs no instruction.
// MSVC has no such statement and uses GMV_DETAIL_PRECISE_PUSH instead.
#if GMV_DETAIL_FAST_MATH && (defined(__GNUC__) || defined(__clang__))
#define GMV_DETAIL_BARRIERS 1
#if defined(__AVX512F__)
#define GMV_DETAIL_HIDE(v) asm("" : "+v"(v))
#elif defined(__SSE2__)
#define GMV_DETAIL_HIDE(v) asm("" : "+x"(v))
#elif defined(__aarch64__) || defined(__ARM_NEON)
#define GMV_DETAIL_HIDE(v) asm("" : "+w"(v))
#elif defined(__wasm_simd128__)
#define GMV_DETAIL_HIDE(v) asm("" : "+r"(v))
#else
#define GMV_DETAIL_HIDE(v) asm("" : "+m"(v))
#endif
#else
#define GMV_DETAIL_BARRIERS 0
#define GMV_DETAIL_HIDE(v) (void)0
#endif

namespace gmv {
GMV_DETAIL_BEGIN_FUNCTIONS
namespace detail {

// A constant, because MSVC would call the function from precise code in a file
// with fast math.
inline constexpr float kFloatMax = (std::numeric_limits<float>::max)();

// Returns v, but the compiler cannot tell where the result comes from.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE float opaque(float v) noexcept {
    GMV_DETAIL_HIDE(v);
    return v;
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE double opaque(double v) noexcept {
    GMV_DETAIL_HIDE(v);
    return v;
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE std::uint32_t opaque(std::uint32_t v) noexcept {
#if GMV_DETAIL_BARRIERS
    asm("" : "+r"(v));
#endif
    return v;
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE std::uint32_t float_bits(float v) noexcept {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// Fast math may drop a comparison that detects NaN or infinity. The tests below
// then compare the bits. Positive floats have the same order as their bits, and
// infinity, NaN and all negative floats follow as larger unsigned numbers. The
// bits must be opaque, not the float, because Clang 20 marks every float that a
// function takes or returns as finite and folds a test of its bits.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE bool is_finite(float v) noexcept {
#if GMV_DETAIL_FAST_MATH
    return (opaque(float_bits(v)) & 0x7f800000u) != 0x7f800000u;
#else
    // The linker could replace std::isfinite with a copy from a file with fast math.
    return std::fabs(v) <= kFloatMax;
#endif
}

// True for low < v < infinity. low must be positive.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE bool is_finite_above(float v, float low) noexcept {
#if GMV_DETAIL_FAST_MATH
    const std::uint32_t next = float_bits(low) + 1;
    return opaque(float_bits(v)) - next < 0x7f800000u - next;
#else
    return v > low && v <= kFloatMax;
#endif
}

// Fast math may estimate a square root or its reciprocal. The bits of an estimate
// depend on the CPU, and a normalized axis vector would not have a length of
// exactly one. Clang 10 and 14 even estimate std::sqrt on its own on x86.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE float square_root(float v) noexcept {
#if GMV_DETAIL_BARRIERS && defined(__clang__) && defined(__AVX__)
    asm("vsqrtss %0, %0, %0" : "+x"(v));
    return v;
#elif GMV_DETAIL_BARRIERS && defined(__clang__) && defined(__SSE2__)
    asm("sqrtss %0, %0" : "+x"(v));
    return v;
#else
    return opaque(std::sqrt(v));
#endif
}

// MSVC writes the lanes of the scalar f32x4 to memory for every call of opaque(),
// even for a reference, and waits for them when it loads the vector again.
#if GMV_DETAIL_SIMD || GMV_DETAIL_BARRIERS
#define GMV_DETAIL_OPAQUE(v) ::gmv::detail::opaque(v)
#else
#define GMV_DETAIL_OPAQUE(v) (v)
#endif

#if GMV_DETAIL_SIMD
template <typename T, typename Arch>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE auto register_of(const xsimd::batch<T, Arch>& v) noexcept {
    return static_cast<typename xsimd::batch<T, Arch>::register_type>(v);
}

#if XSIMD_WITH_SVE
// Clang accepts an SVE vector in an asm statement only without its fixed length.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE svfloat32_t register_of(const xsimd::batch<float>& v) noexcept {
    return v;
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE svint32_t register_of(const xsimd::batch<std::int32_t>& v) noexcept {
    return v;
}
#endif

template <typename T, typename Arch>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE xsimd::batch<T, Arch> opaque(const xsimd::batch<T, Arch>& v) noexcept {
    auto data = register_of(v);
    GMV_DETAIL_HIDE(data);
    return data;
}

template <typename Arch>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE xsimd::batch<std::int32_t, Arch> float_bits(const xsimd::batch<float, Arch>& v) noexcept {
#if XSIMD_WITH_SVE
    // Clang cannot resolve the overload that xsimd calls for SVE.
    if constexpr (std::is_same_v<Arch, xsimd::default_arch>) {
        return svreinterpret_s32_f32(v);
    } else
#endif
    {
        return xsimd::bitwise_cast<std::int32_t>(v);
    }
}

// MSVC does not optimize SIMD comparisons away, not even with fast math. The integer
// comparison would make its culling loops up to 1.8 times slower.
template <typename Arch>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE xsimd::batch_bool<float, Arch> is_finite(const xsimd::batch<float, Arch>& v) noexcept {
#if GMV_DETAIL_BARRIERS
    using bits = xsimd::batch<std::int32_t, Arch>;
    const bits magnitude = opaque(float_bits(v)) & bits(0x7fffffff);
    return xsimd::batch_bool_cast<float>(magnitude < bits(0x7f800000));
#else
    return xsimd::abs(v) <= xsimd::batch<float, Arch>(kFloatMax);
#endif
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE bool all_finite(const f32x4& v) noexcept {
    return xsimd::all(is_finite(v));
}
#else
#if GMV_DETAIL_BARRIERS
[[nodiscard]] GMV_DETAIL_FORCE_INLINE f32x4 opaque(const f32x4& v) noexcept {
    // One register for all lanes. GCC would otherwise write four floats to memory
    // and wait for them when it loads the vector again.
    typedef float register_type __attribute__((vector_size(16)));
    register_type data = {v.lanes[0], v.lanes[1], v.lanes[2], v.lanes[3]};
    GMV_DETAIL_HIDE(data);
    return f32x4(data[0], data[1], data[2], data[3]);
}
#else
// Nothing to hide from. Speed-critical code uses GMV_DETAIL_OPAQUE instead.
[[nodiscard]] GMV_DETAIL_FORCE_INLINE const f32x4& opaque(const f32x4& v) noexcept {
    return v;
}
#endif

[[nodiscard]] GMV_DETAIL_FORCE_INLINE bool all_finite(const f32x4& v) noexcept {
    return is_finite(v.get(0)) && is_finite(v.get(1)) && is_finite(v.get(2)) && is_finite(v.get(3));
}
#endif

#if GMV_DETAIL_SIMD && GMV_DETAIL_BARRIERS
// A float or a batch that rounds after every operation, in the written order. The
// batch kernels use it, so a lane and the remainder loop return the same bits.
template <typename T>
struct exact {
    T v;

    exact() noexcept = default;
    exact(const T& value) noexcept : v(value) {}
    operator T() const noexcept { return v; }

    friend GMV_DETAIL_FORCE_INLINE exact operator+(const exact& a, const exact& b) noexcept { return opaque(a.v + b.v); }
    friend GMV_DETAIL_FORCE_INLINE exact operator-(const exact& a, const exact& b) noexcept { return opaque(a.v - b.v); }
    friend GMV_DETAIL_FORCE_INLINE exact operator*(const exact& a, const exact& b) noexcept { return opaque(a.v * b.v); }
    friend GMV_DETAIL_FORCE_INLINE exact operator-(const exact& a) noexcept { return opaque(-a.v); }
    friend GMV_DETAIL_FORCE_INLINE auto operator>=(const exact& a, const exact& b) noexcept { return a.v >= b.v; }
};

template <typename T>
[[nodiscard]] GMV_DETAIL_FORCE_INLINE auto is_finite(const exact<T>& v) noexcept {
    return is_finite(v.v);
}
#else
// Precise math needs no wrapper. MSVC compiles the kernels with precise math or
// without fused operations. In a scalar build with fast math the compiler may
// vectorize the loops, so there the last bits can differ.
template <typename T>
using exact = T;
#endif

}  // namespace detail
GMV_DETAIL_END_FUNCTIONS
}  // namespace gmv

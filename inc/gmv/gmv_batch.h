// gmv/gmv_batch.h
// gmVulkan (gmv) SoA Bulk ECS Kernels
// Standard: C++17 | SIMD: xsimd (Native full-width batch<float>)
//
// NOTE: Uses the widest SIMD register enabled by the compiler
// (4-wide NEON, 8-wide AVX2, 16-wide AVX-512). Never store f32xN inside
// GPU-facing or persistent structs.

#pragma once

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "detail/fast_math.h"
#include "gmv_types.h"

namespace gmv::batch {

#if GMV_DETAIL_SIMD
using f32xN = xsimd::batch<float>;
using b32xN = xsimd::batch_bool<float>;

inline constexpr std::size_t kLanes = f32xN::size;
#else
using f32xN = float;
using b32xN = bool;
inline constexpr std::size_t kLanes = 1;
#endif

// Normalized frustum plane: dot(normal, p) + d >= 0 is inside.
struct alignas(16) Plane {
    float nx = 0.0f;
    float ny = 0.0f;
    float nz = 0.0f;
    float d  = 0.0f;
};

// The planes of a view volume, in the order that frustum_planes documents.
struct Frustum {
    Plane planes[6];
};

static_assert(sizeof(Plane) == 16 && is_gpu_aligned_v<Plane>);
static_assert(sizeof(Frustum) == 96 && is_gpu_aligned_v<Frustum>);

// One float array per component. Input rotations are unit quaternions.
struct Trs {
    const float* tx;
    const float* ty;
    const float* tz;
    const float* qx;
    const float* qy;
    const float* qz;
    const float* qw;
    const float* sx;
    const float* sy;
    const float* sz;
};

// Column-major affine output. The implicit last row is (0, 0, 0, 1).
struct Affine {
    float* cols[4][3];
};

GMV_DETAIL_BEGIN_FUNCTIONS

namespace detail {

using gmv::detail::all_finite;
using gmv::detail::exact;
using gmv::detail::float_bits;
using gmv::detail::is_finite;
using gmv::detail::kFloatMax;
using gmv::detail::opaque;

#if GMV_DETAIL_SIMD
[[nodiscard]] GMV_DETAIL_FORCE_INLINE exact<f32xN> load(const float* data) noexcept {
    return f32xN::load_unaligned(data);
}

[[nodiscard]] GMV_DETAIL_FORCE_INLINE exact<f32xN> splat(float v) noexcept {
    return f32xN(v);
}

GMV_DETAIL_FORCE_INLINE void store_visibility(std::uint8_t* out, const b32xN& inside) noexcept {
#if XSIMD_WITH_AVX512BW && defined(__AVX512VL__)
    static_assert(kLanes == 16);
    const auto mask = static_cast<__mmask16>(inside.mask());
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_maskz_set1_epi8(mask, 1));
#elif XSIMD_WITH_SVE
    // One byte per active 32-bit lane, including fixed-width SVE > 128 bits.
    svst1b_u32(svptrue_b32(), out, svdup_u32_z(inside, 1));
#elif XSIMD_WITH_NEON64
    // Narrow the four all-ones predicates without a horizontal mask reduction.
    const uint16x4_t bits = vmovn_u32(vshrq_n_u32(inside, 31));
    const uint8x8_t packed = vmovn_u16(vcombine_u16(bits, bits));
    const auto word = vget_lane_u32(vreinterpret_u32_u8(packed), 0);
    std::memcpy(out, &word, sizeof(word));
#else
    // Expand each four-bit group from the native movemask in one word store.
    static_assert(kLanes % 4 == 0 && kLanes <= 64);
    static constexpr std::uint8_t bytes[16][4] = {
        {0,0,0,0}, {1,0,0,0}, {0,1,0,0}, {1,1,0,0},
        {0,0,1,0}, {1,0,1,0}, {0,1,1,0}, {1,1,1,0},
        {0,0,0,1}, {1,0,0,1}, {0,1,0,1}, {1,1,0,1},
        {0,0,1,1}, {1,0,1,1}, {0,1,1,1}, {1,1,1,1}
    };
    const auto mask = inside.mask();
    for (std::size_t lane = 0; lane < kLanes; lane += 4) {
        std::memcpy(out + lane, bytes[(mask >> lane) & 15], 4);
    }
#endif
}
#endif

GMV_DETAIL_PRECISE_PUSH

[[nodiscard]] inline bool has_normal(const Plane& plane, float x, float y, float z) noexcept {
    return plane.nx == x && plane.ny == y && plane.nz == z;
}

// Common orthographic volumes have paired inward normals in XYZ order.
// Check all components so arbitrary frusta always take the general path.
[[nodiscard]] inline bool is_box(const Plane* planes) noexcept {
    return has_normal(planes[0], 1, 0, 0) && has_normal(planes[1], -1, 0, 0) &&
           has_normal(planes[2], 0, 1, 0) && has_normal(planes[3], 0, -1, 0) &&
           has_normal(planes[4], 0, 0, 1) && has_normal(planes[5], 0, 0, -1);
}

// In an oriented box the opposite plane can reuse each dot product.
[[nodiscard]] inline bool is_paired(const Plane* planes) noexcept {
    for (int p = 0; p < 6; p += 2) {
        if (!has_normal(planes[p + 1], -planes[p].nx, -planes[p].ny, -planes[p].nz)) {
            return false;
        }
    }
    return true;
}

#if GMV_DETAIL_BARRIERS
// The plane test is false if a distance is NaN, but GCC and Clang do not keep that
// rule with fast math. This copy of the planes never leads to NaN. An offset of
// infinity becomes the largest float, which gives the same visibility. Returns
// false for NaN and negative infinity, which cull every sphere.
[[nodiscard]] inline bool copy_finite(const Plane* planes, Plane* out) noexcept {
    for (int p = 0; p < 6; ++p) {
        Plane plane = planes[p];
        if (opaque(float_bits(plane.d)) == 0x7f800000u) {
            plane.d = kFloatMax;
        }
        if (!all_finite(f32x4(plane.nx, plane.ny, plane.nz, plane.d))) {
            return false;
        }
        out[p] = plane;
    }
    return true;
}
#endif

// Scalar backend and partial final batch
inline void cull_remainder(std::size_t i,
                           std::size_t count,
                           const Plane* planes,
                           const float* cx,
                           const float* cy,
                           const float* cz,
                           const float* r,
                           std::uint8_t* out_visible) noexcept {
    using real = exact<float>;
    for (; i < count; ++i) {
        const real x = cx[i];
        const real y = cy[i];
        const real z = cz[i];
        const float neg_rad = -r[i];

        if (!is_finite(x) || !is_finite(y) || !is_finite(z) ||
            !is_finite(neg_rad) || neg_rad > 0.0f) {
            out_visible[i] = 0;
            continue;
        }
        std::uint8_t vis = 1;
        for (int p = 0; p < 6; ++p) {
            const float dist =
                real(planes[p].nx) * x +
                real(planes[p].ny) * y +
                real(planes[p].nz) * z +
                real(planes[p].d);
            if (!(dist >= neg_rad)) {
                vis = 0;
                break;
            }
        }
        out_visible[i] = vis;
    }
}

}  // namespace detail

// -----------------------------------------------------------------------------
// Bulk Squared Distance (SoA)
// Computes out_dist_sq[i] = (px[i] - ref_x)^2 + (py[i] - ref_y)^2 + (pz[i] - ref_z)^2
// Ideal for RTS/MOBA LOD selection, fog-of-war radius, and spell range checks.
// SIMD lanes round like the scalar remainder. A range check therefore never
// depends on the array position, the lane count or fused multiply-add support.
// -----------------------------------------------------------------------------
inline void distance_sq(std::size_t count,
                        const float* px,
                        const float* py,
                        const float* pz,
                        float ref_x,
                        float ref_y,
                        float ref_z,
                        float* out_dist_sq) noexcept {
    std::size_t i = 0;
#if GMV_DETAIL_SIMD
    const auto rx = detail::splat(ref_x);
    const auto ry = detail::splat(ref_y);
    const auto rz = detail::splat(ref_z);

    for (; count - i >= kLanes; i += kLanes) {
        const auto dx = detail::load(px + i) - rx;
        const auto dy = detail::load(py + i) - ry;
        const auto dz = detail::load(pz + i) - rz;

        const f32xN d2 = dx * dx + dy * dy + dz * dz;
        d2.store_unaligned(out_dist_sq + i);
    }
#endif
    // Scalar backend and partial final batch
    using real = detail::exact<float>;
    for (; i < count; ++i) {
        const real dx = real(px[i]) - real(ref_x);
        const real dy = real(py[i]) - real(ref_y);
        const real dz = real(pz[i]) - real(ref_z);
        out_dist_sq[i] = dx * dx + dy * dy + dz * dz;
    }
}

// -----------------------------------------------------------------------------
// Frustum Planes of a Projection Matrix
// The planes are in the space that the matrix maps from: view space for a
// projection, world space for projection * view.
// Order: left, right, bottom, top, z >= 0, z <= w. The last two are near and far
// for the _zo projections, far and near for the _rz projections.
// A side without a boundary, such as the far side of perspective_rz_inf, gets a
// zero normal and the offset FLT_MAX. No sphere is outside of such a plane.
// -----------------------------------------------------------------------------

namespace detail {

// The points where the rows a and b of a matrix give a + sign * b >= 0.
[[nodiscard]] inline Plane clip_plane(const vec4& a, double sign, const vec4& b) noexcept {
    const double x = double(a.x) + sign * double(b.x);
    const double y = double(a.y) + sign * double(b.y);
    const double z = double(a.z) + sign * double(b.z);
    const double d = double(a.w) + sign * double(b.w);
    const double length = std::sqrt(x * x + y * y + z * z);
    Plane plane;
    if (length > 0.0) {
        plane.nx = static_cast<float>(x / length);
        plane.ny = static_cast<float>(y / length);
        plane.nz = static_cast<float>(z / length);
    }
    // Keep a remote plane inside the float range. With a zero normal the limit is
    // zero, so the sign of the constant decides.
    const double limit = length * double(kFloatMax);
    plane.d = d >= limit ? kFloatMax : d <= -limit ? -kFloatMax : static_cast<float>(d / length);
    return plane;
}

}  // namespace detail

[[nodiscard]] inline Frustum frustum_planes(const mat4& m) noexcept {
    for (const vec4& column : m.cols) {
        if (!detail::all_finite(GMV_DETAIL_OPAQUE(column.load()))) {
            assert(false && "gmv::batch::frustum_planes requires finite entries");
            Frustum open;
            for (Plane& plane : open.planes) {
                plane.d = detail::kFloatMax;
            }
            return open;
        }
    }
    const vec4 x(m[0].x, m[1].x, m[2].x, m[3].x);
    const vec4 y(m[0].y, m[1].y, m[2].y, m[3].y);
    const vec4 z(m[0].z, m[1].z, m[2].z, m[3].z);
    const vec4 w(m[0].w, m[1].w, m[2].w, m[3].w);
    // Vulkan clips z against 0 and not against -w, so one plane is row z alone.
    return {{detail::clip_plane(w, 1.0, x), detail::clip_plane(w, -1.0, x),
             detail::clip_plane(w, 1.0, y), detail::clip_plane(w, -1.0, y),
             detail::clip_plane(vec4(0.0f), 1.0, z), detail::clip_plane(w, -1.0, z)}};
}

GMV_DETAIL_MATH_POP
GMV_DETAIL_UNFUSED_PUSH

namespace detail {

#if GMV_DETAIL_SIMD
[[nodiscard]] inline b32xN inside_pair(const exact<f32xN>& position, const exact<f32xN>& neg_radius,
                                       const Plane* pair) noexcept {
    return (position + splat(pair[0].d) >= neg_radius) &
           (splat(pair[1].d) - position >= neg_radius);
}
#endif

#if GMV_DETAIL_SIMD && XSIMD_WITH_AVX512F
// Lanes of mask in which v is finite.
[[nodiscard]] inline __mmask16 finite_mask(__mmask16 mask, const f32xN& v) noexcept {
    const __m512i magnitude = _mm512_and_si512(opaque(float_bits(v)), _mm512_set1_epi32(0x7fffffff));
    return _mm512_mask_cmplt_epi32_mask(mask, magnitude, _mm512_set1_epi32(0x7f800000));
}

// Lanes of mask in which a >= b.
[[nodiscard]] inline __mmask16 not_less_mask(__mmask16 mask, const f32xN& a, const f32xN& b) noexcept {
    return _mm512_mask_cmp_ps_mask(mask, a, b, _CMP_GE_OQ);
}
#endif

}  // namespace detail

// -----------------------------------------------------------------------------
// Bulk 6-Plane Frustum Culling against Bounding Spheres (SoA)
// Writes out_visible[i] = 1 if sphere (cx[i], cy[i], cz[i], r[i]) intersects
// or is inside all 6 planes, else 0.
// -----------------------------------------------------------------------------
inline void frustum_cull_sphere(std::size_t count,
                                const Plane planes[6],
                                const float* cx,
                                const float* cy,
                                const float* cz,
                                const float* r,
                                std::uint8_t* out_visible) noexcept {
    std::size_t i = 0;
#if GMV_DETAIL_BARRIERS
    if (count == 0) {
        return;
    }
    Plane finite[6];
    if (!detail::copy_finite(planes, finite)) {
        std::memset(out_visible, 0, count);
        return;
    }
    planes = finite;
#endif
#if GMV_DETAIL_SIMD
    if (count >= kLanes && detail::is_box(planes)) {
        for (; count - i >= kLanes; i += kLanes) {
            const auto x = detail::load(cx + i);
            const auto y = detail::load(cy + i);
            const auto z = detail::load(cz + i);
            const auto radius = detail::load(r + i);
            auto inside = (radius >= detail::splat(0.0f)) & detail::is_finite(radius) &
                detail::inside_pair(x, -radius, planes) &
                detail::inside_pair(y, -radius, planes + 2) &
                detail::inside_pair(z, -radius, planes + 4);
            // The opposing comparisons reject nonfinite positions on either side, but
            // only with precise math.
#if GMV_DETAIL_BARRIERS
            inside = inside & detail::is_finite(x) & detail::is_finite(y) & detail::is_finite(z);
#endif
            detail::store_visibility(out_visible + i, inside);
        }
    }
    if (count - i >= kLanes) {
        const bool paired = detail::is_paired(planes);
        struct WidePlane {
            detail::exact<f32xN> nx, ny, nz, d;
        };
        WidePlane wide[6];
        for (int p = 0; p < 6; ++p) {
            wide[p] = {detail::splat(planes[p].nx), detail::splat(planes[p].ny),
                       detail::splat(planes[p].nz), detail::splat(planes[p].d)};
        }
#if XSIMD_WITH_AVX512F
        // Even a perspective frustum can have an axis-aligned depth pair.
        const bool depth_axis = detail::has_normal(planes[4], 0, 0, 1) && detail::has_normal(planes[5], 0, 0, -1);
#endif
        for (; count - i >= kLanes; i += kLanes) {
            const auto x = detail::load(cx + i);
            const auto y = detail::load(cy + i);
            const auto z = detail::load(cz + i);
            const auto radius = detail::load(r + i);
            const auto project = [&](const WidePlane& plane) GMV_DETAIL_FORCE_INLINE_LAMBDA {
                return plane.nx * x + plane.ny * y + plane.nz * z;
            };
#if XSIMD_WITH_AVX512F
            // Feed each predicate directly to the next compare. Reducing batch_bool
            // with operator& moves each mask through general registers on MSVC.
            __mmask16 live = detail::finite_mask(0xffff, x);
            live = detail::finite_mask(live, y);
            live = detail::finite_mask(live, z);
            live = detail::finite_mask(live, radius);
            live = detail::not_less_mask(live, radius, detail::splat(0.0f));

            const auto clip_pair = [&](int index, __mmask16 mask) GMV_DETAIL_FORCE_INLINE_LAMBDA {
                const auto dot = project(wide[index]);
                const auto opposite = paired ? -dot : project(wide[index + 1]);
                mask = detail::not_less_mask(mask, dot + wide[index].d, -radius);
                return detail::not_less_mask(mask, opposite + wide[index + 1].d, -radius);
            };
            live = clip_pair(0, live);
            live = clip_pair(2, live);
            if (depth_axis) {
                live = detail::not_less_mask(live, z + wide[4].d, -radius);
                live = detail::not_less_mask(live, wide[5].d - z, -radius);
            } else {
                live = clip_pair(4, live);
            }
            detail::store_visibility(out_visible + i, b32xN(live));
#else
            auto inside = detail::is_finite(x) & detail::is_finite(y) & detail::is_finite(z) &
                          detail::is_finite(radius) & (radius >= detail::splat(0.0f));
            const auto pair_intersects = [&](int index) GMV_DETAIL_FORCE_INLINE_LAMBDA {
                const auto dot = project(wide[index]);
                const auto opposite = paired ? -dot : project(wide[index + 1]);
                return (dot + wide[index].d >= -radius) &
                       (opposite + wide[index + 1].d >= -radius);
            };
            inside = inside & pair_intersects(0);
            if constexpr (kLanes == 8) {
                if (!xsimd::any(inside)) {
                    std::memset(out_visible + i, 0, kLanes);
                    continue;
                }
            }
            inside = inside & pair_intersects(2) & pair_intersects(4);
            detail::store_visibility(out_visible + i, inside);
#endif
        }
    }
#endif
    detail::cull_remainder(i, count, planes, cx, cy, cz, r, out_visible);
}

GMV_DETAIL_MATH_POP
GMV_DETAIL_PRECISE_PUSH

namespace detail {

template <typename Value>
inline void update_trs(const Trs& in, const Affine& out, std::size_t i) noexcept {
    using T = exact<Value>;
    const auto load = [i](const float* data) -> T {
        if constexpr (std::is_same_v<Value, float>) {
            return data[i];
        } else {
            return Value::load_unaligned(data + i);
        }
    };
    const auto store = [i](float* data, const Value& v) {
        if constexpr (std::is_same_v<Value, float>) {
            data[i] = v;
        } else {
            v.store_unaligned(data + i);
        }
    };

    const T x = load(in.qx);
    const T y = load(in.qy);
    const T z = load(in.qz);
    const T w = load(in.qw);
    const T sx = load(in.sx);
    const T sy = load(in.sy);
    const T sz = load(in.sz);
    // Double unit quaternion components once for all three matrix columns.
    const T x2 = x + x, y2 = y + y, z2 = z + z;
    const T xx = x * x2, yy = y * y2, zz = z * z2;
    const T xy = x * y2, xz = x * z2, yz = y * z2;
    const T wx = w * x2, wy = w * y2, wz = w * z2;
    const T one = Value(1.0f);

    store(out.cols[0][0], (one - (yy + zz)) * sx);
    store(out.cols[0][1], (xy + wz) * sx);
    store(out.cols[0][2], (xz - wy) * sx);
    store(out.cols[1][0], (xy - wz) * sy);
    store(out.cols[1][1], (one - (xx + zz)) * sy);
    store(out.cols[1][2], (yz + wx) * sy);
    store(out.cols[2][0], (xz + wy) * sz);
    store(out.cols[2][1], (yz - wx) * sz);
    store(out.cols[2][2], (one - (xx + yy)) * sz);
    if constexpr (kLanes != 4) {
        store(out.cols[3][0], load(in.tx));
        store(out.cols[3][1], load(in.ty));
        store(out.cols[3][2], load(in.tz));
    }
}

}  // namespace detail

inline void trs_update(std::size_t count, const Trs& in, const Affine& out) noexcept {
    if constexpr (kLanes == 4) {
        // Reduce concurrent output streams on the four-lane path.
        if (count == 0) {
            return;
        }
        std::memcpy(out.cols[3][0], in.tx, sizeof(float) * count);
        std::memcpy(out.cols[3][1], in.ty, sizeof(float) * count);
        std::memcpy(out.cols[3][2], in.tz, sizeof(float) * count);
    }
    std::size_t i = 0;
#if GMV_DETAIL_SIMD
    for (; count - i >= kLanes; i += kLanes) {
        detail::update_trs<f32xN>(in, out, i);
    }
#endif
    for (; i < count; ++i) {
        detail::update_trs<float>(in, out, i);
    }
}

GMV_DETAIL_MATH_POP
GMV_DETAIL_END_FUNCTIONS

}  // namespace gmv::batch

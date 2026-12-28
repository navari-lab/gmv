// gmv/gmv_batch.h
// gmVulkan (gmv) SoA Bulk ECS Kernels
// Standard: C++17 | SIMD: xsimd (Native full-width batch<float>)
//
// NOTE: Uses the widest SIMD register enabled by the compiler
// (4-wide NEON, 8-wide AVX2, 16-wide AVX-512). Never store f32xN inside
// GPU-facing or persistent structs.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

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

#if GMV_DETAIL_SIMD
namespace detail {

inline void store_visibility(std::uint8_t* out, const b32xN& inside) noexcept {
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

}  // namespace detail
#endif

// Normalized frustum plane: dot(normal, p) + d >= 0 is inside.
struct alignas(16) Plane {
    float nx = 0.0f;
    float ny = 0.0f;
    float nz = 0.0f;
    float d  = 0.0f;
};

#if GMV_DETAIL_SIMD
namespace detail {

// Common orthographic volumes have paired inward normals in XYZ order.
// Check all components so arbitrary frusta always take the general path.
[[nodiscard]] inline bool is_box(const Plane* planes) noexcept {
    for (int p = 0; p < 6; ++p) {
        const float sign = p % 2 == 0 ? 1.0f : -1.0f;
        if (planes[p].nx != (p < 2 ? sign : 0.0f) ||
            planes[p].ny != (p >= 2 && p < 4 ? sign : 0.0f) ||
            planes[p].nz != (p >= 4 ? sign : 0.0f)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline b32xN inside_pair(const f32xN& position, const f32xN& neg_radius,
                                       const Plane* pair) noexcept {
    return (position + f32xN(pair[0].d) >= neg_radius) &
           (f32xN(pair[1].d) - position >= neg_radius);
}

}  // namespace detail
#endif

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
    const f32xN rx(ref_x);
    const f32xN ry(ref_y);
    const f32xN rz(ref_z);

    for (; count - i >= kLanes; i += kLanes) {
        const f32xN dx = f32xN::load_unaligned(px + i) - rx;
        const f32xN dy = f32xN::load_unaligned(py + i) - ry;
        const f32xN dz = f32xN::load_unaligned(pz + i) - rz;

        const f32xN d2 = dx * dx + dy * dy + dz * dz;
        d2.store_unaligned(out_dist_sq + i);
    }
#endif
    // Scalar backend and partial final batch
    for (; i < count; ++i) {
        const float dx = px[i] - ref_x;
        const float dy = py[i] - ref_y;
        const float dz = pz[i] - ref_z;
        out_dist_sq[i] = dx * dx + dy * dy + dz * dz;
    }
}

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
#if GMV_DETAIL_SIMD
    if (count >= kLanes && detail::is_box(planes)) {
        for (; count - i >= kLanes; i += kLanes) {
            const auto radius = f32xN::load_unaligned(r + i);
            // Opposing comparisons reject nonfinite positions on either side.
            const auto inside = (radius >= f32xN(0.0f)) & xsimd::isfinite(radius) &
                detail::inside_pair(f32xN::load_unaligned(cx + i), -radius, planes) &
                detail::inside_pair(f32xN::load_unaligned(cy + i), -radius, planes + 2) &
                detail::inside_pair(f32xN::load_unaligned(cz + i), -radius, planes + 4);
            detail::store_visibility(out_visible + i, inside);
        }
    }
    if (count - i >= kLanes) {
        // In an oriented box the opposite plane can reuse each dot product.
        bool paired = true;
        for (int p = 0; p < 6; p += 2) {
            paired = paired && planes[p].nx == -planes[p + 1].nx &&
                     planes[p].ny == -planes[p + 1].ny && planes[p].nz == -planes[p + 1].nz;
        }
        struct WidePlane {
            f32xN nx, ny, nz, d;
        };
        WidePlane wide[6];
        for (int p = 0; p < 6; ++p) {
            wide[p] = {f32xN(planes[p].nx), f32xN(planes[p].ny),
                       f32xN(planes[p].nz), f32xN(planes[p].d)};
        }
#if XSIMD_WITH_AVX512F
        // Even a perspective frustum can have an axis-aligned depth pair.
        const bool depth_axis = planes[4].nx == 0 && planes[4].ny == 0 && planes[4].nz == 1 &&
                                planes[5].nx == 0 && planes[5].ny == 0 && planes[5].nz == -1;
#endif
        const f32xN limit((std::numeric_limits<float>::max)());
        for (; count - i >= kLanes; i += kLanes) {
            const auto x = f32xN::load_unaligned(cx + i);
            const auto y = f32xN::load_unaligned(cy + i);
            const auto z = f32xN::load_unaligned(cz + i);
            const auto radius = f32xN::load_unaligned(r + i);
            const auto project = [&](const WidePlane& plane) {
                return plane.nx * x + plane.ny * y + plane.nz * z;
            };
#if XSIMD_WITH_AVX512F
            // Feed each predicate directly to the next compare. Reducing batch_bool
            // with operator& moves each mask through general registers on MSVC.
            __mmask16 live = _mm512_cmp_ps_mask(xsimd::abs(x), limit, _CMP_LE_OQ);
            live = _mm512_mask_cmp_ps_mask(live, xsimd::abs(y), limit, _CMP_LE_OQ);
            live = _mm512_mask_cmp_ps_mask(live, xsimd::abs(z), limit, _CMP_LE_OQ);
            live = _mm512_mask_cmp_ps_mask(live, radius, limit, _CMP_LE_OQ);
            live = _mm512_mask_cmp_ps_mask(live, radius, _mm512_setzero_ps(), _CMP_GE_OQ);

            const auto clip_pair = [&](int index, __mmask16 mask) {
                const auto dot = project(wide[index]);
                const auto opposite = paired ? -dot : project(wide[index + 1]);
                mask = _mm512_mask_cmp_ps_mask(mask, dot + wide[index].d, -radius, _CMP_GE_OQ);
                return _mm512_mask_cmp_ps_mask(mask, opposite + wide[index + 1].d, -radius, _CMP_GE_OQ);
            };
            live = clip_pair(0, live);
            live = clip_pair(2, live);
            if (depth_axis) {
                live = _mm512_mask_cmp_ps_mask(live, z + wide[4].d, -radius, _CMP_GE_OQ);
                live = _mm512_mask_cmp_ps_mask(live, wide[5].d - z, -radius, _CMP_GE_OQ);
            } else {
                live = clip_pair(4, live);
            }
            detail::store_visibility(out_visible + i, b32xN(live));
#else
            auto inside = (xsimd::abs(x) <= limit) & (xsimd::abs(y) <= limit) &
                          (xsimd::abs(z) <= limit) & (radius <= limit) & (radius >= f32xN(0.0f));
            const auto pair_intersects = [&](int index) {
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
    // Scalar backend and partial final batch
    for (; i < count; ++i) {
        const float x = cx[i];
        const float y = cy[i];
        const float z = cz[i];
        const float neg_rad = -r[i];

        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !std::isfinite(neg_rad) || neg_rad > 0.0f) {
            out_visible[i] = 0;
            continue;
        }
        std::uint8_t vis = 1;
        for (int p = 0; p < 6; ++p) {
            const float dist =
                planes[p].nx * x +
                planes[p].ny * y +
                planes[p].nz * z +
                planes[p].d;
            if (!(dist >= neg_rad)) {
                vis = 0;
                break;
            }
        }
        out_visible[i] = vis;
    }
}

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

namespace detail {

template <typename T>
inline void update_trs(const Trs& in, const Affine& out, std::size_t i) noexcept {
    const auto load = [i](const float* data) {
        if constexpr (std::is_same_v<T, float>) {
            return data[i];
        } else {
            return T::load_unaligned(data + i);
        }
    };
    const auto store = [i](float* data, T v) {
        if constexpr (std::is_same_v<T, float>) {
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
    const T one(1.0f);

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

}  // namespace gmv::batch

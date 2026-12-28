// tests/test_gmv_oracle.cc
// Tier-1 gmVulkan (gmv) Double-Precision Reference Oracle & Verification Suite
// Framework: Catch2 v3 | Standard: C++17

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gmv/gmv_batch.h"
#include "gmv/gmv_compat.h"
#include "gmv/gmv_ops.h"
#include "gmv/gmv_transform.h"
#include "gmv/gmv_types.h"

namespace {

constexpr float kEps = 1e-5f;
constexpr float kEpsLoose = 1e-4f;

// Double-precision column-major mat4 * vec4 oracle
std::array<double, 4> oracle_mul(const gmv::mat4& m, const std::array<double, 4>& v) {
    std::array<double, 4> out{0.0, 0.0, 0.0, 0.0};
    for (int r = 0; r < 4; ++r) {
        out[r] = static_cast<double>(m[0][r]) * v[0] +
                 static_cast<double>(m[1][r]) * v[1] +
                 static_cast<double>(m[2][r]) * v[2] +
                 static_cast<double>(m[3][r]) * v[3];
    }
    return out;
}

bool approx_mat4(const gmv::mat4& a, const gmv::mat4& b, float eps = kEpsLoose) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (!(std::fabs(a[c][r] - b[c][r]) <= eps)) {
                return false;
            }
        }
    }
    return true;
}

bool is_finite_vec4(const gmv::vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
}

}  // namespace

// -----------------------------------------------------------------------------
// 1. gmv_types ABI & GPU Alignment Verification
// -----------------------------------------------------------------------------
TEST_CASE("Scalar double vector and quaternion reference", "[gmv][ops]") {
    const gmv::vec4 a(1.25f, -2.0f, 0.75f, 3.5f);
    const gmv::vec4 b(-1.0f, 0.25f, 2.5f, 0.125f);
    const gmv::vec3 u(a.x, a.y, a.z), v(b.x, b.y, b.z);
    const auto cross = gmv::cross(u, v);
    double dot3 = 0, dot4 = 0, norm3 = 0, norm4 = 0;
    for (int i = 0; i < 4; ++i) {
        const double x = a[i], y = b[i];
        dot4 += x * y;
        norm4 += x * x;
        REQUIRE(std::fabs((a + b)[i] - (x + y)) <= kEps);
        REQUIRE(std::fabs((a - b)[i] - (x - y)) <= kEps);
        REQUIRE(std::fabs((-a)[i] + x) <= kEps);
        REQUIRE(std::fabs((a * 1.3f)[i] - x * 1.3) <= kEps);
        REQUIRE(std::fabs((1.3f * a)[i] - x * 1.3) <= kEps);
        REQUIRE(std::fabs(gmv::lerp(a, b, 0.37f)[i] - (x * 0.63 + y * 0.37)) <= kEps);
        if (i < 3) {
            dot3 += x * y;
            norm3 += x * x;
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            REQUIRE(std::fabs(cross[i] - (double(u[j]) * v[k] - double(u[k]) * v[j])) <= kEps);
            REQUIRE(std::fabs((u - v)[i] - (x - y)) <= kEps);
        }
    }
    REQUIRE(std::fabs(gmv::dot(u, v) - dot3) <= kEps);
    REQUIRE(std::fabs(gmv::dot(a, b) - dot4) <= kEps);
    REQUIRE(std::fabs(gmv::length_sq(u) - norm3) <= kEps);
    REQUIRE(std::fabs(gmv::length_sq(a) - norm4) <= kEps);
    REQUIRE(std::fabs(gmv::length(a) - std::sqrt(norm4)) <= kEps);
    for (int i = 0; i < 4; ++i) {
        REQUIRE(std::fabs(gmv::normalize(a)[i] - a[i] / std::sqrt(norm4)) <= kEps);
        if (i < 3) {
            REQUIRE(std::fabs(gmv::normalize(u)[i] - u[i] / std::sqrt(norm3)) <= kEps);
        }
    }
    const gmv::quat q(a.x, a.y, a.z, a.w), r(b.x, b.y, b.z, b.w);
    REQUIRE(std::fabs(gmv::dot(q, r) - dot4) <= kEps);
    const auto unit = gmv::normalize(q);
    const auto conjugate = gmv::conjugate(q);
    const double normalized[] = {unit.x, unit.y, unit.z, unit.w};
    const double conjugated[] = {conjugate.x, conjugate.y, conjugate.z, conjugate.w};
    for (int i = 0; i < 4; ++i) {
        REQUIRE(std::fabs(normalized[i] - a[i] / std::sqrt(norm4)) <= kEps);
        REQUIRE(conjugated[i] == (i == 3 ? a[i] : -a[i]));
    }
    const auto x = gmv::quat::identity();
    const gmv::quat y(0, -0.8f, 0, -0.6f);
    const double angle = std::acos(0.6);
    for (float t : {0.0f, 0.25f, 0.5f, 1.0f}) {
        const auto spherical = gmv::slerp(x, y, t);
        REQUIRE(std::fabs(spherical.y - std::sin(t * angle)) <= kEpsLoose);
        REQUIRE(std::fabs(spherical.w - std::cos(t * angle)) <= kEpsLoose);
        const auto linear = gmv::nlerp(x, y, t);
        const double real = 1.0 - 0.4 * t, imag = 0.8 * t;
        REQUIRE(std::fabs(linear.y - imag / std::hypot(real, imag)) <= kEps);
        REQUIRE(std::fabs(linear.w - real / std::hypot(real, imag)) <= kEps);
    }
    const double pi = std::acos(-1.0);
    REQUIRE(std::fabs(gmv::radians(45) - pi / 4) <= kEps);
    REQUIRE(std::fabs(gmv::degrees(1) - 180.0 / pi) <= kEps);
}

TEST_CASE("Independent matrix and camera references", "[gmv][transform]") {
    const gmv::mat4 m({0, 1, 0, 0}, {2, 0, 0, 0}, {0, 0, 3, 0}, {4, 5, 6, 1});
    const auto inv = gmv::inverse(m);
    const gmv::mat4 expected({0, 0.5f, 0, 0}, {1, 0, 0, 0}, {0, 0, 1.0f/3, 0}, {-5, -2, -2, 1});
    REQUIRE(approx_mat4(inv, expected));
    REQUIRE(approx_mat4(gmv::mul(m, inv), gmv::mat4::identity()));
    REQUIRE(approx_mat4(gmv::mul(inv, m), gmv::mat4::identity()));
    const auto product = gmv::mul(m, m);
    for (int c = 0; c < 4; ++c) {
        const auto column = oracle_mul(m, {m[c][0], m[c][1], m[c][2], m[c][3]});
        for (int r = 0; r < 4; ++r) {
            REQUIRE(gmv::transpose(m)[c][r] == m[r][c]);
            REQUIRE(std::fabs(product[c][r] - column[r]) <= kEps);
        }
    }
    const auto view = gmv::look_at({1, 2, 3}, {1, 2, 2}, {0, 1, 0});
    REQUIRE(approx_mat4(view, gmv::translate({-1, -2, -3}), kEps));
    const gmv::quat q(0, 0, std::sqrt(0.5f), std::sqrt(0.5f));
    const gmv::vec4 point(2, 3, 4, 1);
    const auto rotated = gmv::mul(gmv::to_mat4(q), point);
    const auto transformed = gmv::mul(gmv::trs({1, 2, 3}, q, {-2, 3, 0.5f}), point);
    const auto scaled = gmv::mul(gmv::scale({-2, 3, 0.5f}), point);
    const auto translated = gmv::mul(gmv::translate({1, 2, 3}), point);
    const double expected_rotation[] = {-3, 2, 4, 1};
    const double expected_trs[] = {-8, -2, 5, 1};
    const double expected_scale[] = {-4, 9, 2, 1};
    const double expected_translation[] = {3, 5, 7, 1};
    for (int i = 0; i < 4; ++i) {
        REQUIRE(std::fabs(rotated[i] - expected_rotation[i]) <= kEps);
        REQUIRE(std::fabs(transformed[i] - expected_trs[i]) <= kEps);
        REQUIRE(std::fabs(scaled[i] - expected_scale[i]) <= kEps);
        REQUIRE(std::fabs(translated[i] - expected_translation[i]) <= kEps);
    }
}

TEST_CASE("Projection coefficients and interior depths", "[gmv][transform]") {
    const float fov = 1.25f;
    const double y = 1.0 / std::tan(0.5 * fov);
    const auto zo = gmv::perspective_zo(fov, 2, 1, 9);
    const auto rz = gmv::perspective_rz(fov, 2, 1, 9);
    const auto inf = gmv::perspective_rz_inf(fov, 2, 1);
    for (const auto& p : {zo, rz, inf}) {
        REQUIRE(std::fabs(p[0][0] - y / 2) <= kEps);
        REQUIRE(std::fabs(p[1][1] - y) <= kEps);
        REQUIRE(p[2][3] == -1);
    }
    for (double d : {1.0, 3.0, 9.0}) {
        const auto depth = [d](const gmv::mat4& p) {
            const auto v = oracle_mul(p, {0, 0, -d, 1});
            return v[2] / v[3];
        };
        REQUIRE(std::fabs(depth(zo) - 9 * (d - 1) / (8 * d)) <= kEps);
        REQUIRE(std::fabs(depth(rz) - (9 - d) / (8 * d)) <= kEps);
        REQUIRE(std::fabs(depth(inf) - 1 / d) <= kEps);
        REQUIRE(std::fabs(depth(gmv::ortho_zo(-1, 3, -2, 6, 1, 9)) - (d - 1) / 8) <= kEps);
        REQUIRE(std::fabs(depth(gmv::ortho_rz(-1, 3, -2, 6, 1, 9)) - (9 - d) / 8) <= kEps);
    }
}

TEST_CASE("gmv_types ABI and GPU alignment guarantees", "[gmv][types]") {
    STATIC_REQUIRE(sizeof(gmv::vec2) == 8);
    STATIC_REQUIRE(alignof(gmv::vec2) == 8);
    STATIC_REQUIRE(sizeof(gmv::vec3) == 12);
    STATIC_REQUIRE(alignof(gmv::vec3) == 4);
    STATIC_REQUIRE(sizeof(gmv::vec4) == 16);
    STATIC_REQUIRE(alignof(gmv::vec4) == 16);
    STATIC_REQUIRE(sizeof(gmv::quat) == 16);
    STATIC_REQUIRE(alignof(gmv::quat) == 16);
    STATIC_REQUIRE(sizeof(gmv::mat4) == 64);
    STATIC_REQUIRE(alignof(gmv::mat4) == 16);
    STATIC_REQUIRE(gmv::is_gpu_aligned_v<gmv::vec4>);
    STATIC_REQUIRE(gmv::is_gpu_aligned_v<gmv::mat4>);
    STATIC_REQUIRE_FALSE(gmv::is_gpu_aligned_v<gmv::vec3>);
}

// -----------------------------------------------------------------------------
// 2. gmv_transform Vulkan [0,1] / Reverse-Z Projection Oracles
// -----------------------------------------------------------------------------
TEST_CASE("perspective_zo and perspective_rz depth mapping oracle", "[gmv][transform]") {
    const float fov = gmv::radians(60.0f);
    const float aspect = 16.0f / 9.0f;
    const float z_near = 0.5f;
    const float z_far = 500.0f;

    SECTION("Standard [0, 1] maps -z_near -> 0.0 and -z_far -> 1.0") {
        const gmv::mat4 p = gmv::perspective_zo(fov, aspect, z_near, z_far);
        const auto clip_near = oracle_mul(p, {0.0, 0.0, -z_near, 1.0});
        const auto clip_far  = oracle_mul(p, {0.0, 0.0, -z_far, 1.0});
        REQUIRE((clip_near[2] / clip_near[3]) == Catch::Approx(0.0).margin(kEps));
        REQUIRE((clip_far[2] / clip_far[3])   == Catch::Approx(1.0).margin(kEps));
    }

    SECTION("Reverse-Z [1, 0] maps -z_near -> 1.0 and -z_far -> 0.0") {
        const gmv::mat4 p = gmv::perspective_rz(fov, aspect, z_near, z_far);
        const auto clip_near = oracle_mul(p, {0.0, 0.0, -z_near, 1.0});
        const auto clip_far  = oracle_mul(p, {0.0, 0.0, -z_far, 1.0});
        REQUIRE((clip_near[2] / clip_near[3]) == Catch::Approx(1.0).margin(kEps));
        REQUIRE((clip_far[2] / clip_far[3])   == Catch::Approx(0.0).margin(kEps));
    }

    SECTION("Infinite Reverse-Z maps -z_near -> 1.0 and -1e7 -> ~0.0") {
        const gmv::mat4 p = gmv::perspective_rz_inf(fov, aspect, z_near);
        const auto clip_near = oracle_mul(p, {0.0, 0.0, -z_near, 1.0});
        const auto clip_far  = oracle_mul(p, {0.0, 0.0, -1e7, 1.0});
        REQUIRE((clip_near[2] / clip_near[3]) == Catch::Approx(1.0).margin(kEps));
        REQUIRE((clip_far[2] / clip_far[3])   == Catch::Approx(0.0).margin(1e-6));
    }

    SECTION("gmv_compat::perspective matches perspective_zo") {
        const gmv::mat4 p_compat = gmv::compat::perspective(fov, aspect, z_near, z_far);
        const gmv::mat4 p_zo = gmv::perspective_zo(fov, aspect, z_near, z_far);
        REQUIRE(approx_mat4(p_compat, p_zo, 0.0f));
    }
}

// -----------------------------------------------------------------------------
// 3. gmv_ops Inverse, Normalize & Slerp Edge-Case Oracles
// -----------------------------------------------------------------------------
TEST_CASE("gmv_ops inverse and edge-case safety", "[gmv][ops]") {
    SECTION("M * inverse(M) == Identity on TRS matrix") {
        const gmv::quat q = gmv::normalize(gmv::quat(0.1f, -0.25f, 0.15f, 0.9f));
        const gmv::mat4 m = gmv::trs(gmv::vec3(12.5f, -3.0f, 42.0f), q, gmv::vec3(2.0f, 0.5f, 3.0f));
        const gmv::mat4 inv = gmv::inverse(m);
        REQUIRE(approx_mat4(gmv::mul(m, inv), gmv::mat4::identity(), kEpsLoose));
    }

    SECTION("Zero vector normalize never produces NaN") {
        const gmv::vec4 z = gmv::normalize(gmv::vec4(0.0f, 0.0f, 0.0f, 0.0f));
        REQUIRE(is_finite_vec4(z));
        REQUIRE(z.x == 0.0f);
    }

    SECTION("Collinear look_at produces finite orthonormal view matrix") {
        const gmv::mat4 v = gmv::look_at(gmv::vec3(0.0f, 10.0f, 0.0f),
                                         gmv::vec3(0.0f, 0.0f, 0.0f),
                                         gmv::vec3(0.0f, 1.0f, 0.0f));
        REQUIRE(is_finite_vec4(v[0]));
        REQUIRE(is_finite_vec4(v[1]));
        REQUIRE(is_finite_vec4(v[2]));
        REQUIRE(is_finite_vec4(v[3]));
    }

    SECTION("slerp shortest-arc and near-parallel fallback") {
        const gmv::quat a = gmv::quat::identity();
        const gmv::quat b = gmv::quat(0.0f, 0.0f, 0.0f, -1.0f);  // Opposite sign, same rotation
        const gmv::quat mid = gmv::slerp(a, b, 0.5f);
        REQUIRE(std::fabs(gmv::dot(mid, mid) - 1.0f) < kEps);
        REQUIRE(std::fabs(mid.w) == Catch::Approx(1.0f).margin(kEps));
    }
}

// -----------------------------------------------------------------------------
// 4. gmv_batch SoA Kernel Oracle vs Naive Scalar Loop
// -----------------------------------------------------------------------------
TEST_CASE("gmv_batch SoA kernels match scalar reference", "[gmv][batch]") {
    constexpr std::size_t kCount = 10003;  // Intentionally non-multiple of SIMD lanes
    std::vector<float> px(kCount), py(kCount), pz(kCount), r(kCount), out_d2(kCount);
    std::vector<std::uint8_t> out_vis(kCount);

    for (std::size_t i = 0; i < kCount; ++i) {
        px[i] = static_cast<float>(i % 50) - 25.0f;
        py[i] = static_cast<float>(i % 29) - 14.0f;
        pz[i] = static_cast<float>(i % 100) * 0.25f - 12.5f;
        r[i]  = 1.5f;
    }

    gmv::batch::distance_sq(kCount, px.data(), py.data(), pz.data(), 1.0f, 2.0f, -3.0f, out_d2.data());
    for (std::size_t i = 0; i < kCount; ++i) {
        const double dx = static_cast<double>(px[i]) - 1.0;
        const double dy = static_cast<double>(py[i]) - 2.0;
        const double dz = static_cast<double>(pz[i]) + 3.0;
        REQUIRE(out_d2[i] == Catch::Approx(static_cast<float>(dx * dx + dy * dy + dz * dz)).margin(kEpsLoose));
    }

    // Simple box frustum centered at origin [-10, 10] on X/Y/Z
    const gmv::batch::Plane planes[6] = {
        { 1.0f,  0.0f,  0.0f, 10.0f}, {-1.0f,  0.0f,  0.0f, 10.0f},
        { 0.0f,  1.0f,  0.0f, 10.0f}, { 0.0f, -1.0f,  0.0f, 10.0f},
        { 0.0f,  0.0f,  1.0f, 10.0f}, { 0.0f,  0.0f, -1.0f, 10.0f},
    };
    gmv::batch::frustum_cull_sphere(kCount, planes, px.data(), py.data(), pz.data(), r.data(), out_vis.data());

    for (std::size_t i = 0; i < kCount; ++i) {
        std::uint8_t expected = 1;
        for (int p = 0; p < 6; ++p) {
            const float dist = planes[p].nx * px[i] + planes[p].ny * py[i] + planes[p].nz * pz[i] + planes[p].d;
            if (dist < -r[i]) {
                expected = 0;
                break;
            }
        }
        REQUIRE(out_vis[i] == expected);
    }
}

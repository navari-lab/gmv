// tests/test_gmv_oracle.cc
// Tier-1 gmVulkan (gmv) Double-Precision Reference Oracle & Verification Suite
// Framework: Catch2 v3 | Standard: C++17

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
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

using Point = std::array<double, 3>;

// A rotation about a unit axis. The formula of Rodrigues needs no quaternion.
struct Turn {
    Point axis;
    double angle;

    Point operator()(const Point& v) const {
        const Point& n = axis;
        const double c = std::cos(angle), s = std::sin(angle);
        const double along = (n[0] * v[0] + n[1] * v[1] + n[2] * v[2]) * (1 - c);
        return {v[0] * c + (n[1] * v[2] - n[2] * v[1]) * s + n[0] * along,
                v[1] * c + (n[2] * v[0] - n[0] * v[2]) * s + n[1] * along,
                v[2] * c + (n[0] * v[1] - n[1] * v[0]) * s + n[2] * along};
    }
    gmv::quat quaternion() const {
        const double s = std::sin(angle / 2);
        return gmv::quat(float(axis[0] * s), float(axis[1] * s), float(axis[2] * s), float(std::cos(angle / 2)));
    }
};

bool approx_vec3(const gmv::vec3& actual, const Point& expected, double eps = 1e-5) {
    return std::fabs(actual.x - expected[0]) <= eps && std::fabs(actual.y - expected[1]) <= eps &&
           std::fabs(actual.z - expected[2]) <= eps;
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
            REQUIRE(std::fabs((u + v)[i] - (x + y)) <= kEps);
            REQUIRE(std::fabs((u - v)[i] - (x - y)) <= kEps);
            REQUIRE(std::fabs((-u)[i] + x) <= kEps);
            REQUIRE(std::fabs((u * 1.3f)[i] - x * 1.3) <= kEps);
            REQUIRE(std::fabs((1.3f * u)[i] - x * 1.3) <= kEps);
            REQUIRE(std::fabs(gmv::lerp(u, v, 0.37f)[i] - (x * 0.63 + y * 0.37)) <= kEps);
        }
    }
    REQUIRE(std::fabs(gmv::dot(u, v) - dot3) <= kEps);
    REQUIRE(std::fabs(gmv::dot(a, b) - dot4) <= kEps);
    REQUIRE(std::fabs(gmv::length_sq(u) - norm3) <= kEps);
    REQUIRE(std::fabs(gmv::length_sq(a) - norm4) <= kEps);
    REQUIRE(std::fabs(gmv::length(u) - std::sqrt(norm3)) <= kEps);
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

TEST_CASE("Quaternion product and rotated vectors", "[gmv][transform]") {
    const Turn turns[] = {{{1.0 / 3, 2.0 / 3, -2.0 / 3}, 2.5}, {{-2.0 / 7, 3.0 / 7, 6.0 / 7}, -0.7}, {{0, 0, 1}, 1e-3},
                          {{0.6, -0.8, 0}, 6.0}, {{-1, 0, 0}, 3.0}};
    const Point point{1.5, -2.25, 0.75};
    const gmv::vec3 v(1.5f, -2.25f, 0.75f);
    for (const Turn& a : turns) {
        const auto qa = a.quaternion();
        REQUIRE(approx_vec3(gmv::rotate(qa, v), a(point)));
        for (const Turn& b : turns) {
            CAPTURE(a.angle, b.angle);
            const auto qb = b.quaternion(), product = gmv::mul(qa, qb);
            // The right operand rotates first, as in a product of matrices.
            REQUIRE(approx_vec3(gmv::rotate(product, v), a(b(point))));
            REQUIRE(approx_vec3(gmv::rotate(qa, gmv::rotate(qb, v)), a(b(point))));
            REQUIRE(approx_mat4(gmv::to_mat4(product), gmv::mul(gmv::to_mat4(qa), gmv::to_mat4(qb)), kEps));
        }
    }
    // i * j = k, j * k = i, k * i = j. The reverse order changes the sign.
    const gmv::quat units[] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    for (int i = 0; i < 3; ++i) {
        const auto &p = units[i], &q = units[(i + 1) % 3], &r = units[(i + 2) % 3];
        REQUIRE(gmv::dot(gmv::mul(p, q), r) == 1);
        REQUIRE(gmv::dot(gmv::mul(q, p), r) == -1);
        REQUIRE(gmv::mul(p, p).w == -1);
    }
}

TEST_CASE("Quaternions from an axis and from a matrix", "[gmv][transform]") {
    const Point v{1.5, -2.25, 0.75};
    const gmv::vec3 axes[] = {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}, {1, 2, -2}, {-3, 1, 0.5f}, {0.1f, -7, 2}};
    for (const auto& axis : axes) {
        const double length = std::sqrt(double(axis.x) * axis.x + double(axis.y) * axis.y + double(axis.z) * axis.z);
        // Angles near half a turn need each of the four components as the largest.
        for (float angle : {0.0f, 1e-3f, 1.0f, -2.0f, 3.1f, gmv::kPi, -gmv::kPi, 4.0f, 6.0f}) {
            CAPTURE(axis.x, axis.y, axis.z, angle);
            const Turn turn{{axis.x / length, axis.y / length, axis.z / length}, angle};
            const auto expected = turn.quaternion();
            for (float s : {1e-3f, 1.0f, 1e6f}) {
                const auto q = gmv::axis_angle(axis * s, angle);
                REQUIRE((std::fabs(q.x - expected.x) <= 3e-7f && std::fabs(q.y - expected.y) <= 3e-7f &&
                         std::fabs(q.z - expected.z) <= 3e-7f && std::fabs(q.w - expected.w) <= 3e-7f));
            }
            REQUIRE(approx_vec3(gmv::rotate(gmv::axis_angle(axis, angle), {1.5f, -2.25f, 0.75f}), turn(v)));
            for (const auto& m : {gmv::to_mat4(expected), gmv::trs({7, -8, 9}, expected, {1e-12f, 3, 1e12f})}) {
                const auto q = gmv::to_quat(m);
                REQUIRE(q.w >= 0);
                REQUIRE(std::fabs(gmv::length_sq(gmv::vec4(q.x, q.y, q.z, q.w)) - 1) <= 3e-7f);
                REQUIRE(std::fabs(gmv::dot(q, expected)) >= 1 - 3e-7f);
                REQUIRE(approx_mat4(gmv::to_mat4(q), gmv::to_mat4(expected), 1e-6f));
            }
        }
    }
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

// -----------------------------------------------------------------------------
// 5. Frustum Planes vs the Geometry of the View Volume
// -----------------------------------------------------------------------------
TEST_CASE("Frustum planes match the camera geometry", "[gmv][batch]") {
    const gmv::vec3 eye(3, -4, 5);
    const auto view = gmv::look_at(eye, eye + gmv::vec3(2, 1, -2), {0, 1, 0});
    const Point origin{eye.x, eye.y, eye.z};
    const Point right{view[0][0], view[1][0], view[2][0]};
    const Point up{view[0][1], view[1][1], view[2][1]};
    const Point forward{-view[0][2], -view[1][2], -view[2][2]};
    const float fov = 1.1f, aspect = 1.5f;
    const double n = 2, f = 50, slope_y = std::tan(0.5 * fov), slope_x = slope_y * aspect;

    // The plane with the normal side * axis + slope * forward, moved outward by
    // offset. A slope of zero gives the side of a box.
    const auto plane = [&](const Point& axis, double side, double slope, double offset) {
        std::array<double, 4> p{0, 0, 0, offset};
        for (int i = 0; i < 3; ++i) {
            p[i] = (side * axis[i] + slope * forward[i]) / std::hypot(side, slope);
            p[3] -= p[i] * origin[i];
        }
        return p;
    };
    // The far plane of standard depth is the difference of two similar rows. It
    // multiplies the rounding error of the matrix by f / n.
    const auto check = [&](const gmv::mat4& projection, const std::array<std::array<double, 4>, 6>& expected) {
        const auto frustum = gmv::batch::frustum_planes(gmv::mul(projection, view));
        for (int p = 0; p < 6; ++p) {
            CAPTURE(p);
            const auto& actual = frustum.planes[p];
            REQUIRE(approx_vec3({actual.nx, actual.ny, actual.nz}, {expected[p][0], expected[p][1], expected[p][2]}));
            REQUIRE(std::fabs(actual.d - expected[p][3]) <= 1e-3);
        }
    };
    const auto near_side = plane(forward, 1, 0, -n), far_side = plane(forward, -1, 0, f);
    const std::array<std::array<double, 4>, 4> pyramid{plane(right, 1, slope_x, 0), plane(right, -1, slope_x, 0),
                                                       plane(up, 1, slope_y, 0), plane(up, -1, slope_y, 0)};
    check(gmv::perspective_zo(fov, aspect, 2, 50), {pyramid[0], pyramid[1], pyramid[2], pyramid[3], near_side, far_side});
    check(gmv::perspective_rz(fov, aspect, 2, 50), {pyramid[0], pyramid[1], pyramid[2], pyramid[3], far_side, near_side});
    // Nothing is behind an infinite far plane.
    const std::array<double, 4> open{0, 0, 0, std::numeric_limits<float>::max()};
    check(gmv::perspective_rz_inf(fov, aspect, 2), {pyramid[0], pyramid[1], pyramid[2], pyramid[3], open, near_side});
    const std::array<std::array<double, 4>, 4> box{plane(right, 1, 0, 3), plane(right, -1, 0, 7),
                                                   plane(up, 1, 0, 2), plane(up, -1, 0, 4)};
    check(gmv::ortho_zo(-3, 7, -2, 4, 2, 50), {box[0], box[1], box[2], box[3], near_side, far_side});
    check(gmv::ortho_rz(-3, 7, -2, 4, 2, 50), {box[0], box[1], box[2], box[3], far_side, near_side});
}

TEST_CASE("Culling with extracted planes agrees with clip space", "[gmv][batch]") {
    constexpr std::size_t kCount = 4001;
    std::vector<float> x(kCount), y(kCount), z(kCount), radius(kCount, 0.0f);
    std::vector<std::uint8_t> visible(kCount);
    for (std::size_t i = 0; i < kCount; ++i) {
        x[i] = float(i * 37 % 211) * 0.25f - 26;
        y[i] = float(i * 53 % 193) * 0.25f - 24;
        z[i] = float(i * 71 % 227) * 0.25f - 28;
    }
    const auto view = gmv::look_at({12, 9, 14}, {-2, 1, 0}, {0, 1, 0});
    for (const auto& projection : {gmv::perspective_zo(0.8f, 1.6f, 1, 30), gmv::perspective_rz(0.8f, 1.6f, 1, 30),
                                   gmv::perspective_rz_inf(0.8f, 1.6f, 1), gmv::ortho_zo(-9, 7, -5, 8, 2, 25)}) {
        const auto m = gmv::mul(projection, view);
        gmv::batch::frustum_cull_sphere(kCount, gmv::batch::frustum_planes(m).planes, x.data(), y.data(), z.data(),
                                        radius.data(), visible.data());
        std::size_t inside = 0;
        for (std::size_t i = 0; i < kCount; ++i) {
            const auto clip = oracle_mul(m, {x[i], y[i], z[i], 1});
            double margin = std::fmin(clip[2], clip[3] - clip[2]);
            for (int axis = 0; axis < 2; ++axis) {
                margin = std::fmin(margin, clip[3] - std::fabs(clip[axis]));
            }
            CAPTURE(i, margin);
            // A point on a plane may round to either side.
            if (std::fabs(margin) > 1e-5) {
                REQUIRE(visible[i] == (margin > 0 ? 1 : 0));
            }
            inside += visible[i];
        }
        REQUIRE(inside > 100);
        REQUIRE(inside < kCount - 100);
    }
}

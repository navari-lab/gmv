#include <array>
#include <cmath>
#include <cstring>
#include <limits>

#include <catch2/catch_test_macros.hpp>

#include "gmv/gmv_batch.h"
#include "gmv/gmv_compat.h"

namespace {

constexpr float kMax = std::numeric_limits<float>::max();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

void check_identity(const gmv::mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            REQUIRE(m[c][r] == (r == c ? 1.0f : 0.0f));
        }
    }
}

}  // namespace

TEST_CASE("Column storage and component access", "[gmv][types]") {
    constexpr gmv::vec3 v(3, 4, 5);
    STATIC_REQUIRE(v[2] == 5);
    gmv::mat4 m;
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            m[c][r] = float(c * 4 + r);
        }
    }
    std::array<float, 16> bytes{};
    std::memcpy(bytes.data(), &m, sizeof(m));
    for (int i = 0; i < 16; ++i) {
        REQUIRE(bytes[i] == float(i));
    }
    REQUIRE(gmv::value_ptr(m) == &m[0].x);
    const gmv::quat q(1, 2, 3, 4);
    std::memcpy(bytes.data(), &q, sizeof(q));
    REQUIRE(bytes[0] == 1);
    REQUIRE(bytes[3] == 4);
}

TEST_CASE("Normalization thresholds and overflow", "[gmv][edges]") {
    const gmv::vec3 cutoff(7.63774608e-7f, 2.55069039e-7f, 5.92948652e-7f);
    REQUIRE(gmv::length_sq(cutoff) == gmv::kEpsilonSq);
    REQUIRE(gmv::length_sq(gmv::normalize(cutoff)) == 0.0f);
    REQUIRE(gmv::length_sq(gmv::normalize(gmv::vec4(cutoff, 0))) == 0.0f);
    REQUIRE(gmv::normalize(gmv::quat(cutoff.x, cutoff.y, cutoff.z, 0)).w == 1.0f);
    for (float x : {0.0f, std::numeric_limits<float>::denorm_min(), 1e-6f, kInf, -kInf, kNaN}) {
        CAPTURE(x);
        REQUIRE(gmv::length_sq(gmv::normalize(gmv::vec3(x, 0, 0))) == 0.0f);
        REQUIRE(gmv::length_sq(gmv::normalize(gmv::vec4(0, 0, x, 0))) == 0.0f);
        const auto q = gmv::normalize(gmv::quat(x, 0, 0, 0));
        REQUIRE(q.x == 0.0f);
        REQUIRE(q.w == 1.0f);
    }
    const float above = std::nextafter(1e-6f, kInf);
    REQUIRE(gmv::normalize(gmv::vec3(above, 0, 0)).x == 1.0f);
    REQUIRE(gmv::normalize(gmv::vec4(kMax, kMax, -kMax, kMax)).z == -0.5f);
    REQUIRE(gmv::normalize(gmv::quat(kMax, 0, 0, 0)).x == 1.0f);
    REQUIRE(gmv::normalize(gmv::vec3(kMax, 0, 0)).x == 1.0f);
}

TEST_CASE("Interpolation preserves finite endpoints and midpoint", "[gmv][edges]") {
    const gmv::vec4 a(-kMax, kMax, 2, -3), b(kMax, -kMax, 4, 1);
    const auto midpoint = gmv::lerp(a, b, 0.5f);
    REQUIRE(midpoint.x == 0);
    REQUIRE(midpoint.y == 0);
    REQUIRE(midpoint.z == 3);
    REQUIRE(midpoint.w == -1);
    REQUIRE(gmv::lerp(a, b, 0).x == -kMax);
    REQUIRE(gmv::lerp(a, b, 1).x == kMax);
}

TEST_CASE("Camera fallbacks preserve a right-handed basis", "[gmv][edges]") {
    const gmv::vec3 eye(2, 3, 4);
    check_identity(gmv::look_at(eye, eye, {0, 1, 0}));
    check_identity(gmv::look_at({}, {0, 0, 1e-6f}, {0, 1, 0}));
    check_identity(gmv::look_at(eye, {kNaN, 1, 0}, {0, 1, 0}));
    const auto wide = gmv::look_at({kMax, 0, 0}, {-kMax, 0, 0}, {0, 1, 0});
    REQUIRE(wide[0][2] == 1);
    REQUIRE(wide[3][2] == -kMax);
    REQUIRE(gmv::mul(wide, gmv::vec4(kMax, 0, 0, 1)).z == 0);
    for (const auto f : {gmv::vec3(0, 1, 0), gmv::vec3(0, 0, -1)}) {
        const gmv::vec3 target(eye.x + f.x, eye.y + f.y, eye.z + f.z);
        for (const auto up : {f, gmv::vec3(-f.x, -f.y, -f.z), gmv::vec3{}, gmv::vec3(kInf)}) {
            const auto view = gmv::look_at(eye, target, up);
            REQUIRE(gmv::length_sq(gmv::mul(view, gmv::vec4(eye, 1)) - gmv::vec4(0, 0, 0, 1)) == 0);
            REQUIRE(gmv::mul(view, gmv::vec4(target, 1)).z == -1);
            const auto basis = gmv::mul(view, gmv::transpose(view));
            for (int c = 0; c < 3; ++c) {
                REQUIRE(gmv::length_sq(view[c]) == 1);
                for (int r = 0; r < 3; ++r) {
                    REQUIRE(basis[c][r] - view[3][r] * view[3][c] == (r == c ? 1 : 0));
                }
            }
        }
    }
    const auto near_up = gmv::look_at({}, {0, 1, 0}, {0.01f, 1, 0});
    REQUIRE(near_up[0][0] == 1.0f);
    REQUIRE(std::fabs(gmv::look_at({}, {0, 1, 0}, {0.02f, 1, 0})[2][0] + 1.0f) < 1e-5f);
}

TEST_CASE("Shortest arc at both sides of the interpolation cutoff", "[gmv][edges]") {
    const auto a = gmv::quat::identity();
    for (float cosine : {0.0f, 0.9994f, 0.9995f, 0.9996f, 1.0f}) {
        const auto b = gmv::quat(std::sqrt(1.0f - cosine * cosine), 0, 0, cosine);
        const auto result = gmv::slerp(a, b, 0.25f);
        REQUIRE(std::fabs(gmv::dot(result, result) - 1) < 1e-5f);
        if (cosine > 0.9995f) {
            REQUIRE(result.x == gmv::nlerp(a, b, 0.25f).x);
        } else {
            REQUIRE(std::fabs(result.x - std::sin(std::acos(double(cosine)) * 0.25)) < 1e-4);
        }
        if (cosine > 0) {
            REQUIRE(gmv::slerp(a, {-b.x, 0, 0, -b.w}, 0.25f).x == result.x);
        }
    }
}

TEST_CASE("Projection and inverse intermediate range", "[gmv][edges]") {
    const auto p = gmv::perspective_rz(1, 1, 1e20f, 2e20f);
    REQUIRE(p[3][2] == 2e20f);
    REQUIRE(p[2][2] == 1);
    const auto o = gmv::ortho_zo(kMax, -kMax, -2, 2, -1, 1);
    REQUIRE(o[0][0] < 0);
    REQUIRE(o[3][0] == 0);
    const auto large = gmv::scale({1e20f, 1e20f, 1e20f});
    const auto inverse = gmv::inverse(large);
    REQUIRE(std::fabs(inverse[0][0] * 1e20f - 1) < 1e-5f);
    const float above = std::nextafter(gmv::kEpsilonSq, kInf);
    for (float d : {above, -above}) {
        REQUIRE(std::fabs(gmv::inverse(gmv::scale({d, 1, 1}))[0][0] * d - 1) < 1e-5f);
    }
}

#ifdef NDEBUG
TEST_CASE("Invalid inputs return identity in release builds", "[gmv][edges]") {
    const gmv::mat4 repeated_rows({49, 49, 0, 0}, {1, 1, 0, 0}, {0, 0, 1e10f, 0}, {0, 0, 0, 1});
    check_identity(gmv::inverse(repeated_rows));
    check_identity(gmv::inverse(gmv::transpose(repeated_rows)));
    check_identity(gmv::perspective_zo(std::nextafter(gmv::kPi, 0.0f), kMax, 1, 10));
    check_identity(gmv::perspective_rz(1, 1, std::numeric_limits<float>::denorm_min(), kMax));
    for (float d : {0.0f, gmv::kEpsilonSq, -gmv::kEpsilonSq, kNaN, kInf}) {
        check_identity(gmv::inverse(gmv::scale({d, 1, 1})));
    }
    for (float fov : {0.0f, -1.0f, gmv::kPi, kInf, kNaN, std::numeric_limits<float>::denorm_min()}) {
        check_identity(gmv::perspective_zo(fov, 1, 1, 10));
        check_identity(gmv::perspective_rz(fov, 1, 1, 10));
        check_identity(gmv::perspective_rz_inf(fov, 1, 1));
    }
    for (float invalid : {0.0f, -1.0f, kNaN, kInf}) {
        check_identity(gmv::perspective_zo(1, invalid, 1, 10));
        check_identity(gmv::perspective_rz(1, 1, invalid, 10));
        check_identity(gmv::perspective_rz_inf(1, 1, invalid));
    }
    check_identity(gmv::perspective_zo(1, 1, 1, 1));
    check_identity(gmv::perspective_rz(1, 1, 2, 1));
    check_identity(gmv::ortho_zo(1, 1, 0, 1, 0, 1));
    check_identity(gmv::ortho_rz(0, 1, 1, 1, 0, 1));
    check_identity(gmv::ortho_zo(0, 1, 0, 1, 1, 1));
    check_identity(gmv::ortho_rz(0, 1, 0, 1, 1, kNaN));
}
#endif

TEST_CASE("Batch empty spans, SIMD boundaries and invalid spheres", "[gmv][batch]") {
    using namespace gmv::batch;
    distance_sq(0, nullptr, nullptr, nullptr, 0, 0, 0, nullptr);
    frustum_cull_sphere(0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    trs_update(0, {}, {});
    const Plane planes[6] = {{1, 0, 0, 1}, {-1, 0, 0, 1}, {0, 1, 0, 1},
                             {0, -1, 0, 1}, {0, 0, 1, 1}, {0, 0, -1, 1}};
    std::array<float, kLanes + 1> x{}, y{}, z{}, radius{};
    std::array<std::uint8_t, kLanes + 2> visible{};
    for (float position : {2.0f, std::nextafter(2.0f, kInf), kInf, -kInf, kNaN}) {
        x.fill(position);
        radius.fill(1);
        for (std::size_t count : {std::size_t(1), kLanes - 1, kLanes, kLanes + 1}) {
            visible.fill(7);
            frustum_cull_sphere(count, planes, x.data(), y.data(), z.data(), radius.data(), visible.data());
            for (std::size_t i = 0; i < count; ++i) {
                REQUIRE(visible[i] == (position == 2.0f ? 1 : 0));
            }
            REQUIRE(visible[count] == 7);
        }
    }
    x.fill(0);
    for (float invalid : {-1.0f, kInf, kNaN}) {
        radius.fill(invalid);
        frustum_cull_sphere(kLanes + 1, planes, x.data(), y.data(), z.data(), radius.data(), visible.data());
        for (std::size_t i = 0; i <= kLanes; ++i) {
            REQUIRE(visible[i] == 0);
        }
    }
}

TEST_CASE("Oblique tangency and packed visibility match single-sphere calls", "[gmv][batch][parity]") {
    using namespace gmv::batch;
    // The dot product rounds to -5 before adding d. Adding d first can move
    // a tangent sphere outside on targets that fuse multiply-adds.
    const Plane planes[6] = {{0.6f, 0.8f, 0, 4}, {-0.6f, -0.8f, 0, 8},
                             {0, 1, 0, 8}, {0, -1, 0, 8}, {0, 0, 1, 8}, {0, 0, -1, 8}};
    constexpr std::size_t count = 67;
    std::array<float, count + 1> x{}, y{}, z{}, radius{};
    std::array<std::uint8_t, count + 2> visible{};
    for (unsigned pattern = 0; pattern < 16; ++pattern) {
        visible.fill(9);
        for (std::size_t i = 1; i <= count; ++i) {
            x[i] = -3;
            y[i] = -4;
            radius[i] = (pattern & (1u << ((i - 1) % 4))) ? 1.0f : std::nextafter(1.0f, 0.0f);
        }
        frustum_cull_sphere(count, planes, x.data() + 1, y.data() + 1, z.data() + 1,
                            radius.data() + 1, visible.data() + 1);
        REQUIRE(visible.front() == 9);
        REQUIRE(visible.back() == 9);
        for (std::size_t i = 1; i <= count; ++i) {
            std::uint8_t single = 9;
            frustum_cull_sphere(1, planes, &x[i], &y[i], &z[i], &radius[i], &single);
            REQUIRE(visible[i] == single);
            REQUIRE(visible[i] == (radius[i] == 1.0f ? 1 : 0));
        }
    }
}

TEST_CASE("Offset TRS and distance buffers preserve sentinels", "[gmv][batch][parity]") {
    using namespace gmv::batch;
    constexpr std::size_t capacity = 37;
    std::array<float, capacity> x{}, y{}, z{}, w{}, distances{};
    std::array<std::array<float, capacity>, 12> storage{};
    Affine output{};
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 3; ++r) {
            output.cols[c][r] = storage[3 * c + r].data() + 1;
        }
    }
    for (std::size_t i = 0; i < capacity; ++i) {
        x[i] = float(i) / 64;
        y[i] = -0.25f;
        z[i] = 0.125f;
        w[i] = std::sqrt(1 - x[i] * x[i] - y[i] * y[i] - z[i] * z[i]);
    }
    const Trs in{&z[1], &w[1], &x[1], &x[1], &y[1], &z[1], &w[1], &y[1], &z[1], &w[1]};
    for (std::size_t count = 0; count <= capacity - 2; ++count) {
        distances.fill(-99);
        for (auto& buffer : storage) {
            buffer.fill(-99);
        }
        trs_update(count, in, output);
        distance_sq(count, in.tx, in.ty, in.tz, 1, 2, 3, &distances[1]);
        REQUIRE(distances[0] == -99);
        REQUIRE(distances[count + 1] == -99);
        for (const auto& buffer : storage) {
            REQUIRE(buffer[0] == -99);
            REQUIRE(buffer[count + 1] == -99);
        }
        for (std::size_t j = 1; j <= count; ++j) {
            const auto m = gmv::trs({z[j], w[j], x[j]}, {x[j], y[j], z[j], w[j]}, {y[j], z[j], w[j]});
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 3; ++r) {
                    REQUIRE(std::fabs(storage[3 * c + r][j] - m[c][r]) <= 1e-5f);
                }
            }
            const double dx = z[j] - 1.0, dy = w[j] - 2.0, dz = x[j] - 3.0;
            REQUIRE(std::fabs(distances[j] - (dx * dx + dy * dy + dz * dz)) <= 1e-5);
        }
    }
}

TEST_CASE("General frusta preserve scalar classification for every plane and lane", "[gmv][batch][parity]") {
    using namespace gmv::batch;
    constexpr std::size_t count = 1031;
    std::array<float, count> x{}, y{}, z{}, radius{};
    std::array<std::uint8_t, count + 2> visible{};
    for (std::size_t i = 0; i < count; ++i) {
        x[i] = float(i * 31 % 79) - 39;
        y[i] = float(i * 29 % 67) - 33;
        z[i] = float(i * 17 % 71) - 35;
        radius[i] = float(i % 9) * 0.25f;
    }
    for (int axis = 0; axis < 2; ++axis) {
        Plane planes[6] = {{0.6f, 0.8f, 0, 4}, {-0.8f, 0.6f, 0, 8},
                           {0, 0.8f, 0.6f, 10}, {0, -0.8f, 0.6f, 12},
                           {0, 0, 1, 5}, {0, 0, -1, 7}};
        if (!axis) {
            planes[4] = {0.36f, -0.48f, 0.8f, 5};
            planes[5] = {-0.48f, 0.36f, -0.8f, 7};
        }
        for (std::size_t lane = 0; lane < 16; ++lane) {
            // Interleave tangent, just-outside, invalid and ordinary spheres.
            x[lane] = x[lane + 16] = -3;
            y[lane] = y[lane + 16] = -4;
            z[lane] = z[lane + 16] = 0;
            radius[lane] = 1;
            radius[lane + 16] = std::nextafter(1.0f, 0.0f);
        }
        x[32] = kNaN;
        y[33] = kInf;
        z[34] = -kInf;
        radius[35] = kInf;
        radius[36] = -1;
        radius[37] = kNaN;
        visible.fill(9);
        frustum_cull_sphere(count, planes, x.data(), y.data(), z.data(), radius.data(), &visible[1]);
        REQUIRE(visible.front() == 9);
        REQUIRE(visible.back() == 9);
        for (std::size_t i = 0; i < count; ++i) {
            std::uint8_t scalar = 9;
            frustum_cull_sphere(1, planes, &x[i], &y[i], &z[i], &radius[i], &scalar);
            REQUIRE(visible[i + 1] == scalar);
            if (i < 38) {
                REQUIRE(scalar == (i < 16 ? 1 : 0));
            }
        }
    }
}

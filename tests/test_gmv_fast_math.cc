// Compares the functions in a file with fast math with the ones in this file.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#include <catch2/catch_test_macros.hpp>

#include "gmv_calls.h"

const GmvCalls& fast_math_calls();
void fast_math_constants(gmv::vec3 (&vectors)[2], gmv::quat& rotation, gmv::mat4& view, gmv::vec4& midpoint);

// MSVC compiles the scalar kernels with precise math as well.
#if defined(_MSC_VER) && !defined(__clang__)
#define GMV_TEST_EXACT_SCALAR true
#else
#define GMV_TEST_EXACT_SCALAR false
#endif

namespace {

constexpr float kMax = std::numeric_limits<float>::max();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

// Integers give the same inputs on every platform.
struct Random {
    std::uint32_t state = 1;

    float real(float limit) {
        state = state * 1664525u + 1013904223u;
        return (float(state >> 8) / 8388608.0f - 1.0f) * limit;
    }
    gmv::vec3 vector(float limit) {
        const float x = real(limit), y = real(limit);
        return {x, y, real(limit)};
    }
    gmv::vec4 vector4(float limit) {
        const gmv::vec3 v = vector(limit);
        return {v, real(limit)};
    }
    gmv::quat rotation() {
        const gmv::vec4 v = vector4(1);
        return gmv::normalize(gmv::quat(v.x, v.y, v.z, v.w));
    }
};

template <typename T>
std::array<float, sizeof(T) / sizeof(float)> floats(const T& value) {
    std::array<float, sizeof(T) / sizeof(float)> result;
    std::memcpy(result.data(), &value, sizeof(value));
    return result;
}

// Fast math may change the last bits, so allow an error relative to scale.
template <typename T>
bool close(const T& fast, const T& precise, float scale = 1) {
    const auto a = floats(fast), b = floats(precise);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!(std::fabs(a[i] - b[i]) <= 1e-6f * scale)) {
            return false;
        }
    }
    return true;
}

// Fast math must choose the fallback for the same inputs.
template <typename T>
bool same_choice(const T& fast, const T& precise, const T& fallback, float scale = 1) {
    return floats(precise) == floats(fallback) ? floats(fast) == floats(fallback) : close(fast, precise, scale);
}

}  // namespace

TEST_CASE("Fast math keeps ordinary results within rounding", "[gmv][fast]") {
    const GmvCalls precise = make_gmv_calls();
    const GmvCalls& fast = fast_math_calls();
    REQUIRE(fast.fast_math);
    REQUIRE_FALSE(precise.fast_math);

    Random random;
    for (int trial = 0; trial < 1000; ++trial) {
        CAPTURE(trial);
        const auto a = random.vector4(8), b = random.vector4(8);
        const auto u = random.vector(8), v = random.vector(8);
        const auto p = random.rotation(), q = random.rotation();
        const float t = random.real(0.5f) + 0.5f;
        REQUIRE(close(fast.add4(a, b), precise.add4(a, b), 8));
        REQUIRE(close(fast.subtract4(a, b), precise.subtract4(a, b), 8));
        REQUIRE(close(fast.multiply4(a, t), precise.multiply4(a, t), 8));
        REQUIRE(close(fast.negate4(a), precise.negate4(a)));
        REQUIRE(close(fast.dot4(a, b), precise.dot4(a, b), 256));
        REQUIRE(close(fast.length4(a), precise.length4(a), 16));
        REQUIRE(close(fast.normalize4(a), precise.normalize4(a)));
        REQUIRE(close(fast.lerp(a, b, t), precise.lerp(a, b, t), 16));
        REQUIRE(close(fast.add3(u, v), precise.add3(u, v), 8));
        REQUIRE(close(fast.subtract3(u, v), precise.subtract3(u, v), 8));
        REQUIRE(close(fast.multiply3(u, t), precise.multiply3(u, t), 8));
        REQUIRE(close(fast.negate3(u), precise.negate3(u)));
        REQUIRE(close(fast.dot3(u, v), precise.dot3(u, v), 192));
        REQUIRE(close(fast.length3(u), precise.length3(u), 16));
        REQUIRE(close(fast.cross(u, v), precise.cross(u, v), 128));
        REQUIRE(close(fast.normalize3(u), precise.normalize3(u)));
        REQUIRE(close(fast.lerp3(u, v, t), precise.lerp3(u, v, t), 16));
        REQUIRE(close(fast.dot_quat(p, q), precise.dot_quat(p, q)));
        REQUIRE(close(fast.normalize_quat({a.x, a.y, a.z, a.w}), precise.normalize_quat({a.x, a.y, a.z, a.w})));
        REQUIRE(close(fast.conjugate(p), precise.conjugate(p)));
        REQUIRE(close(fast.multiply_quat(p, q), precise.multiply_quat(p, q)));
        REQUIRE(close(fast.rotate(p, u), precise.rotate(p, u), 16));
        REQUIRE(close(fast.axis_angle(u, t), precise.axis_angle(u, t)));
        REQUIRE(close(fast.to_quat(precise.to_mat4(p)), precise.to_quat(precise.to_mat4(p))));
        REQUIRE(close(fast.nlerp(p, q, t), precise.nlerp(p, q, t), 100));
        REQUIRE(close(fast.slerp(p, q, t), precise.slerp(p, q, t), 100));

        const auto m = precise.trs(u, p, {t + 0.5f, 2, -t - 1});
        const auto n = precise.trs(v, q, {-3, t + 1, 1});
        REQUIRE(close(fast.trs(u, p, {t + 0.5f, 2, -t - 1}), m, 4));
        REQUIRE(close(fast.to_mat4(p), precise.to_mat4(p), 4));
        REQUIRE(close(fast.translate(u), precise.translate(u)));
        REQUIRE(close(fast.scale(u), precise.scale(u)));
        REQUIRE(close(fast.transpose(m), precise.transpose(m)));
        REQUIRE(close(fast.multiply_vector(m, a), precise.multiply_vector(m, a), 128));
        REQUIRE(close(fast.multiply_matrix(m, n), precise.multiply_matrix(m, n), 128));
        REQUIRE(close(fast.look_at(u, v, {0, 1, 0}), precise.look_at(u, v, {0, 1, 0}), 100));
        REQUIRE(close(fast.frustum_planes(n), precise.frustum_planes(n), 16));
        const auto inverse = fast.inverse(m);
        REQUIRE(close(inverse, precise.inverse(m), 32));
        for (int c = 0; c < 4; ++c) {
            REQUIRE(inverse[c][3] == (c == 3 ? 1.0f : 0.0f));
            REQUIRE_FALSE(std::signbit(inverse[c][3]));
        }
    }
}

TEST_CASE("Fast math keeps every fallback", "[gmv][fast]") {
    const GmvCalls precise = make_gmv_calls();
    const GmvCalls& fast = fast_math_calls();
    const auto identity = gmv::mat4::identity();
    constexpr std::array<float, 14> values{0.0f, -0.0f, 1e-7f, 1.0f, -2.5f, 1e18f, 0x1p63f, kMax, -kMax,
                                           std::numeric_limits<float>::denorm_min(), kInf, -kInf, kNaN, -kNaN};
    const gmv::quat q(0.5f, -0.5f, 0.5f, 0.5f);
    for (float x : values) {
        for (float y : values) {
            CAPTURE(x, y);
            for (float t : {0.0f, 0.25f, 0.5f, 1.0f}) {
                if (std::isfinite(x) && std::isfinite(y)) {
                    const gmv::vec4 a(x, -x, 1, y), b(y, 2, -y, -y);
                    REQUIRE(close(fast.lerp(a, b, t), precise.lerp(a, b, t),
                                  std::max({2.0f, std::fabs(x), std::fabs(y)})));
                }
            }
            if (std::isfinite(x) && std::isfinite(y)) {
                // Open, closed and remote sides, next to ordinary ones
                const gmv::mat4 m({x, y, 0, 0}, {}, {0, 0, x, 0}, {y, -y, -1, 1});
                const auto a = fast.frustum_planes(m), b = precise.frustum_planes(m);
                for (int p = 0; p < 6; ++p) {
                    CAPTURE(p);
                    const auto &c = a.planes[p], &d = b.planes[p];
                    REQUIRE(close(gmv::vec3(c.nx, c.ny, c.nz), gmv::vec3(d.nx, d.ny, d.nz)));
                    REQUIRE(close(c.d, d.d, std::fabs(d.d)));
                }
            }
            for (float z : values) {
                CAPTURE(z);
                const gmv::vec3 v(x, y, z);
                REQUIRE(close(fast.axis_angle(v, 1), precise.axis_angle(v, 1)));
                REQUIRE(close(fast.axis_angle({1, 2, 3}, x), precise.axis_angle({1, 2, 3}, x)));
#ifdef NDEBUG
                REQUIRE(close(fast.to_quat(gmv::scale(v)), precise.to_quat(gmv::scale(v))));
#endif
                REQUIRE(same_choice(fast.normalize3(v), precise.normalize3(v), {}));
                REQUIRE(same_choice(fast.normalize4({v, z}), precise.normalize4({v, z}), {}));
                REQUIRE(same_choice(fast.normalize_quat({x, y, z, 0}), precise.normalize_quat({x, y, z, 0}),
                                    gmv::quat::identity()));
                const gmv::vec3 other(1, -2, 3), up(0, 1, 0);
                const float distance = std::fabs(x) + std::fabs(y) + std::fabs(z) + 4;
                REQUIRE(same_choice(fast.look_at(v, other, up), precise.look_at(v, other, up), identity, distance));
                REQUIRE(same_choice(fast.look_at(other, v, up), precise.look_at(other, v, up), identity, 4));
                REQUIRE(same_choice(fast.look_at(other, {}, v), precise.look_at(other, {}, v), identity, 4));
            }
        }
        if (!std::isfinite(x)) {
            for (const auto& blend : {fast.slerp, fast.nlerp}) {
                REQUIRE(floats(blend(q, gmv::quat::identity(), x)) == floats(gmv::quat::identity()));
                REQUIRE(floats(blend(q, {0, 0, x, 1}, 0.5f)) == floats(gmv::quat::identity()));
                REQUIRE(floats(blend({x, 0, 0, 1}, q, 0.5f)) == floats(gmv::quat::identity()));
            }
        }
    }
    REQUIRE(fast.look_at({kMax, 0, 0}, {-kMax, 0, 0}, {0, 1, 0})[3][2] == -kMax);
    for (float t : {2.2e38f, -2.2e38f, kMax, -kMax}) {
        REQUIRE(floats(fast.slerp(gmv::quat::identity(), {0, 0, 1, 0}, t)) == floats(gmv::quat::identity()));
    }
    // An estimated square root is zero if the squared length is subnormal.
    for (float x : {1e-22f, 3e-20f, 1e-19f, 0.7f, 1e18f}) {
        CAPTURE(x);
        REQUIRE(close(fast.length4({x, 0, 0, 0}), precise.length4({x, 0, 0, 0}), x));
        REQUIRE(close(fast.length3({x, 0, 0}), precise.length3({x, 0, 0}), x));
    }

    gmv::vec3 vectors[2];
    gmv::quat rotation;
    gmv::mat4 view;
    gmv::vec4 midpoint;
    fast_math_constants(vectors, rotation, view, midpoint);
    REQUIRE(floats(vectors[0]) == floats(gmv::vec3{}));
    REQUIRE(floats(vectors[1]) == floats(gmv::vec3(0, -1, 0)));
    REQUIRE(floats(rotation) == floats(gmv::quat::identity()));
    REQUIRE(view[3][2] == -kMax);
    REQUIRE(floats(midpoint) == floats(gmv::vec4(0, 0, 3, 1)));
}

#ifdef NDEBUG
TEST_CASE("Fast math rejects the same matrices and projections", "[gmv][fast]") {
    const GmvCalls precise = make_gmv_calls();
    const GmvCalls& fast = fast_math_calls();
    const auto identity = gmv::mat4::identity();
    const auto valid = precise.trs({1, 2, 3}, {0.5f, -0.5f, 0.5f, 0.5f}, {1, 2, 3});
    for (float invalid : {kNaN, -kNaN, kInf, -kInf}) {
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                auto m = valid;
                m[c][r] = invalid;
                REQUIRE(floats(fast.inverse(m)) == floats(identity));
                REQUIRE(floats(fast.frustum_planes(m)) == floats(precise.frustum_planes(m)));
            }
        }
    }
    for (float limit : {kNaN, -kNaN, kInf, -kInf}) {
        REQUIRE(floats(fast.inverse_above(valid, limit)) == floats(identity));
    }
    for (float limit : {0.0f, -0.0f, -1.0f, -kMax}) {
        REQUIRE(floats(fast.inverse_above(valid, limit)) == floats(fast.inverse(valid)));
    }
    Random random;
    int rejected = 0;
    for (int trial = 0; trial < 2000; ++trial) {
        // Small integers have exact minors. Each row and matrix gets its own scale.
        gmv::mat4 m;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                const float value = trial % 2 != 0 && c == 3 ? m[0][r] - 2 * m[2][r] : std::floor(random.real(9));
                m[c][r] = c == 3 && trial % 2 != 0 ? value : std::ldexp(value, 8 * r - 40 * (trial % 3));
            }
        }
        CAPTURE(trial);
        const auto expected = precise.inverse(m);
        float magnitude = 0;
        for (float entry : floats(expected)) {
            magnitude = std::fmax(magnitude, std::fabs(entry));
        }
        REQUIRE(same_choice(fast.inverse(m), expected, identity, magnitude));
        const auto limited = precise.inverse_above(m, gmv::kEpsilonSq);
        rejected += floats(limited) != floats(expected);
        REQUIRE(same_choice(fast.inverse_above(m, gmv::kEpsilonSq), limited, identity, magnitude));
    }
    REQUIRE(rejected > 500);

    constexpr float tiny = std::numeric_limits<float>::denorm_min();
    constexpr std::array<float, 12> values{0.0f, -1.0f, 1.0f, 3.0f, gmv::kEpsilon, 1e-30f, tiny, kMax, -kMax, kInf, -kInf, kNaN};
    const float widest = std::nextafter(gmv::kPi, 0.0f);
    const auto check = [&](const gmv::mat4& a, const gmv::mat4& b) {
        if (floats(b) == floats(identity)) {
            return floats(a) == floats(identity);
        }
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                if (!close(a[c][r], b[c][r], std::fabs(b[c][r]))) {
                    return false;
                }
            }
        }
        return true;
    };
    for (float a : values) {
        for (float b : values) {
            for (float c : values) {
                CAPTURE(a, b, c);
                for (float fov : {a, widest, gmv::kPi}) {
                    REQUIRE(check(fast.perspective_zo(fov, 1, b, c), precise.perspective_zo(fov, 1, b, c)));
                    REQUIRE(check(fast.perspective_rz(fov, c, b, 10), precise.perspective_rz(fov, c, b, 10)));
                    REQUIRE(check(fast.perspective_rz_inf(fov, b, c), precise.perspective_rz_inf(fov, b, c)));
                }
                REQUIRE(check(fast.ortho_zo(a, b, -1, 1, 0, c), precise.ortho_zo(a, b, -1, 1, 0, c)));
                REQUIRE(check(fast.ortho_rz(-1, 1, a, b, c, 2), precise.ortho_rz(-1, 1, a, b, c, 2)));
            }
        }
    }
}
#endif

TEST_CASE("Fast math keeps the batch results", "[gmv][batch][fast]") {
    const GmvCalls precise = make_gmv_calls();
    const GmvCalls& fast = fast_math_calls();
    constexpr std::size_t count = 259;
    std::array<std::array<float, count>, 10> in;
    Random random;
    for (auto& column : in) {
        for (float& value : column) {
            value = random.real(8);
        }
    }
    const gmv::batch::Trs input{in[0].data(), in[1].data(), in[2].data(), in[3].data(), in[4].data(),
                                in[5].data(), in[6].data(), in[7].data(), in[8].data(), in[9].data()};
    using Matrices = std::array<std::array<float, count>, 12>;
    const auto transform = [&](const GmvCalls& calls, std::size_t n) {
        Matrices matrices{};
        gmv::batch::Affine output{};
        for (int i = 0; i < 12; ++i) {
            output.cols[i / 3][i % 3] = matrices[i].data();
        }
        calls.trs_update(n, input, output);
        return matrices;
    };
    // The compiler may fuse and reorder the loops of a scalar build. The kernels
    // of a SIMD build and of MSVC return the same bits as with precise math.
    constexpr bool exact = gmv::kUseSimd || GMV_TEST_EXACT_SCALAR;
    for (std::size_t n : {std::size_t(1), gmv::batch::kLanes, count}) {
        CAPTURE(n);
        std::array<float, count> a{}, b{};
        fast.distance_sq(n, input.tx, input.ty, input.tz, 1.1f, -2.3f, 3.7f, a.data());
        precise.distance_sq(n, input.tx, input.ty, input.tz, 1.1f, -2.3f, 3.7f, b.data());
        REQUIRE((exact ? a == b : close(a, b, 512)));
        const Matrices c = transform(fast, n), d = transform(precise, n);
        REQUIRE((exact ? c == d : close(c, d, 4096)));
    }

    constexpr std::array<float, 8> special{kNaN, -kNaN, kInf, -kInf, -1.0f, -0.0f, kMax, 0.0f};
    for (std::size_t i = 0; i < 4 * special.size(); ++i) {
        // Each invalid value visits every column, in lanes and in the remainder.
        in[i / special.size()][3 * i] = special[i % special.size()];
        in[i / special.size()][count - 1 - i % 3] = special[i % special.size()];
    }
    for (std::size_t i = 0; i < 8; ++i) {
        // The sum of two huge products overflows to either infinity.
        const std::size_t entity = 154 + 7 * i;
        in[i / 4][entity] = i % 2 != 0 ? -kMax : kMax;
        in[i / 4 + 1][entity] = i % 4 < 2 ? in[i / 4][entity] : -in[i / 4][entity];
        in[3][entity] = 1;
    }
    using Plane = gmv::batch::Plane;
    const std::array<std::array<Plane, 6>, 3> frusta{{
        {{{1, 0, 0, 6}, {-1, 0, 0, 6}, {0, 1, 0, 6}, {0, -1, 0, 6}, {0, 0, 1, 6}, {0, 0, -1, 6}}},
        {{{0.6f, 0.8f, 0, 6}, {-0.6f, -0.8f, 0, 6}, {0, 0.8f, 0.6f, 6}, {0, -0.8f, -0.6f, 6}, {0, 0, 1, 6}, {0, 0, -1, 6}}},
        {{{0.6f, 0.8f, 0, 6}, {-0.8f, 0.6f, 0, 6}, {0, 0.8f, 0.6f, 6}, {0, -0.8f, 0.6f, 6}, {0.36f, -0.48f, 0.8f, 6},
          {-0.48f, 0.36f, -0.8f, 6}}}}};
    const auto check = [&](const std::array<Plane, 6>& planes, bool hidden) {
        std::array<std::uint8_t, count + 1> a, b;
        a.fill(9);
        b.fill(9);
        fast.frustum_cull_sphere(count, planes.data(), in[0].data(), in[1].data(), in[2].data(), in[3].data(), a.data());
        precise.frustum_cull_sphere(count, planes.data(), in[0].data(), in[1].data(), in[2].data(), in[3].data(), b.data());
        REQUIRE(a == b);
        REQUIRE(a.back() == 9);
        REQUIRE((std::count(a.begin(), a.end(), 1) == 0) == hidden);
        for (std::size_t i = 0; i < count; i += 7) {
            fast.frustum_cull_sphere(1, planes.data(), &in[0][i], &in[1][i], &in[2][i], &in[3][i], a.data());
            REQUIRE(a[0] == b[i]);
        }
    };
    for (const auto& frustum : frusta) {
        check(frustum, false);
        for (int p = 0; p < 6; ++p) {
            CAPTURE(p);
            for (float d : {kInf, kNaN, -kNaN, -kInf}) {
                auto planes = frustum;
                planes[p].d = d;
                check(planes, d != kInf);
            }
            auto planes = frustum;
            planes[p].ny = kNaN;
            check(planes, true);
        }
        auto open = frustum;
        for (Plane& plane : open) {
            plane.d = kInf;
        }
        check(open, false);
    }
    fast.distance_sq(0, nullptr, nullptr, nullptr, 0, 0, 0, nullptr);
    fast.frustum_cull_sphere(0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    fast.trs_update(0, {}, {});
}

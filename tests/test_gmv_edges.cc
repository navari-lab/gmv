#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

// The headers must also compile after <windows.h>, which defines these macros.
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define near
#define far
#include "gmv/gmv_batch.h"
#include "gmv/gmv_compat.h"
#if !defined(min) || !defined(max)
#error "The headers must leave the macros of the including file alone"
#endif
#undef min
#undef max
#undef near
#undef far

#ifdef GMV_EXPECTED_BACKEND
static_assert(std::string_view(xsimd::default_arch::name()) == GMV_EXPECTED_BACKEND,
              "The ISA profile selected another backend");
#endif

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

// Compares inverse(m) * m with the identity, relative to the terms of each sum.
void check_inverse(const gmv::mat4& m) {
    const auto inverse = gmv::inverse(m);
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            double sum = 0, magnitude = 0;
            for (int k = 0; k < 4; ++k) {
                const double term = double(inverse[k][r]) * m[c][k];
                sum += term;
                magnitude += std::fabs(term);
            }
            REQUIRE(std::fabs(sum - (r == c)) <= 1e-7 * magnitude);
        }
    }
}

// Deterministic values in [-limit, limit) with 24 significant bits, so every
// platform starts from the same exact floats.
struct Random {
    std::uint32_t state = 1;

    std::uint32_t next() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
    int integer(int limit) { return int(next() % unsigned(2 * limit + 1)) - limit; }
    float real(float limit) { return (float(next()) / 8388608.0f - 1.0f) * limit; }
    gmv::vec3 vector(float limit) {
        const float x = real(limit), y = real(limit);
        return {x, y, real(limit)};
    }
    gmv::quat rotation() {
        const auto v = vector(1);
        return gmv::normalize(gmv::quat(v.x, v.y, v.z, real(1)));
    }
};

// FNV-1a over the float bits, low byte first on every host.
struct Hash {
    std::uint32_t value = 2166136261u;

    void byte(std::uint32_t v) { value = (value ^ v) * 16777619u; }
    void real(float v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, sizeof(bits));
        for (int shift = 0; shift < 32; shift += 8) {
            byte((bits >> shift) & 255u);
        }
    }
};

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

TEST_CASE("Normalization gives the same direction at every scale", "[gmv][edges]") {
    // The squared length is exact and overflows float from 2^61 upward.
    for (int e = -20; e <= 124; ++e) {
        CAPTURE(e);
        const float k = std::ldexp(1.0f, e);
        const auto v = gmv::normalize(gmv::vec3(3 * k, -4 * k, 12 * k));
        REQUIRE(v.x == 3 * (1.0f / 13));
        REQUIRE(v.y == -4 * (1.0f / 13));
        REQUIRE(v.z == 12 * (1.0f / 13));
        REQUIRE(gmv::normalize(gmv::vec4(3 * k, -4 * k, 12 * k, 0)).z == v.z);
        REQUIRE(gmv::normalize(gmv::quat(3 * k, -4 * k, 0, 12 * k)).w == v.z);
    }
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
    const gmv::vec3 u(-kMax, 2, 0.1f), v(kMax, 4, 0.3f);
    REQUIRE(gmv::lerp(u, v, 0.5f).x == 0);
    REQUIRE(gmv::lerp(u, v, 0.5f).y == 3);
    REQUIRE(gmv::length_sq(gmv::lerp(u, v, 0) - u) == 0);
    REQUIRE(gmv::length_sq(gmv::lerp(u, v, 1) - v) == 0);
}

TEST_CASE("Quaternion product and rotation at their limits", "[gmv][edges]") {
    const auto identity = gmv::quat::identity();
    const auto same = [](const gmv::quat& p, const gmv::quat& q) {
        return p.x == q.x && p.y == q.y && p.z == q.z && p.w == q.w;
    };
    Random random;
    gmv::quat chain;
    for (int trial = 0; trial < 2000; ++trial) {
        CAPTURE(trial);
        const auto p = random.rotation(), q = random.rotation();
        const auto v = random.vector(kMax / 4);
        // The identity changes nothing, not even the last bit.
        REQUIRE(same(gmv::mul(identity, q), q));
        REQUIRE(same(gmv::mul(q, identity), q));
        REQUIRE(gmv::length_sq(gmv::rotate(identity, v) - v) == 0);
        const auto undone = gmv::mul(gmv::conjugate(q), q);
        REQUIRE((undone.x == 0 && undone.y == 0 && undone.z == 0));
        REQUIRE(std::fabs(undone.w - 1) <= 4e-7f);
        // Both signs of a quaternion turn a vector the same way.
        REQUIRE(gmv::length_sq(gmv::rotate({-q.x, -q.y, -q.z, -q.w}, v) - gmv::rotate(q, v)) == 0);

        const auto product = gmv::mul(p, q);
        const double expected[] = {double(p.w) * q.x + double(p.x) * q.w + double(p.y) * q.z - double(p.z) * q.y,
                                   double(p.w) * q.y + double(p.y) * q.w + double(p.z) * q.x - double(p.x) * q.z,
                                   double(p.w) * q.z + double(p.z) * q.w + double(p.x) * q.y - double(p.y) * q.x,
                                   double(p.w) * q.w - double(p.x) * q.x - double(p.y) * q.y - double(p.z) * q.z};
        const float actual[] = {product.x, product.y, product.z, product.w};
        for (int i = 0; i < 4; ++i) {
            REQUIRE(std::fabs(actual[i] - expected[i]) <= 1.8e-7);
        }
        chain = gmv::mul(chain, q);

        // A quarter of the largest float leaves room for the longest intermediate.
        const auto turned = gmv::rotate(q, v);
        const auto by_matrix = gmv::mul(gmv::to_mat4(q), gmv::vec4(v, 0));
        for (int i = 0; i < 3; ++i) {
            REQUIRE(std::fabs(turned[i] - by_matrix[i]) <= 1e-6f * (kMax / 4));
        }
    }
    // Rounding changes the length by less than 4e-7 per product.
    REQUIRE(std::fabs(gmv::dot(chain, chain) - 1) < 2000 * 8e-7f);
}

TEST_CASE("Quaternion builders at their limits", "[gmv][edges]") {
    const auto is = [](const gmv::quat& q, float x, float y, float z, float w) {
        return q.x == x && q.y == y && q.z == z && q.w == w;
    };
    const gmv::vec3 up(0, 1, 0);
    // No usable axis or angle
    for (const gmv::vec3& axis : {gmv::vec3(0.0f), gmv::vec3(1e-7f, 0, 0), gmv::vec3(kNaN, 1, 0), gmv::vec3(1, kInf, 0)}) {
        REQUIRE(is(gmv::axis_angle(axis, 1), 0, 0, 0, 1));
    }
    for (float angle : {kNaN, kInf, -kInf, 0.0f}) {
        REQUIRE(is(gmv::axis_angle(up, angle), 0, 0, 0, 1));
    }
    const auto widest = gmv::axis_angle({kMax, -kMax, kMax}, kMax);
    REQUIRE(std::fabs(gmv::dot(widest, widest) - 1) <= 4e-7f);
    // A whole turn gives the other sign of the identity.
    REQUIRE(gmv::axis_angle(up, gmv::kTwoPi).w == -1);

    REQUIRE(is(gmv::to_quat(gmv::mat4::identity()), 0, 0, 0, 1));
    // Two negative scales are half a turn, not a mirror image.
    REQUIRE(is(gmv::to_quat(gmv::scale({3, -2, -1})), 1, 0, 0, 0));
    REQUIRE(is(gmv::to_quat(gmv::scale({-kMax, 0x1p-126f, -1})), 0, 1, 0, 0));
    REQUIRE(is(gmv::to_quat(gmv::scale({-1, -1, 1})), 0, 0, 1, 0));
    // The function reads only the upper three rows of the first three columns.
    auto m = gmv::mat4::identity();
    m[3] = {kNaN, kInf, 0, 0};
    m[0].w = kNaN;
    REQUIRE(is(gmv::to_quat(m), 0, 0, 0, 1));
    Random random;
    for (int trial = 0; trial < 2000; ++trial) {
        CAPTURE(trial);
        const auto q = random.rotation();
        REQUIRE(std::fabs(gmv::dot(gmv::to_quat(gmv::to_mat4(q)), q)) >= 1 - 3e-7f);
    }
#ifdef NDEBUG
    for (const gmv::vec3& s : {gmv::vec3(-1, 1, 1), gmv::vec3(-1), gmv::vec3(1, 0, 1), gmv::vec3(0.0f), gmv::vec3(1, kNaN, 1),
                               gmv::vec3(kInf, 1, 1)}) {
        REQUIRE(is(gmv::to_quat(gmv::scale(s)), 0, 0, 0, 1));
    }
    REQUIRE(is(gmv::to_quat(gmv::mat4({1, 2, 3, 0}, {1, 2, 3, 0}, {0, 0, 1, 0}, {0, 0, 0, 1})), 0, 0, 0, 1));
#endif
}

TEST_CASE("Frustum planes at their limits", "[gmv][batch][edges]") {
    using gmv::batch::Frustum;
    using gmv::batch::Plane;
    const auto check = [](const Frustum& frustum, const Plane (&expected)[6]) {
        for (int p = 0; p < 6; ++p) {
            CAPTURE(p);
            const Plane& a = frustum.planes[p];
            const Plane& b = expected[p];
            REQUIRE((a.nx == b.nx && a.ny == b.ny && a.nz == b.nz && a.d == b.d));
        }
    };
    const Plane open{0, 0, 0, kMax}, closed{0, 0, 0, -kMax};
    // Orthographic volumes give exact axes, in the order of the fast culling path.
    check(gmv::batch::frustum_planes(gmv::ortho_rz(-2, 6, -1, 3, 1, 9)),
          {{1, 0, 0, 2}, {-1, 0, 0, 6}, {0, 1, 0, 1}, {0, -1, 0, 3}, {0, 0, 1, 9}, {0, 0, -1, -1}});
    check(gmv::batch::frustum_planes(gmv::mat4::identity()),
          {{1, 0, 0, 1}, {-1, 0, 0, 1}, {0, 1, 0, 1}, {0, -1, 0, 1}, {0, 0, 1, 0}, {0, 0, -1, 1}});
    // Without a normal, the constant alone opens or closes a side.
    check(gmv::batch::frustum_planes(gmv::mat4::zero()), {open, open, open, open, open, open});
    gmv::mat4 m = gmv::mat4::zero();
    m[3] = {-2, 1, -1, 1};
    check(gmv::batch::frustum_planes(m), {closed, open, open, open, closed, open});
    // Offsets beyond the float range end at the largest float.
    m = gmv::mat4::zero();
    m[0] = {1e-20f, -1e-20f, 1e-20f, 0};
    m[3] = {1e20f, 1e20f, -1e20f, 0};
    check(gmv::batch::frustum_planes(m),
          {{1, 0, 0, kMax}, {-1, 0, 0, -kMax}, {-1, 0, 0, kMax}, {1, 0, 0, -kMax}, {1, 0, 0, -kMax}, {-1, 0, 0, kMax}});
    m[0] = m[1] = m[2] = m[3] = {kMax, -kMax, kMax, kMax};
    const auto widest = gmv::batch::frustum_planes(m);
    REQUIRE(widest.planes[0].nx == widest.planes[4].nz);
    REQUIRE(std::fabs(widest.planes[0].nx - std::sqrt(1.0f / 3)) < 1e-7f);
    REQUIRE(widest.planes[1].d == kMax);

    Random random;
    for (int trial = 0; trial < 500; ++trial) {
        CAPTURE(trial);
        const auto eye = random.vector(100), forward = random.vector(1), up = random.vector(1);
        const auto view = gmv::look_at(eye, eye + forward, up);
        const auto box = gmv::batch::frustum_planes(gmv::mul(gmv::ortho_rz(-9, 7, -5, 8, 1, 30), view));
        for (int p = 0; p < 6; p += 2) {
            CAPTURE(p);
            // Opposite sides negate exactly, so culling can pair them.
            const Plane &a = box.planes[p], &b = box.planes[p + 1];
            REQUIRE((a.nx == -b.nx && a.ny == -b.ny && a.nz == -b.nz));
            REQUIRE(std::fabs(double(a.nx) * a.nx + double(a.ny) * a.ny + double(a.nz) * a.nz - 1) < 2e-7);
        }
        // The view matrix keeps the infinite far side open, and a common factor
        // of all elements describes the same volume.
        auto camera = gmv::mul(gmv::perspective_rz_inf(1, 1.5f, 0.1f), view);
        const auto frustum = gmv::batch::frustum_planes(camera);
        const auto& sides = frustum.planes;
        check(frustum, {sides[0], sides[1], sides[2], sides[3], open, sides[5]});
        const float factor = std::ldexp(1.0f, random.integer(60));
        for (auto& column : camera.cols) {
            column = column * factor;
        }
        check(gmv::batch::frustum_planes(camera), sides);
    }
}

TEST_CASE("Camera fallbacks preserve a right-handed basis", "[gmv][edges]") {
    const gmv::vec3 eye(2, 3, 4);
    check_identity(gmv::look_at(eye, eye, {0, 1, 0}));
    check_identity(gmv::look_at({}, {0, 0, 1e-6f}, {0, 1, 0}));
    check_identity(gmv::look_at(eye, {kNaN, 1, 0}, {0, 1, 0}));
    check_identity(gmv::look_at({kInf, 0, 0}, eye, {0, 1, 0}));
    // The eye is finite, but its distance along the view axis exceeds float.
    check_identity(gmv::look_at({kMax, kMax, kMax}, {}, {0, 1, 0}));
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

TEST_CASE("Quaternion interpolation outside the usual range", "[gmv][edges]") {
    const auto a = gmv::quat::identity();
    const float half = std::sqrt(0.5f);
    const gmv::quat quarter_turn(0, half, 0, half);
    // Weights are not clamped. Two quarter turns make a half turn.
    REQUIRE(std::fabs(gmv::slerp(a, quarter_turn, 2).y - 1) < 1e-5f);
    REQUIRE(std::fabs(gmv::slerp(a, quarter_turn, -1).y + half) < 1e-5f);
    for (float t : {0.0f, 0.3f, 1.0f}) {
        const auto same = gmv::slerp(quarter_turn, {0, -half, 0, -half}, t);
        REQUIRE(std::fabs(same.y - half) < 1e-6f);
        REQUIRE(std::fabs(same.w - half) < 1e-6f);
    }
    for (float invalid : {kNaN, kInf, -kInf}) {
        CAPTURE(invalid);
        for (const auto& q : {gmv::slerp(a, quarter_turn, invalid), gmv::nlerp(a, quarter_turn, invalid),
                              gmv::slerp(a, {invalid, 0, 0, 1}, 0.5f), gmv::nlerp({0, invalid, 0, 1}, a, 0.5f)}) {
            REQUIRE(q.x == 0);
            REQUIRE(q.y == 0);
            REQUIRE(q.z == 0);
            REQUIRE(q.w == 1);
        }
    }
    // The angle of a huge weight overflows for one operand or for both.
    for (float t : {2.2e38f, -2.2e38f, kMax, -kMax}) {
        CAPTURE(t);
        const auto q = gmv::slerp(a, {0, 0, 1, 0}, t);
        REQUIRE((q.x == 0 && q.y == 0 && q.z == 0 && q.w == 1));
        for (const auto& finite : {gmv::slerp(a, {0, 0, 0.6f, 0.8f}, t), gmv::nlerp(a, quarter_turn, t)}) {
            REQUIRE((std::isfinite(finite.x) && std::isfinite(finite.y) && std::isfinite(finite.z) && std::isfinite(finite.w)));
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
}

TEST_CASE("Inverse has no smallest determinant", "[gmv][edges]") {
    // A power of two changes only the exponents, so the other bits stay the same.
    const gmv::mat4 m({2, -1, 3, 0}, {4, 5, -6, 1}, {-7, 8, 9, -2}, {3, 1, 4, 1});
    const auto expected = gmv::inverse(m);
    check_inverse(m);
    for (int exponent = -110; exponent <= 110; ++exponent) {
        gmv::mat4 scaled;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                scaled[c][r] = std::ldexp(m[c][r], exponent);
            }
        }
        const auto inverse = gmv::inverse(scaled);
        CAPTURE(exponent);
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                REQUIRE(inverse[c][r] == std::ldexp(expected[c][r], -exponent));
            }
        }
    }
    // Tiny objects, and shadow maps that cover a large area
    const auto q = gmv::normalize(gmv::quat(1, -2, 3, 4));
    for (float s : {1e-4f, 1e-5f, 1e-12f, 1e-30f}) {
        CAPTURE(s);
        check_inverse(gmv::trs({1, -2, 3}, q, {s, s, s}));
        check_inverse(gmv::scale({s, -1, 1 / s}));
    }
    for (float size : {8000.0f, 1e6f, 1e12f}) {
        CAPTURE(size);
        const auto view = gmv::look_at({size, size, size}, {0, 0, 0}, {0, 1, 0});
        check_inverse(gmv::mul(gmv::ortho_rz(-size, size, -size, size, 0, 2 * size), view));
    }
    for (float s : {0x1p-126f, 0x1p126f}) {
        REQUIRE(gmv::inverse(gmv::scale({s, s, s}))[0][0] == 1 / s);
    }
}

TEST_CASE("Inverse with a smallest determinant", "[gmv][edges]") {
    const auto same = [](const gmv::mat4& a, const gmv::mat4& b) {
        return std::memcmp(&a, &b, sizeof(a)) == 0;
    };
    // The determinant of this matrix is exactly d.
    const auto matrix = [](float d) { return gmv::scale({d, 1, 1}); };
    for (float limit : {gmv::kEpsilonSq, 1e-6f, 0.25f, 1e6f}) {
        CAPTURE(limit);
        const float above = std::nextafter(limit, kInf);
        for (float d : {above, -above, 2 * limit, 1e9f}) {
            REQUIRE(same(gmv::inverse(matrix(d), limit), gmv::inverse(matrix(d))));
        }
#ifdef NDEBUG
        for (float d : {limit, -limit, std::nextafter(limit, 0.0f), limit / 2, 1e-30f}) {
            check_identity(gmv::inverse(matrix(d), limit));
        }
#endif
    }
    // Zero and negative limits add nothing, whatever the determinant is.
    const auto tiny = gmv::trs({1, -2, 3}, gmv::normalize(gmv::quat(1, -2, 3, 4)), {1e-9f, 1e-9f, 1e-9f});
    check_inverse(tiny);
    for (float limit : {0.0f, -0.0f, -1.0f, -kMax}) {
        REQUIRE(same(gmv::inverse(tiny, limit), gmv::inverse(tiny)));
    }
#ifdef NDEBUG
    check_identity(gmv::inverse(tiny, gmv::kEpsilonSq));
    check_identity(gmv::inverse(gmv::mat4::zero(), -1.0f));
    for (float limit : {kInf, -kInf, kNaN, kMax}) {
        check_identity(gmv::inverse(matrix(2), limit));
    }
    // The parent has no height. Rounding makes the determinant of the product
    // differ from zero, so only a limit can reject it.
    const auto child = gmv::to_mat4(gmv::normalize(gmv::quat(1, -2, 3, 4)));
    check_identity(gmv::inverse(gmv::mul(gmv::trs({0, 0, 0}, gmv::normalize(gmv::quat(3, 1, -2, 5)), {1, 0, 1}), child), 1e-6f));
#endif
}

TEST_CASE("Inverse handles rows and columns of very different scale", "[gmv][edges]") {
    Random random;
    int regular = 0;
    for (int trial = 0; trial < 4000; ++trial) {
        // Small integers give an exact determinant, and a power of two per row,
        // column and matrix changes only its exponent, here down to 2^-296.
        const bool dependent = trial % 2 != 0;
        int a[4][4];
        for (auto& column : a) {
            for (int& value : column) {
                value = random.integer(9);
            }
        }
        if (dependent) {
            const int i = random.integer(2), j = random.integer(2), k = random.integer(2);
            for (int r = 0; r < 4; ++r) {
                a[3][r] = i * a[0][r] + j * a[1][r] + k * a[2][r];
            }
        }
        const auto det2 = [&a](int c, int i, int j) { return a[c][i] * a[c + 1][j] - a[c + 1][i] * a[c][j]; };
        const int determinant =
            det2(0, 0, 1) * det2(2, 2, 3) - det2(0, 0, 2) * det2(2, 1, 3) + det2(0, 0, 3) * det2(2, 1, 2) +
            det2(0, 1, 2) * det2(2, 0, 3) - det2(0, 1, 3) * det2(2, 0, 2) + det2(0, 2, 3) * det2(2, 0, 1);
        gmv::mat4 m;
        const int shift = trial % 4;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                const int exponent = 8 * ((r + shift) % 4) - 4 * ((c + shift) % 4) - 40 * (trial % 3);
                m[c][r] = std::ldexp(float(a[c][r]), exponent);
            }
        }
        CAPTURE(trial, determinant);
        if (determinant == 0) {
#ifdef NDEBUG
            check_identity(gmv::inverse(m));
#endif
            continue;
        }
        ++regular;
        check_inverse(m);
    }
    REQUIRE(regular > 1900);
}

TEST_CASE("Affine inverse keeps an exact homogeneous row", "[gmv][edges]") {
    Random random;
    for (int trial = 0; trial < 1000; ++trial) {
        const auto q = gmv::normalize(gmv::quat(random.real(1), random.real(1), random.real(1), 1));
        const auto m = gmv::trs({random.real(1e4f), random.real(1e4f), random.real(1e4f)}, q,
                                {random.real(8) + 9, -1 - random.real(0.9f), random.real(8) + 9});
        const auto inverse = gmv::inverse(m);
        for (int c = 0; c < 4; ++c) {
            REQUIRE(inverse[c][3] == (c == 3 ? 1.0f : 0.0f));
            REQUIRE_FALSE(std::signbit(inverse[c][3]));
        }
    }
}

#ifdef NDEBUG
TEST_CASE("Invalid inputs return identity in release builds", "[gmv][edges]") {
    const gmv::mat4 repeated_rows({49, 49, 0, 0}, {1, 1, 0, 0}, {0, 0, 1e10f, 0}, {0, 0, 0, 1});
    check_identity(gmv::inverse(repeated_rows));
    check_identity(gmv::inverse(gmv::transpose(repeated_rows)));
    check_identity(gmv::perspective_zo(std::nextafter(gmv::kPi, 0.0f), kMax, 1, 10));
    check_identity(gmv::perspective_rz(1, 1, std::numeric_limits<float>::denorm_min(), kMax));
    // The inverse of the last two does not fit a float.
    for (float d : {0.0f, -0.0f, kNaN, kInf, 0x1p-130f, -0x1p-130f}) {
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
    check_identity(gmv::perspective_zo(1, gmv::kEpsilon, 1, 10));
    check_identity(gmv::perspective_zo(1, 1, 1, kInf));
    check_identity(gmv::perspective_rz(1, 1, 1, kInf));
    check_identity(gmv::perspective_zo(1, 1, 1, 1));
    check_identity(gmv::perspective_rz(1, 1, 2, 1));
    check_identity(gmv::ortho_zo(1, 1, 0, 1, 0, 1));
    check_identity(gmv::ortho_rz(0, 1, 1, 1, 0, 1));
    check_identity(gmv::ortho_zo(0, 1, 0, 1, 1, 1));
    check_identity(gmv::ortho_rz(0, 1, 0, 1, 1, kNaN));
}

TEST_CASE("Invalid matrices give a frustum without boundaries in release builds", "[gmv][batch][edges]") {
    const auto valid = gmv::perspective_rz(1, 1, 1, 10);
    const std::array<float, 1> far_away{1e30f}, radius{};
    for (float invalid : {kNaN, kInf, -kInf}) {
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                CAPTURE(c, r);
                auto m = valid;
                m[c][r] = invalid;
                const auto frustum = gmv::batch::frustum_planes(m);
                for (const auto& plane : frustum.planes) {
                    REQUIRE((plane.nx == 0 && plane.ny == 0 && plane.nz == 0 && plane.d == kMax));
                }
                std::uint8_t visible = 0;
                gmv::batch::frustum_cull_sphere(1, frustum.planes, far_away.data(), far_away.data(), far_away.data(),
                                                radius.data(), &visible);
                REQUIRE(visible == 1);
            }
        }
    }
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

TEST_CASE("Open, closed and invalid planes on every culling path", "[gmv][batch][parity]") {
    using namespace gmv::batch;
    const Plane shapes[4][6] = {
        {{1, 0, 0, 4}, {-1, 0, 0, 4}, {0, 1, 0, 4}, {0, -1, 0, 4}, {0, 0, 1, 4}, {0, 0, -1, 4}},
        {{0.6f, 0.8f, 0, 4}, {-0.6f, -0.8f, 0, 4}, {0, 1, 0, 4}, {0, -1, 0, 4}, {0, 0, 1, 4}, {0, 0, -1, 4}},
        {{0.6f, 0.8f, 0, 4}, {-0.8f, 0.6f, 0, 4}, {0, 0.8f, 0.6f, 4}, {0, -0.8f, 0.6f, 4}, {0, 0, 1, 4}, {0, 0, -1, 4}},
        {{0.6f, 0.8f, 0, 4}, {-0.8f, 0.6f, 0, 4}, {0, 0.8f, 0.6f, 4}, {0, -0.8f, 0.6f, 4}, {0.6f, 0, 0.8f, 4},
         {-0.8f, 0, -0.6f, 4}}};
    constexpr std::size_t count = kLanes + 1;
    std::array<float, count> center{}, radius{};
    std::array<std::uint8_t, count> visible{};
    const auto check = [&](const Plane* planes, std::uint8_t expected) {
        frustum_cull_sphere(count, planes, center.data(), center.data(), center.data(), radius.data(), visible.data());
        for (const auto v : visible) {
            REQUIRE(v == expected);
        }
    };
    for (int shape = 0; shape < 4; ++shape) {
        for (int p = 0; p < 6; ++p) {
            CAPTURE(shape, p);
            std::array<Plane, 6> planes{};
            std::memcpy(planes.data(), shapes[shape], sizeof(planes));
            // A tangent sphere is visible, also as a point of radius zero.
            for (float r : {0.0f, -0.0f, 1.0f}) {
                radius.fill(r);
                planes[p].d = -r;
                check(planes.data(), 1);
                planes[p].d = std::fmin(std::nextafter(-r, -kInf), -std::numeric_limits<float>::min());
                check(planes.data(), 0);
            }
            planes[p].d = kInf;
            check(planes.data(), 1);
            for (float d : {-kInf, kNaN}) {
                planes[p].d = d;
                check(planes.data(), 0);
            }
            // A zero normal leaves the offset alone to decide.
            planes[p] = {0, 0, 0, 0};
            check(planes.data(), 1);
            planes[p].d = -2;
            check(planes.data(), 0);
        }
    }
}

TEST_CASE("Batch results match single calls and every platform", "[gmv][batch][parity]") {
    using namespace gmv::batch;
    constexpr std::size_t count = 259;
    std::array<std::array<float, count>, 10> in{};
    std::array<std::array<float, count>, 12> matrices{};
    std::array<float, count> distances{};
    std::array<std::uint8_t, count> visible{};
    Random random;
    for (auto& column : in) {
        for (float& value : column) {
            value = random.real(8);
        }
    }
    const Trs input{in[0].data(), in[1].data(), in[2].data(), in[3].data(), in[4].data(),
                    in[5].data(), in[6].data(), in[7].data(), in[8].data(), in[9].data()};
    Affine output{};
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 3; ++r) {
            output.cols[c][r] = matrices[3 * c + r].data();
        }
    }
    const Plane planes[6] = {{0.6f, 0.8f, 0, 6}, {-0.8f, 0.6f, 0, 6}, {0, 0.8f, 0.6f, 6},
                             {0, -0.8f, 0.6f, 6}, {0.36f, -0.48f, 0.8f, 6}, {-0.48f, 0.36f, -0.8f, 6}};
    trs_update(count, input, output);
    distance_sq(count, input.tx, input.ty, input.tz, 1.1f, -2.3f, 3.7f, distances.data());
    frustum_cull_sphere(count, planes, input.tx, input.ty, input.tz, input.sx, visible.data());

    Hash hash;
    for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(i);
        float distance = 0;
        std::uint8_t single = 9;
        distance_sq(1, &in[0][i], &in[1][i], &in[2][i], 1.1f, -2.3f, 3.7f, &distance);
        frustum_cull_sphere(1, planes, &in[0][i], &in[1][i], &in[2][i], &in[7][i], &single);
        REQUIRE(distances[i] == distance);
        REQUIRE(visible[i] == single);
        hash.real(distance);
        hash.byte(single);
        const auto m = gmv::trs({in[0][i], in[1][i], in[2][i]}, {in[3][i], in[4][i], in[5][i], in[6][i]},
                                {in[7][i], in[8][i], in[9][i]});
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 3; ++r) {
                REQUIRE(matrices[3 * c + r][i] == m[c][r]);
                hash.real(m[c][r]);
            }
        }
    }
    // The kernels use only correctly rounded operations in a fixed order. A
    // different value means a fused multiply-add or a reordered sum.
    REQUIRE(hash.value == 0x2bac79b2u);
}

// Covers the functions for single objects that SPEC.md section 4.1 calls reproducible.
TEST_CASE("Single-object results match every platform", "[gmv][parity]") {
    Random random;
    Hash hash;
    const auto mix = [&hash](const auto& value) {
        for (std::size_t i = 0; i < sizeof(value) / sizeof(float); ++i) {
            hash.real(gmv::value_ptr(value)[i]);
        }
    };
    for (int trial = 0; trial < 500; ++trial) {
        const auto p = random.rotation(), q = random.rotation();
        const auto u = random.vector(8), v = random.vector(8), w = random.vector(8);
        const float k = random.real(8);
        gmv::mat4 m;
        for (auto& column : m.cols) {
            const auto xyz = random.vector(8);
            column = gmv::vec4(xyz, random.real(8));
            // Different exponents make sums round as well.
            column = column * random.real(1);
        }
        const auto a = m[0], b = m[1];

        for (const float value : {gmv::radians(k), gmv::degrees(k), gmv::dot(u, v), gmv::dot(a, b), gmv::dot(p, q),
                                  gmv::length_sq(u), gmv::length_sq(a), gmv::length(u), gmv::length(a)}) {
            hash.real(value);
        }
        mix(u + k * v);
        mix(-(u - v));
        mix(a + k * b);
        mix(-(a - b));
        mix(gmv::cross(u, v));
        mix(gmv::normalize(u));
        mix(gmv::normalize(a));

        mix(gmv::normalize(gmv::quat(a.x, a.y, a.z, a.w)));
        mix(gmv::conjugate(q));
        mix(gmv::mul(p, q));
        mix(gmv::rotate(q, u));
        mix(gmv::to_mat4(q));
        mix(gmv::to_quat(gmv::trs(u, q, {2, 0.7f, 5})));

        mix(gmv::transpose(m));
        mix(gmv::inverse(m));
        mix(gmv::translate(u));
        mix(gmv::scale(u));
        mix(gmv::trs(u, q, v));
        mix(gmv::look_at(u, v, w));
        mix(gmv::ortho_zo(u.x - 9, v.x + 9, u.y - 9, v.y + 9, u.z - 9, v.z + 9));
        mix(gmv::ortho_rz(u.x - 9, v.x + 9, u.y - 9, v.y + 9, u.z - 9, v.z + 9));
        for (const auto& plane : gmv::batch::frustum_planes(m).planes) {
            mix(gmv::vec4(plane.nx, plane.ny, plane.nz, plane.d));
        }
    }
    CAPTURE(hash.value);
    REQUIRE(hash.value == 0x768e1fbau);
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

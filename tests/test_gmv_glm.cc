// GLM 1.0.1 reference for valid inputs. See SPEC_EDGE_CASES.md.
#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include "gmv/gmv_compat.h"

namespace {

glm::dquat reference(const gmv::quat& q) {
    return glm::dquat(q.w, q.x, q.y, q.z);
}

glm::dmat4 reverse_depth(glm::dmat4 m) {
    for (int c = 0; c < 4; ++c) {
        m[c][2] = m[c][3] - m[c][2];
    }
    return m;
}

void check_matrix(const gmv::mat4& actual, const glm::dmat4& expected, double eps = 1e-5) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            CAPTURE(c, r, actual[c][r], expected[c][r]);
            REQUIRE(std::fabs(actual[c][r] - expected[c][r]) <= eps);
        }
    }
}

void check_quat(const gmv::quat& actual, const glm::dquat& expected) {
    REQUIRE(std::fabs(actual.x - expected.x) <= 1e-4);
    REQUIRE(std::fabs(actual.y - expected.y) <= 1e-4);
    REQUIRE(std::fabs(actual.z - expected.z) <= 1e-4);
    REQUIRE(std::fabs(actual.w - expected.w) <= 1e-4);
}

}  // namespace

TEST_CASE("GLM explicit RH ZO projections and reversed depth", "[gmv][glm]") {
    for (float fov : {0.3f, 1.1f, 2.6f}) {
        const double aspect = 1.5, n = 0.25, f = 4096.0;
        const auto p = glm::perspectiveRH_ZO<double>(fov, aspect, n, f);
        check_matrix(gmv::perspective_zo(fov, 1.5f, 0.25f, 4096.0f), p);
        check_matrix(gmv::perspective(fov, 1.5f, 0.25f, 4096.0f), p);
        check_matrix(gmv::perspective_rz(fov, 1.5f, 0.25f, 4096.0f), reverse_depth(p));
        check_matrix(gmv::perspective_rz_inf(fov, 1.5f, 0.25f),
                     reverse_depth(glm::infinitePerspectiveRH_ZO<double>(fov, aspect, n)));
    }
    const auto o = glm::orthoRH_ZO(-3.0, 5.0, -2.0, 7.0, -1.0, 10.0);
    check_matrix(gmv::ortho(-3, 5, -2, 7, -1, 10), o);
    check_matrix(gmv::ortho_rz(-3, 5, -2, 7, -1, 10), reverse_depth(o));
}

TEST_CASE("GLM view and model composition", "[gmv][glm]") {
    const gmv::vec3 eye(3, 5, 7), target(-1, 2, -4), up(0, 1, 0);
    const auto view = glm::lookAtRH(glm::dvec3(3, 5, 7), glm::dvec3(-1, 2, -4), glm::dvec3(0, 1, 0));
    check_matrix(gmv::look_at(eye, target, up), view);
    check_matrix(gmv::compat::lookAt(eye, target, up), view);
    const auto q = gmv::normalize(gmv::quat(1, -2, 3, 4));
    const auto rotation = glm::mat4_cast(reference(q));
    const auto t = glm::translate(glm::dmat4(1.0), glm::dvec3(3, 5, 7));
    const auto s = glm::scale(glm::dmat4(1.0), glm::dvec3(-2, 3, 0.5));
    const auto model = gmv::trs(eye, q, {-2, 3, 0.5f});
    check_matrix(gmv::compat::mat4_cast(q), rotation);
    check_matrix(model, t * rotation * s);
    check_matrix(gmv::transpose(model), glm::transpose(t * rotation * s));
    check_matrix(gmv::inverse(model), glm::inverse(t * rotation * s), 1e-4);
    check_matrix(gmv::mul(gmv::look_at(eye, target, up), model), view * t * rotation * s);
}

TEST_CASE("GLM scalar-last quaternion comparisons", "[gmv][glm]") {
    const auto a = gmv::normalize(gmv::quat(1, 2, -3, 4));
    check_quat(a, glm::normalize(glm::dquat(4, 1, 2, -3)));
    check_quat(gmv::conjugate(a), glm::conjugate(reference(a)));
    for (const auto b : {gmv::quat::identity(), gmv::quat(0, 0, 0, -1),
                         gmv::normalize(gmv::quat(-3, 2, 1, 1))}) {
        for (float t : {0.0f, 0.25f, 0.5f, 0.9f, 1.0f}) {
            check_quat(gmv::slerp(a, b, t), glm::slerp(reference(a), reference(b), double(t)));
        }
        check_quat(gmv::mul(a, b), reference(a) * reference(b));
        check_quat(gmv::compat::angleAxis(2.5f, {2, -3, 6}), glm::angleAxis(2.5, glm::dvec3(2, -3, 6) / 7.0));
        check_quat(gmv::compat::quat_cast(gmv::to_mat4(a)), glm::quat_cast(glm::mat3_cast(reference(a))));
        check_quat(gmv::mul(b, a), reference(b) * reference(a));
        const auto rotated = gmv::compat::rotate(gmv::mul(a, b), gmv::vec3(3, -5, 7));
        const auto expected = reference(a) * (reference(b) * glm::dvec3(3, -5, 7));
        const auto blended = gmv::compat::mix(gmv::vec3(3, -5, 7), rotated, 0.25f);
        const auto mixed = glm::mix(glm::dvec3(3, -5, 7), expected, 0.25);
        for (int i = 0; i < 3; ++i) {
            CAPTURE(i);
            REQUIRE(std::fabs(rotated[i] - expected[i]) <= 1e-5);
            REQUIRE(std::fabs(blended[i] - mixed[i]) <= 1e-5);
        }
        REQUIRE(std::fabs(gmv::compat::length(rotated) - glm::length(expected)) <= 1e-5);
    }
}

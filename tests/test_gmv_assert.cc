#include <cstdlib>
#include <cstring>
#include <limits>

#include "gmv/gmv_batch.h"
#include "gmv/gmv_transform.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
#ifdef _MSC_VER
    // Keep failed assertions observable in unattended test runs.
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    if (std::strcmp(argv[1], "inverse") == 0) {
        (void)gmv::inverse(gmv::mat4::zero());
    } else if (std::strcmp(argv[1], "inverse-repeated") == 0) {
        const gmv::mat4 repeated({49, 1, 0, 0}, {49, 1, 0, 0}, {0, 0, 1e10f, 0}, {0, 0, 0, 1});
        (void)gmv::inverse(repeated);
    } else if (std::strcmp(argv[1], "inverse-range") == 0) {
        // The reciprocal scale does not fit a float.
        (void)gmv::inverse(gmv::scale({1e-39f, 1, 1}));
    } else if (std::strcmp(argv[1], "inverse-limit") == 0) {
        (void)gmv::inverse(gmv::scale({1e-4f, 1e-4f, 1e-4f}), gmv::kEpsilonSq);
    } else if (std::strcmp(argv[1], "projection") == 0) {
        (void)gmv::perspective_zo(0, 1, 1, 10);
    } else if (std::strcmp(argv[1], "to_quat") == 0) {
        (void)gmv::to_quat(gmv::scale({-1, 1, 1}));
    } else if (std::strcmp(argv[1], "frustum") == 0) {
        (void)gmv::batch::frustum_planes(gmv::scale(gmv::vec3(std::numeric_limits<float>::quiet_NaN())));
    } else {
        return 2;
    }
    return 0;
}

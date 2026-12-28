#include <cstdlib>
#include <cstring>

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
    } else if (std::strcmp(argv[1], "projection") == 0) {
        (void)gmv::perspective_zo(0, 1, 1, 10);
    } else {
        return 2;
    }
    return 0;
}

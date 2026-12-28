#include <gmv/gmv_batch.h>
#include <gmv/gmv_compat.h>

#ifndef GMV_FAST_MATH
#error "The target property GMV_FAST_MATH has no effect"
#endif

gmv::batch::Frustum camera_frustum() {
    return gmv::batch::frustum_planes(gmv::perspective_rz_inf(1.0f, 1.5f, 0.1f));
}

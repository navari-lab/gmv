// Checks that the options of gmv reach a program that only links a library.
#include <cstdint>
#include <cstdio>
#include <string_view>

#include <gmv/gmv_batch.h>
#include <gmv/gmv_compat.h>

#if GMV_DETAIL_FAST_MATH
#error "The fast math of the engine must not reach the game"
#endif

#ifdef GMV_EXPECTED_BACKEND
#if GMV_DETAIL_SIMD
constexpr std::string_view backend = xsimd::default_arch::name();
#else
constexpr std::string_view backend = "scalar";
#endif
static_assert(backend == GMV_EXPECTED_BACKEND, "The package selected another backend");
#endif

gmv::batch::Frustum camera_frustum();

int main() {
    const float position[] = {0, 0, -5, 5}, zero[4] = {}, radius[4] = {1, 0, 1, 1};
    std::uint8_t visible[4];
    gmv::batch::frustum_cull_sphere(4, camera_frustum().planes, zero, zero, position, radius, visible);
    if (visible[0] != 1 || visible[1] != 0 || visible[2] != 1 || visible[3] != 0) {
        std::puts("Culling failed");
        return 1;
    }
    // The square rounds to 1 + 2^-11. A fused operation would keep 2^-24.
    volatile float input = 1 + 0x1p-12f;
    const float x = input;
    if (x * x - (1 + 0x1p-11f) != 0) {
        std::puts("The compiler fused a multiplication and an addition");
        return 1;
    }
    return 0;
}

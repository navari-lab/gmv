// Standalone deterministic benchmark. It also checks the batch kernels against
// scalar calculations.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "gmv/gmv_batch.h"
#include "gmv/gmv_transform.h"

namespace {

using namespace gmv::batch;
constexpr std::size_t kCount = 100003;
// Few enough objects for the cache
constexpr std::size_t kObjects = 256;
struct Buffer {
    std::vector<float> storage;
    float* data = nullptr;

    void allocate(std::size_t count, std::size_t offset) {
        storage.resize(count + 16 + offset);
        const auto address = reinterpret_cast<std::uintptr_t>(storage.data());
        data = storage.data() + ((64 - address % 64) % 64) / sizeof(float) + offset;
    }
};

struct Output {
    std::array<Buffer, 12> values;
    Affine view{};

    Output(std::size_t count, std::size_t offset) {
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 3; ++r) {
                auto& buffer = values[c * 3 + r];
                buffer.allocate(count, offset);
                view.cols[c][r] = buffer.data;
            }
        }
    }
};

void scalar_trs(std::size_t count, const Trs& in, const Affine& out) {
    for (std::size_t i = 0; i < count; ++i) {
        const double q[] = {in.qx[i], in.qy[i], in.qz[i]};
        const double scale[] = {in.sx[i], in.sy[i], in.sz[i]};
        // Rotate each scaled basis vector by q using the vector form.
        for (int c = 0; c < 3; ++c) {
            for (int r = 0; r < 3; ++r) {
                const int a = (r + 1) % 3;
                const int b = (r + 2) % 3;
                const double cross = q[a] * (b == c) - q[b] * (a == c);
                const double diagonal = (r == c) ? 1.0 - 2.0 * (q[0]*q[0] + q[1]*q[1] + q[2]*q[2]) : 0.0;
                out.cols[c][r][i] = static_cast<float>(scale[c] *
                    (diagonal + 2.0 * (q[r] * q[c] + in.qw[i] * cross)));
            }
        }
        out.cols[3][0][i] = in.tx[i];
        out.cols[3][1][i] = in.ty[i];
        out.cols[3][2][i] = in.tz[i];
    }
}

template <typename Work>
double median_us(std::size_t count, Work work) {
    const std::size_t repeats = (std::max)(std::size_t(1), 10000 / count);
    std::array<double, 9> samples{};
    work();
    for (double& sample : samples) {
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < repeats; ++i) {
            work();
            std::atomic_signal_fence(std::memory_order_seq_cst);
        }
        const auto elapsed = std::chrono::steady_clock::now() - start;
        sample = std::chrono::duration<double, std::micro>(elapsed).count() / repeats;
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

enum class Shape { box, paired, general, dense };

int run(std::size_t count, std::size_t offset, float extent, Shape shape = Shape::box) {
    std::array<Buffer, 10> buffers;
    std::array<float*, 10> inputs;
    for (std::size_t i = 0; i < buffers.size(); ++i) {
        buffers[i].allocate(count, offset);
        inputs[i] = buffers[i].data;
    }
    const Trs in{inputs[0], inputs[1], inputs[2], inputs[3], inputs[4],
                 inputs[5], inputs[6], inputs[7], inputs[8], inputs[9]};
    Buffer radii, distances;
    radii.allocate(count, offset);
    distances.allocate(count, offset);
    float* radius = radii.data;
    for (std::size_t i = 0; i < count; ++i) {
        inputs[0][i] = float(i % 101) - 50;
        inputs[1][i] = float(i % 53) - 26;
        inputs[2][i] = float(i % 67) - 33;
        const float angle = float(i % 360) * gmv::kDegToRad * 0.5f;
        const float s = std::sin(angle) / 3;
        inputs[3][i] = s;
        inputs[4][i] = -2 * s;
        inputs[5][i] = 2 * s;
        inputs[6][i] = std::cos(angle);
        inputs[7][i] = float(i % 5) - 2;
        inputs[8][i] = float(i % 7) * 0.25f;
        inputs[9][i] = 1.5f;
        radius[i] = float(i % 8) * 0.5f;
    }

    Plane planes[6] = {{1, 0, 0, extent}, {-1, 0, 0, extent}, {0, 1, 0, extent},
                             {0, -1, 0, extent}, {0, 0, 1, extent}, {0, 0, -1, extent}};
    if (shape != Shape::box) {
        planes[0] = {0.6f, 0.8f, 0, 20.125f};
        planes[1] = {-0.6f, -0.8f, 0, 20.125f};
    }
    if (shape == Shape::general) {
        planes[1] = {-0.8f, 0.6f, 0, 20.125f};
        planes[2] = {0, 0.8f, 0.6f, 20.125f};
        planes[3] = {0, -0.8f, 0.6f, 20.125f};
    }
    if (shape == Shape::dense) {
        // All six projections use three coordinates. Offsets keep these samples
        // clear of rounding boundaries, which the parity tests cover separately.
        planes[0] = {2.0f/3, 2.0f/3, 1.0f/3, 20.125f};
        planes[1] = {-2.0f/3, 1.0f/3, 2.0f/3, 20.125f};
        planes[2] = {1.0f/3, 2.0f/3, -2.0f/3, 20.125f};
        planes[3] = {2.0f/3, -2.0f/3, 1.0f/3, 20.125f};
        planes[4] = {-1.0f/3, -2.0f/3, 2.0f/3, 20.125f};
        planes[5] = {-2.0f/3, -1.0f/3, -2.0f/3, 20.125f};
    }
    Output actual(count, offset), expected(count, offset);
    std::vector<std::uint8_t> visible(count), reference(count);
    const double distance_time = median_us(count, [&] {
        distance_sq(count, in.tx, in.ty, in.tz, 1, 2, 3, distances.data);
    });
    const double scalar_time = median_us(count, [&] { scalar_trs(count, in, expected.view); });
    const double batch_time = median_us(count, [&] { trs_update(count, in, actual.view); });
    const double scalar_cull = median_us(count, [&] {
        for (std::size_t i = 0; i < count; ++i) {
            reference[i] = 1;
            for (const auto& p : planes) {
                const double d = double(p.nx) * in.tx[i] + double(p.ny) * in.ty[i] +
                                 double(p.nz) * in.tz[i] + p.d;
                if (d < -radius[i]) {
                    reference[i] = 0;
                    break;
                }
            }
        }
    });
    const double batch_cull = median_us(count, [&] {
        frustum_cull_sphere(count, planes, in.tx, in.ty, in.tz, radius, visible.data());
    });
    for (std::size_t i = 0; i < count; ++i) {
        const double x = in.tx[i] - 1.0, y = in.ty[i] - 2.0, z = in.tz[i] - 3.0;
        if (distances.data[i] != x * x + y * y + z * z) {
            std::fprintf(stderr, "Distance mismatch at %zu\n", i);
            return 1;
        }
        if (visible[i] != reference[i]) {
            std::fprintf(stderr, "Visibility mismatch at %zu\n", i);
            return 1;
        }
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 3; ++r) {
                const float delta = actual.view.cols[c][r][i] - expected.view.cols[c][r][i];
                if (!(std::fabs(delta) <= 1e-5f)) {
                    std::fprintf(stderr, "TRS mismatch at %zu [%d][%d]\n", i, c, r);
                    return 1;
                }
            }
        }
    }
    const auto hits = std::count(visible.begin(), visible.end(), 1);
    constexpr const char* labels[] = {"box", "paired", "general", "dense"};
    std::printf("%s %zu %zu %zu %.1f %.4f %.4f %.4f %.4f %.4f\n",
                labels[static_cast<unsigned>(shape)], count, offset, kLanes, 100.0 * hits / count, distance_time,
                batch_time, batch_cull, scalar_time, scalar_cull);
    return 0;
}

// Times a function that works on one object per call.
template <typename Function>
bool run_single(const char* name, Function function) {
    using Result = decltype(function(std::size_t(0)));
    std::vector<Result> results(kObjects);
    const double time = median_us(kObjects, [&] {
        for (std::size_t i = 0; i < kObjects; ++i) {
            const Result result = function(i);  // GCC misaligns temporaries on Armv7.
            results[i] = result;
        }
    });
    for (const Result& result : results) {
        float values[sizeof(Result) / sizeof(float)];
        std::memcpy(values, &result, sizeof(values));
        for (const float value : values) {
            if (!(std::fabs(value) <= 10000.0f)) {
                std::fprintf(stderr, "Unexpected result of %s\n", name);
                return false;
            }
        }
    }
    std::printf("%s %.1f\n", name, 1000 * time / kObjects);
    return true;
}

bool run_singles() {
    struct Input {
        gmv::vec3 position;
        gmv::vec3 target;
        gmv::vec3 scale;
        gmv::quat rotation;
        gmv::quat next;
        gmv::vec4 point;
        gmv::mat4 model;
        float t;
    };
    std::vector<Input> inputs(kObjects);
    for (std::size_t i = 0; i < kObjects; ++i) {
        Input& in = inputs[i];
        in.position = {float(i % 101) - 50, float(i % 53) - 26, float(i % 67) - 33};
        in.target = {float(i % 13) + 60, float(i % 7), float(i % 11)};
        in.scale = {float(i % 5) + 1, float(i % 7) * 0.25f + 0.5f, 1.5f};
        const float angle = float(i) * gmv::kPi / float(2 * kObjects);
        in.rotation = gmv::quat(std::sin(angle), 0, 0, std::cos(angle));
        in.next = gmv::quat(0, std::sin(angle), 0, std::cos(angle));
        in.point = gmv::vec4(in.target, 1);
        const gmv::mat4 model = gmv::trs(in.position, in.rotation, in.scale);
        in.model = model;
        in.t = float(i) / float(kObjects);
    }
    const auto next = [&](std::size_t i) -> const Input& { return inputs[(i + 1) % kObjects]; };
    const gmv::vec3 up(0, 1, 0);
    std::puts("function ns");
    return run_single("cross", [&](std::size_t i) { return gmv::cross(inputs[i].position, inputs[i].target); }) &&
           run_single("normalize", [&](std::size_t i) { return gmv::normalize(inputs[i].target); }) &&
           run_single("lerp", [&](std::size_t i) { return gmv::lerp(inputs[i].point, next(i).point, inputs[i].t); }) &&
           run_single("nlerp", [&](std::size_t i) { return gmv::nlerp(inputs[i].rotation, inputs[i].next, inputs[i].t); }) &&
           run_single("slerp", [&](std::size_t i) { return gmv::slerp(inputs[i].rotation, inputs[i].next, inputs[i].t); }) &&
           run_single("mul(quat,quat)", [&](std::size_t i) { return gmv::mul(inputs[i].rotation, inputs[i].next); }) &&
           run_single("rotate", [&](std::size_t i) { return gmv::rotate(inputs[i].rotation, inputs[i].target); }) &&
           run_single("axis_angle", [&](std::size_t i) { return gmv::axis_angle(inputs[i].position, inputs[i].t); }) &&
           run_single("to_quat", [&](std::size_t i) { return gmv::to_quat(inputs[i].model); }) &&
           run_single("mul(mat4,vec4)", [&](std::size_t i) { return gmv::mul(inputs[i].model, inputs[i].point); }) &&
           run_single("mul(mat4,mat4)", [&](std::size_t i) { return gmv::mul(inputs[i].model, next(i).model); }) &&
           run_single("trs", [&](std::size_t i) { return gmv::trs(inputs[i].position, inputs[i].rotation, inputs[i].scale); }) &&
           run_single("inverse", [&](std::size_t i) { return gmv::inverse(inputs[i].model); }) &&
           run_single("look_at", [&](std::size_t i) { return gmv::look_at(inputs[i].position, inputs[i].target, up); }) &&
           run_single("perspective_rz", [&](std::size_t i) { return gmv::perspective_rz(1 + inputs[i].t, 1.5f, 0.1f, 100); }) &&
           run_single("frustum_planes", [&](std::size_t i) { return frustum_planes(inputs[i].model); });
}

}  // namespace

int main() {
#if !GMV_DETAIL_SIMD
    std::puts("Backend scalar");
#else
    std::printf("Backend %s\n", f32xN::arch_type::name());
#endif
    std::puts("shape count offset lanes visible% distance_us trs_us cull_us reference_trs_us reference_cull_us");
    for (std::size_t offset : {0u, 1u}) {
        for (std::size_t count : {std::size_t(1), std::size_t(257), kCount}) {
            if (run(count, offset, 20)) {
                return 1;
            }
        }
        if (run(kCount, offset, 2) || run(kCount, offset, 100) ||
            run(kCount, offset, 20, Shape::paired) ||
            run(kCount, offset, 20, Shape::general) || run(kCount, offset, 20, Shape::dense)) {
            return 1;
        }
    }
    return run_singles() ? 0 : 1;
}

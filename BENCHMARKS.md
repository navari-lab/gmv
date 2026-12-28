# RC1 batch benchmarks

## Current results in every mode

These medians cover all x86 profiles with the current headers, with precise math (`/fp:precise`) and with fast math (`/fp:fast`). Lower is faster. Each table compares the same work on the same machine.

Time in microseconds for 100,003 entities, with float buffers aligned to 64 bytes:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 33.3 | 32.1 | 32.2 | 31.4 | 31.7 |
| | fast | 31.6 | 32.7 | 31.9 | 31.3 | 32.1 |
| TRS update | precise | 923.0 | 242.0 | 248.7 | 258.9 | 217.8 |
| | fast | 891.5 | 254.5 | 243.4 | 240.3 | 221.7 |
| Culling, box, 0.2% visible | precise | 284.4 | 81.9 | 82.2 | 46.0 | 34.9 |
| | fast | 290.8 | 81.7 | 79.9 | 45.3 | 35.6 |
| Culling, box, 23.9% visible | precise | 471.5 | 81.3 | 81.3 | 45.5 | 34.9 |
| | fast | 466.1 | 81.3 | 81.3 | 45.4 | 34.7 |
| Culling, box, 100% visible | precise | 682.0 | 79.8 | 80.0 | 45.7 | 34.9 |
| | fast | 685.7 | 81.9 | 82.1 | 45.5 | 36.1 |
| Culling, opposing pairs | precise | 599.4 | 159.5 | 161.1 | 88.2 | 39.1 |
| | fast | 607.8 | 143.4 | 156.9 | 86.8 | 38.6 |
| Culling, general | precise | 569.2 | 192.5 | 183.5 | 90.2 | 50.6 |
| | fast | 567.7 | 179.5 | 185.3 | 90.4 | 50.6 |
| Culling, dense | precise | 564.9 | 192.3 | 188.2 | 109.4 | 68.4 |
| | fast | 577.5 | 180.8 | 185.2 | 112.8 | 69.0 |

The same with buffers shifted by one float:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 32.6 | 33.9 | 34.0 | 31.8 | 31.9 |
| | fast | 32.8 | 34.1 | 33.2 | 31.6 | 31.8 |
| TRS update | precise | 773.1 | 401.9 | 401.0 | 356.2 | 401.5 |
| | fast | 781.1 | 409.6 | 398.2 | 359.2 | 398.2 |
| Culling, box, 0.2% visible | precise | 275.2 | 84.0 | 83.3 | 49.9 | 37.0 |
| | fast | 278.4 | 83.1 | 84.1 | 50.7 | 36.5 |
| Culling, box, 23.9% visible | precise | 456.2 | 83.7 | 82.9 | 50.3 | 36.9 |
| | fast | 458.2 | 83.4 | 83.7 | 50.6 | 37.0 |
| Culling, box, 100% visible | precise | 679.1 | 83.2 | 83.2 | 50.6 | 36.8 |
| | fast | 666.9 | 83.4 | 83.0 | 50.7 | 36.5 |
| Culling, opposing pairs | precise | 605.1 | 168.6 | 160.2 | 89.7 | 38.9 |
| | fast | 592.4 | 147.4 | 156.4 | 92.0 | 40.4 |
| Culling, general | precise | 572.3 | 195.3 | 191.5 | 93.8 | 50.4 |
| | fast | 543.3 | 178.0 | 189.2 | 95.5 | 51.0 |
| Culling, dense | precise | 574.2 | 192.4 | 188.6 | 115.4 | 68.4 |
| | fast | 556.2 | 177.6 | 186.0 | 118.4 | 68.3 |

Time in nanoseconds for 257 entities, which fit in the cache, with aligned buffers:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 82 | 82 | 82 | 61 | 45 |
| | fast | 79 | 82 | 82 | 61 | 55 |
| TRS update | precise | 1,326 | 368 | 368 | 211 | 174 |
| | fast | 1,287 | 368 | 366 | 205 | 171 |
| Culling, box | precise | 1,087 | 226 | 232 | 142 | 95 |
| | fast | 1,063 | 234 | 234 | 142 | 95 |

Time in nanoseconds for one call with a single object, averaged over 256 objects:

| Function | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `cross` | precise | 2.1 | 2.1 | 2.2 | 2.2 | 2.1 |
| | fast | 2.1 | 2.2 | 2.2 | 2.1 | 2.2 |
| `normalize` | precise | 8.7 | 3.0 | 3.3 | 3.5 | 3.4 |
| | fast | 8.9 | 2.7 | 3.0 | 3.0 | 3.1 |
| `lerp` | precise | 22.8 | 2.5 | 3.0 | 2.9 | 2.9 |
| | fast | 6.4 | 2.6 | 2.8 | 2.8 | 3.0 |
| `nlerp` | precise | 8.4 | 7.9 | 7.9 | 8.3 | 8.1 |
| | fast | 8.1 | 8.1 | 7.8 | 7.8 | 8.3 |
| `slerp` | precise | 31.6 | 30.0 | 32.1 | 32.7 | 32.2 |
| | fast | 32.3 | 31.4 | 32.0 | 31.0 | 31.2 |
| `mul(mat4, vec4)` | precise | 3.1 | 2.0 | 3.6 | 3.7 | 3.7 |
| | fast | 3.1 | 2.1 | 3.7 | 3.7 | 3.7 |
| `mul(mat4, mat4)` | precise | 81.0 | 12.8 | 13.6 | 12.0 | 16.4 |
| | fast | 80.6 | 13.4 | 13.6 | 11.9 | 15.7 |
| `trs` | precise | 13.2 | 17.7 | 17.7 | 18.7 | 17.9 |
| | fast | 13.4 | 18.0 | 18.2 | 18.3 | 17.6 |
| `inverse` | precise | 49.3 | 50.1 | 49.6 | 48.5 | 53.0 |
| | fast | 50.8 | 53.2 | 51.8 | 47.4 | 54.3 |
| `look_at` | precise | 59.5 | 33.5 | 35.4 | 36.2 | 40.5 |
| | fast | 80.2 | 34.0 | 34.5 | 35.1 | 40.1 |
| `perspective_rz` | precise | 22.6 | 23.2 | 23.1 | 23.7 | 25.2 |
| | fast | 23.4 | 24.2 | 23.8 | 24.1 | 25.2 |

- **Fast math** changes little, because the batch kernels calculate in the same order in both modes. 84 of the 95 pairs in the first three tables differ by 5% or less. Culling with SSE2 gains up to 13%. `distance_sq` for 257 entities with AVX-512 takes 10 ns more.
- **Culling** gains the most from wide registers. The scalar loop stops at the first plane that rejects a sphere, so its time depends on the visibility. The SIMD time hardly does.
- **TRS update** is limited by memory for large arrays. There all SIMD modes take about the same time. For arrays that fit in the cache, wider registers help. The scalar time for the large array varied between 520 and 940 µs from run to run, so do not derive a speedup from it.
- **Squared distance** is limited by memory for large arrays in every mode.
- **Single objects**. `mat4 * mat4` is 5 to 7 times faster with SIMD, `normalize` 2.5 to 3 times and `look_at` 1.5 to 1.8 times with precise math. `trs` is 33% to 42% slower with SIMD. The other functions that take more than 5 ns differ little, except for `lerp`. With MSVC and scalar code, `look_at` takes 1.35 times as long with fast math as with precise math.
- **SSE4.2** brings no gain over SSE2 for the batch kernels.
- **Alignment** matters for large TRS updates. Buffers shifted by one float take about 40% to 85% more time in the SIMD modes.

The runs used MSVC 19.50 x64 Release on an Intel Core i7-1180G7 laptop with Windows 11, on 28 December 2026. Each value is the median of 15 process runs, and each run reports the median of nine samples. The modes took turns in rotating order. Other programs used about 10% of the CPU or less. The single objects were measured in separate runs with the same method, and their scalar column in a run of its own. Treat differences below 5% as noise.

## AVX-512 culling follow-up

These earlier measurements compare three versions of the culling kernel.

For 100,003 aligned spheres, the general-frustum median fell from **104.00 µs to 59.75 µs**. That is 42.5% less time than the first scalar-parity implementation and 25.4% less than the original fused loop. Six fully oblique planes took 82.30 µs, 21.7% less than the first parity version and 1.4% more than the original loop.

The table reports microseconds per call. Lower is faster. The reduction column compares the two versions that preserve scalar rounding.

| Frustum | Float offset | Original fused | First parity | Current | Time reduction |
| --- | ---: | ---: | ---: | ---: | ---: |
| Axis-aligned box | 0 | 81.20 | 40.35 | 41.40 | −2.6% |
| Axis-aligned box | 1 | 81.90 | 42.70 | 43.95 | −2.9% |
| Opposing pairs | 0 | 79.85 | 78.25 | 44.60 | 43.0% |
| Opposing pairs | 1 | 80.75 | 78.25 | 46.35 | 40.8% |
| General | 0 | 80.10 | 104.00 | 59.75 | 42.5% |
| General | 1 | 80.85 | 104.00 | 58.90 | 43.4% |
| Dense | 0 | 81.15 | 105.05 | 82.30 | 21.7% |
| Dense | 1 | 80.70 | 104.00 | 79.90 | 23.2% |

### Why the regression happened

The original loop accumulated three fused multiply-adds per plane starting with the plane offset. The scalar path rounds each product and sums X, Y, Z and the offset in order. These orders can disagree at tangency. Preserving scalar order takes three multiplies and three additions per plane. On this MSVC build the first ordered implementation also copied eleven predicate masks into general-purpose registers per block of 16 spheres for integer AND operations.

The [current kernel](inc/gmv/gmv_batch.h) feeds each mask directly into the next AVX-512 comparison. MSVC assembly shows masked `vcmpps` operations through the final visibility store. An isolated experiment with only the mask change reduced a roughly 100 µs run to about 86 µs. The remaining improvement in the general case comes from recognizing the exact +Z and −Z depth normals and using the Z coordinate directly. The dense case exercises all six projections. The box path is separate. Small timing differences vary with CPU load.

### Workloads and checks

- **Box** uses inward-facing XYZ bounds. The table uses 23.9% visibility. The harness also checks nearly empty and fully visible boxes.
- **Opposing pairs** rotates one pair and keeps three pairs of opposite normals. Visibility is 37.4%.
- **General** uses four asymmetric side planes and a +Z/−Z depth pair. Visibility is 34.4%.
- **Dense** uses six oblique normals with three nonzero components each. Visibility is 25.5%.

The [benchmark](tools/benchmark.cc) verifies distances, matrix coefficients and visibility against independent scalar calculations. The [parity tests](tests/test_gmv_edges.cc) compare packed visibility bytes against single-sphere calls for tangent, just-outside, invalid and ordinary inputs, including incomplete blocks. See the [edge-case contract](SPEC_EDGE_CASES.md) for precision requirements.

## Reproduce

Use a Windows x64 MSVC developer shell. The example needs a CPU with AVX-512. CMake fetches dependencies as described in the [README](README.md).

```sh
cmake --preset avx512
cmake --build --preset avx512
ctest --preset avx512
cmake --build --preset avx512 --target benchmark
```

Use `scalar`, `windows-msvc`, `sse42` or `avx2` to compare other backends on suitable hardware. For fast math, use a second build directory:

```sh
cmake --preset avx512 -B builds/avx512-fast -DCMAKE_CXX_FLAGS="-EHsc -fp:fast"
cmake --build builds/avx512-fast --target benchmark
```

The benchmark prints the selected architecture and lane count. The `cull_us` column measures the selected implementation. The `reference_cull_us` column measures the double-precision scalar oracle. The second list shows the nanoseconds per call of functions for single objects.

The measurements with MSVC used version 19.50 x64 Release, C++17 and xsimd 14.0.0. The follow-up table used 16 float lanes. The benchmark warms each kernel and reports the median of nine samples. Offset 0 aligns float buffers to 64 bytes. Offset 1 advances them by one float. The follow-up table takes the median of six process runs per implementation, rotating execution order. Historical columns used the same updated harness with saved copies of the earlier headers. The commands above reproduce the current code. Local timings depend on host load and memory layout.

## Initial x86 comparison

These earlier measurements capture the regression before the AVX-512 follow-up. Values are median microseconds over three runs of nine samples for 100,003 aligned entities. Arrows run from the original implementation to the first parity version.

| Profile | Reported backend | TRS | Box culling | Paired culling | General culling |
| --- | --- | ---: | ---: | ---: | ---: |
| scalar | scalar | 1095.7 | 642.0 | 785.5 | 728.7 |
| windows-msvc | sse2 | 392.2 → 308.6 | 271.2 → 102.2 | 258.2 → 165.2 | 258.9 → 215.8 |
| sse42 | sse2 | 384.9 → 311.4 | 267.7 → 92.2 | 252.0 → 170.8 | 252.4 → 208.6 |
| avx2 | fma3+avx2 | 292.7 → 301.2 | 105.7 → 51.4 | 116.6 → 98.8 | 106.9 → 105.0 |
| avx512 | avx512bw | 262.0 → 265.6 | 75.6 → 42.7 | 76.4 → 75.6 | 76.1 → 100.6 |

The MSVC SSE4.2 profile sets the compiler flag. xsimd reported SSE2 for this build. The profile now runs the SSE4.2 code. The [current results](#current-results-in-every-mode) show no gain over SSE2. At 257 entities the TRS medians improved across the four x86 profiles. Large AVX2 and AVX-512 TRS results were slightly slower. Distance medians for the aligned box case were 36–39 µs.

## Inverse and distance follow-up

The [cross-platform review](HANDOVER.md#cross-platform-review) replaced the algorithm of `inverse` and removed fused multiply-add from `distance_sq`.

A single `inverse` call fell from **176.4 ns to 68.1 ns**. Its accuracy did not change. Against a 113-bit reference, the largest error is 6.0e-8 of the largest element in the same column. The comparison covers 1.4 million matrices, among them transforms with scales from 1e-3 to 1e3, view-projection products and rows scaled by 1e10.

Later the fixed limit for the determinant became an argument of a second function. The time of a call did not change beyond the noise of about 2 ns. Transforms with uniform scales down to 1e-36 reach the same accuracy.

`distance_sq` now returns the same bits in a SIMD lane and in the scalar remainder. The table shows the median time of one call before and after the change. Lower is faster.

| Entities | SSE2 | AVX2 | AVX-512 |
| --- | ---: | ---: | ---: |
| 256 | 83 → 83 ns | 42 → 50 ns | 40 → 32 ns |
| 1,024 | 341 → 341 ns | 171 → 208 ns | 158 → 125 ns |
| 100,003 | 58.0 → 56.5 µs | 58.4 → 57.4 µs | 58.2 → 59.8 µs |

AVX2 pays about 20% for arrays that fit in the cache. The large array is limited by memory, so the instruction count makes no difference there.

These runs compare the earlier and the current headers in the same program. They used GCC 13.3 with `-O3` on Linux and an Intel Xeon at 2.8 GHz in a virtual machine. Do not compare them with the MSVC results above.

# RC1 batch benchmarks

## Current results in every mode

These medians cover all x86 profiles with the current headers, with precise math (`/fp:precise`) and with fast math (`/fp:fast`). Lower is faster. Each table compares the same work on the same machine.

Time in microseconds for 100,003 entities, with float buffers aligned to 64 bytes:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 29.8 | 29.8 | 30.5 | 29.5 | 29.2 |
| | fast | 30.1 | 30.0 | 29.7 | 29.2 | 29.6 |
| TRS update | precise | 874.7 | 225.5 | 228.2 | 233.3 | 204.3 |
| | fast | 870.8 | 226.7 | 226.9 | 233.1 | 205.5 |
| Culling, box, 0.2% visible | precise | 257.9 | 75.3 | 75.3 | 42.4 | 32.6 |
| | fast | 263.5 | 75.2 | 75.4 | 42.5 | 33.0 |
| Culling, box, 23.9% visible | precise | 439.1 | 74.7 | 74.7 | 41.9 | 31.9 |
| | fast | 440.2 | 74.7 | 74.7 | 41.9 | 31.9 |
| Culling, box, 100% visible | precise | 647.4 | 75.4 | 75.4 | 42.9 | 33.0 |
| | fast | 648.5 | 75.5 | 75.4 | 42.8 | 32.8 |
| Culling, opposing pairs | precise | 575.5 | 152.3 | 152.7 | 82.2 | 35.9 |
| | fast | 581.8 | 138.4 | 152.6 | 82.0 | 36.0 |
| Culling, general | precise | 537.3 | 181.6 | 177.7 | 85.0 | 47.7 |
| | fast | 532.2 | 169.0 | 174.9 | 85.1 | 47.8 |
| Culling, dense | precise | 537.8 | 181.4 | 176.9 | 104.8 | 64.6 |
| | fast | 549.2 | 169.7 | 174.8 | 105.4 | 64.6 |

The same with buffers shifted by one float:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 31.5 | 32.0 | 32.1 | 29.8 | 29.3 |
| | fast | 31.6 | 32.0 | 32.1 | 29.7 | 29.5 |
| TRS update | precise | 751.1 | 375.9 | 380.6 | 334.2 | 367.7 |
| | fast | 752.7 | 382.1 | 377.4 | 339.3 | 377.2 |
| Culling, box, 0.2% visible | precise | 257.6 | 78.4 | 78.9 | 47.9 | 35.0 |
| | fast | 266.5 | 79.0 | 78.7 | 47.8 | 34.3 |
| Culling, box, 23.9% visible | precise | 434.1 | 78.9 | 79.4 | 47.8 | 34.9 |
| | fast | 435.7 | 78.7 | 79.3 | 47.9 | 34.4 |
| Culling, box, 100% visible | precise | 645.7 | 79.2 | 79.3 | 47.9 | 34.9 |
| | fast | 647.4 | 79.8 | 79.1 | 47.8 | 34.4 |
| Culling, opposing pairs | precise | 578.9 | 160.1 | 157.0 | 87.9 | 38.2 |
| | fast | 579.5 | 143.2 | 152.5 | 87.7 | 38.1 |
| Culling, general | precise | 540.7 | 186.6 | 180.9 | 90.7 | 48.1 |
| | fast | 531.2 | 172.6 | 178.2 | 91.3 | 48.2 |
| Culling, dense | precise | 536.4 | 186.3 | 180.4 | 111.6 | 64.7 |
| | fast | 543.8 | 172.6 | 178.5 | 113.2 | 64.7 |

Time in nanoseconds for 257 entities, which fit in the cache, with aligned buffers:

| Kernel | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Squared distance | precise | 74 | 76 | 76 | 58 | 50 |
| | fast | 74 | 76 | 76 | 58 | 50 |
| TRS update | precise | 1,184 | 347 | 340 | 211 | 171 |
| | fast | 1,190 | 347 | 345 | 192 | 174 |
| Culling, box | precise | 984 | 213 | 213 | 132 | 87 |
| | fast | 990 | 216 | 213 | 132 | 87 |

Time in nanoseconds for one call with a single object, averaged over 256 objects:

| Function | Math | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `cross` | precise | 2.1 | 2.1 | 2.1 | 2.1 | 2.1 |
| | fast | 2.1 | 2.1 | 2.1 | 2.1 | 2.1 |
| `normalize` | precise | 8.7 | 3.0 | 3.3 | 3.3 | 3.3 |
| | fast | 8.7 | 2.6 | 2.9 | 2.9 | 2.9 |
| `lerp` | precise | 22.6 | 2.5 | 3.0 | 2.8 | 2.8 |
| | fast | 6.2 | 2.5 | 2.8 | 2.8 | 2.7 |
| `nlerp` | precise | 9.0 | 7.9 | 7.9 | 7.9 | 7.9 |
| | fast | 8.7 | 7.6 | 7.6 | 7.6 | 7.6 |
| `slerp` | precise | 31.7 | 29.9 | 31.4 | 31.3 | 31.3 |
| | fast | 31.6 | 29.8 | 31.2 | 30.7 | 30.7 |
| `mul(quat, quat)` | precise | 10.6 | 2.0 | 2.7 | 3.3 | 3.3 |
| | fast | 10.6 | 2.0 | 2.7 | 3.3 | 3.3 |
| `rotate` | precise | 29.5 | 3.1 | 3.1 | 3.1 | 3.1 |
| | fast | 29.6 | 3.1 | 3.1 | 3.0 | 3.0 |
| `axis_angle` | precise | 16.1 | 11.2 | 11.0 | 10.9 | 10.9 |
| | fast | 23.1 | 10.9 | 10.7 | 10.5 | 10.5 |
| `to_quat` | precise | 33.5 | 33.5 | 33.5 | 32.7 | 32.4 |
| | fast | 33.1 | 33.1 | 33.3 | 32.2 | 31.9 |
| `mul(mat4, vec4)` | precise | 2.9 | 2.5 | 4.4 | 4.3 | 4.3 |
| | fast | 2.9 | 2.5 | 4.4 | 4.3 | 4.3 |
| `mul(mat4, mat4)` | precise | 80.8 | 12.1 | 12.1 | 11.7 | 15.7 |
| | fast | 80.6 | 11.9 | 12.3 | 11.6 | 15.6 |
| `trs` | precise | 14.0 | 17.2 | 17.7 | 18.1 | 17.4 |
| | fast | 13.6 | 17.5 | 17.6 | 17.9 | 17.4 |
| `inverse` | precise | 49.9 | 49.7 | 50.0 | 46.7 | 52.9 |
| | fast | 51.3 | 51.1 | 51.1 | 49.6 | 52.6 |
| `look_at` | precise | 59.5 | 33.4 | 35.1 | 35.3 | 40.3 |
| | fast | 79.6 | 32.4 | 34.3 | 33.8 | 39.3 |
| `perspective_rz` | precise | 22.8 | 22.7 | 22.8 | 23.1 | 24.1 |
| | fast | 23.2 | 23.2 | 23.3 | 23.5 | 24.4 |
| `frustum_planes` | precise | 62.4 | 59.4 | 61.1 | 65.0 | 67.0 |
| | fast | 68.2 | 62.6 | 63.6 | 67.5 | 68.9 |

- **Fast math** changes little, because the batch kernels calculate in the same order in both modes. 88 of the 95 pairs in the first three tables differ by 5% or less. With SIMD, no function for single objects takes more than 7% longer. With scalar code, `axis_angle` takes 1.4 times as long and `look_at` 1.3 times.
- **Culling** gains the most from wide registers. The scalar loop stops at the first plane that rejects a sphere, so its time depends on the visibility. The SIMD time hardly does.
- **TRS update** is limited by memory for large arrays. There all SIMD modes take about the same time. For arrays that fit in the cache, wider registers help. The scalar time for the large aligned array varied between 550 and 900 µs from run to run, so do not derive a speedup from it.
- **Squared distance** is limited by memory for large arrays in every mode.
- **Single objects**. With SIMD, `rotate` is 9 times faster, `mat4 * mat4` 5 to 7 times, the quaternion product 3 to 5 times, `normalize` 2.6 to 2.9 times and `look_at` 1.5 to 1.8 times. `trs` takes 20% to 30% longer with SIMD, and `mat4 * vec4` about 50% longer with SSE4.2 and wider. Both take less than 20 ns. The functions that calculate in `double` or call `sin` and `cos` gain little.
- **SSE4.2** brings no gain over SSE2 for the batch kernels.
- **Alignment** matters for large TRS updates. Buffers shifted by one float take about 40% to 80% more time in the SIMD modes.

The runs used MSVC 19.50 x64 Release on an Intel Core i7-1180G7 laptop with Windows 11, on 28 December 2026. Each value is the median of 15 process runs, and each run reports the median of nine samples. The modes took turns in rotating order. Other programs used about 5% of the CPU. Treat differences below 5% as noise.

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

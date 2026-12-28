# RC1 batch benchmarks

## AVX-512 culling follow-up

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

Use a Windows x64 MSVC developer shell on an AVX-512-capable host. CMake fetches dependencies as described in the [README](README.md).

```powershell
cmake --preset avx512
cmake --build --preset avx512
ctest --preset avx512
cmake --build --preset avx512 --target benchmark
```

Use `scalar`, `windows-msvc`, `sse42` or `avx2` to compare other backends on suitable hardware. The benchmark prints the selected architecture and lane count. The `cull_us` column measures the selected implementation. The `reference_cull_us` column measures the double-precision scalar oracle.

Measurements used MSVC 19.50 x64 Release, C++17, xsimd 14.0.0 and 16 float lanes. The benchmark warms each kernel and reports the median of nine samples. Offset 0 aligns float buffers to 64 bytes. Offset 1 advances them by one float. The follow-up table takes the median of six process runs per implementation, rotating execution order. Historical columns used the same updated harness with saved copies of the earlier headers. The commands above reproduce the current code. Local timings depend on host load and memory layout.

## Initial x86 comparison

These earlier measurements capture the regression before the AVX-512 follow-up. Values are median microseconds over three runs of nine samples for 100,003 aligned entities. Arrows run from the original implementation to the first parity version.

| Profile | Reported backend | TRS | Box culling | Paired culling | General culling |
| --- | --- | ---: | ---: | ---: | ---: |
| scalar | scalar | 1095.7 | 642.0 | 785.5 | 728.7 |
| windows-msvc | sse2 | 392.2 → 308.6 | 271.2 → 102.2 | 258.2 → 165.2 | 258.9 → 215.8 |
| sse42 | sse2 | 384.9 → 311.4 | 267.7 → 92.2 | 252.0 → 170.8 | 252.4 → 208.6 |
| avx2 | fma3+avx2 | 292.7 → 301.2 | 105.7 → 51.4 | 116.6 → 98.8 | 106.9 → 105.0 |
| avx512 | avx512bw | 262.0 → 265.6 | 75.6 → 42.7 | 76.4 → 75.6 | 76.1 → 100.6 |

The MSVC SSE4.2 profile sets the compiler flag. xsimd reported SSE2 for this build. The profile now runs the SSE4.2 code. Three runs of each profile on a laptop with other load showed no clear difference in speed between the two. At 257 entities the TRS medians improved across the four x86 profiles. Large AVX2 and AVX-512 TRS results were slightly slower. Distance medians for the aligned box case were 36–39 µs.

## Inverse and distance follow-up

The [cross-platform review](HANDOVER.md#cross-platform-review) replaced the algorithm of `inverse` and removed fused multiply-add from `distance_sq`.

A single `inverse` call fell from **176.4 ns to 68.1 ns**. Its accuracy did not change. Against a 113-bit reference, the largest error is 6.0e-8 of the largest element in the same column. The comparison covers 1.4 million matrices, among them transforms with scales from 1e-3 to 1e3, view-projection products and rows scaled by 1e10.

`distance_sq` now returns the same bits in a SIMD lane and in the scalar remainder. The table shows the median time of one call before and after the change. Lower is faster.

| Entities | SSE2 | AVX2 | AVX-512 |
| --- | ---: | ---: | ---: |
| 256 | 83 → 83 ns | 42 → 50 ns | 40 → 32 ns |
| 1,024 | 341 → 341 ns | 171 → 208 ns | 158 → 125 ns |
| 100,003 | 58.0 → 56.5 µs | 58.4 → 57.4 µs | 58.2 → 59.8 µs |

AVX2 pays about 20% for arrays that fit in the cache. The large array is limited by memory, so the instruction count makes no difference there.

These runs compare the earlier and the current headers in the same program. They used GCC 13.3 with `-O3` on Linux and an Intel Xeon at 2.8 GHz in a virtual machine. Do not compare them with the MSVC results above.

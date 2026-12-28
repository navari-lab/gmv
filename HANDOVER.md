# Astra 6.3 handover

## Start here

Continue from the existing working tree. Read [SPEC.md](SPEC.md), then [SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) before changing code. The [README](README.md) has the configured build commands. The five public headers and test suite already implement the RC1 contract.

The current backend uses xsimd with four lanes for Tier A and native width for Tier B. Batch loops have scalar tails. The next phase needs a complete scalar backend and measured, platform-specific SIMD optimization.

## Verified Windows baseline

MSVC x64 passed `windows-msvc`, `debug`, `sanitize`, `sse42`, `avx2` and `avx512` with CTest. The batch benchmark checked 100,003 entities with 4, 8 and 16 lanes. The distribution headers compiled independently under MSVC C++17 with `/W4 /WX /permissive-`. The cleanup script was exercised in a fixture with an unrelated directory present.

Debug assertions run in isolated processes. The Windows test probe disables CRT abort dialogs and the wrapper rejects timeouts. Preserve the Release fallback checks when modifying these paths.

The Windows sanitizer profile runs ASan. Combined ASan and UBSan, Linux, macOS, Android, iOS, ARM64 and SVE execution remain open. VS Code task definitions were checked as JSON. Running them in the editor remains open.

## Next phase

1. **Reproduce the baseline.** Run the host preset and benchmark before modifying code. Record compiler, ISA, lane count and timings. Use [test_gmv_oracle.cc](tests/test_gmv_oracle.cc) for independent math, [test_gmv_glm.cc](tests/test_gmv_glm.cc) for coordinate-conditioned comparisons and [test_gmv_edges.cc](tests/test_gmv_edges.cc) for gmv-specific outcomes.
2. **Implement scalar fallback.** Support a forced scalar build and automatic fallback when no compatible SIMD backend is available. Keep the public type layout, names, indexing, projection conventions and batch interfaces identical. Make a scalar-only build work without xsimd headers. Cover all Tier A operations and all three batch kernels. Isolate backend selection consistently across translation units.
3. **Establish parity.** Run the same suite on scalar and SIMD builds. Compare visibility bytes exactly, including tangency on oblique planes, invalid spheres and tails. Check threshold boundaries, overflow and zero count. Use the documented tolerances for floating-point math. Exercise unaligned buffers and odd counts with sanitizers.
4. **Optimize by measurement.** Profile x86 SSE4.2, AVX2 and AVX-512, then ARM64 NEON and fixed-width SVE. Keep Tier A at four float lanes and Tier B native. Avoid unsupported ISA instructions on baseline hosts. Measure aligned and offset inputs, different visibility rates and sizes from single elements to large ECS batches. Keep improvements backed by repeated Release runs on the intended hardware. Start with [benchmark.cc](tools/benchmark.cc).
5. **Verify other platforms.** Use the matching configure, build and test presets. Run `sanitize` with GCC or Clang for the combined ASan and UBSan gate. On Android set `ANDROID_NDK_HOME`, select an authorized adb device and run `ctest --preset android-arm64`. On macOS use a booted arm64 simulator for `ctest --preset ios-simulator`. For physical iOS, build `ios-arm64` and use a locally signed host to run the suites. Keep signing and device settings local. Record unavailable hardware as pending.
6. **Update the reference.** Document backend selection, any contract clarifications and actual platform results. Recheck the public headers, dependency downloads, `dist` output and VS Code tasks. Keep reproducible tooling under `tools/` and scratch work under `tmp/`.

## Commit boundaries for the owner

The working tree is unstaged. The owner will create and sign the commits. Suggested phases follow.

1. Define the RC1 contract and edge-case reference.
2. Harden the five public headers and implement batch TRS.
3. Add scalar oracles, GLM comparisons, assertion tests and the batch benchmark.
4. Add CMake profiles, dependency management, mobile runners, VS Code tasks and the README.
5. Add scalar fallback and parity tests.
6. Optimize individual ISA paths with benchmark evidence and update verification records.

## Stop point

Stop after the scalar and optimized paths pass the available gates and the handover records the results and outstanding platform checks. If a required device or toolchain is unavailable, finish the independent checks and identify the exact pending preset. Leave the working tree for owner review and signing. Stop before commits, tags, publication or a version change.

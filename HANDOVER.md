# RC1 backend handover

Read [SPEC.md](SPEC.md) and [SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) before changing the implementation. [README.md](README.md) lists the build, test, dependency and distribution commands.

## Implementation

- [Backend selection](inc/gmv/detail/backend.h) chooses a fixed four-component implementation for Tier A. The scalar preset works without xsimd. The default direct-include path falls back automatically if compatible headers or SIMD support are absent. Compile all translation units with the same backend, ISA and precise floating-point options.
- [Batch kernels](inc/gmv/gmv_batch.h) use a single-entity scalar loop or native-width SIMD with a scalar remainder. The four-lane TRS path copies translations separately. Wider kernels store translations with each block. Unit quaternion components are doubled once per entity.
- Sphere culling recognizes paired XYZ bounds, reuses projections for opposing normals and handles general six-plane frusta. Ordered float arithmetic keeps boundary comparisons consistent. Eight-lane blocks can reject the whole group after the first plane pair. Mask output uses four-bit expansion, AVX-512 byte masks where available, NEON narrowing or SVE narrowing stores.
- [Parity tests](tests/test_gmv_edges.cc) cover all four-bit visibility patterns, oblique tangency, invalid input, offset buffers and scalar remainders. [The benchmark](tools/benchmark.cc) validates all three kernels against independent scalar calculations. Run it from the matching build preset with `--target benchmark`.

## Local results

MSVC x64 C++17 passed CTest in `scalar`, `windows-msvc`, `sse42`, `avx2`, `avx512`, `debug` and `sanitize`. The standalone scalar consumer compiled without xsimd. The Debug assertion probes run in isolated processes with CRT abort dialogs disabled. The wrapper rejects timeouts.

The separate scalar ASan run also passed. Reproduce it with the following commands.

```sh
cmake --preset sanitize -B builds/scalar-asan -DGMV_ISA=scalar
cmake --build builds/scalar-asan
ctest --test-dir builds/scalar-asan --output-on-failure
```

### Benchmark measurements

See [BENCHMARKS.md](BENCHMARKS.md) for the original x86 comparison and the AVX-512 follow-up. The current AVX-512 culling loop chains comparisons in mask registers and detects an exact +Z/−Z depth pair independently of the side planes. The benchmark includes six fully oblique planes to exercise the unrestricted path.

## Remaining platform work

- Use `linux-gcc`, `macos-arm64`, `arm64` and `sve` on compatible hosts. Check the reported backend and lane count. The SVE preset assumes 256-bit vectors. Repeat with `-DGMV_ISA=scalar` in a separate build directory. Run `sanitize` with GCC or Clang for ASan and UBSan.
- Use `android-arm64` with the NDK and an authorized adb device, then `ctest --preset android-arm64`. Use `ios-simulator` with a booted arm64 simulator, then `ctest --preset ios-simulator`. Build `ios-arm64` and use a locally signed host for physical device runs.
- ARM and mobile paths await compilation, execution and timing on those targets. Confirm the NEON and SVE visibility stores with mixed masks and offset buffers. Validate VS Code tasks interactively on the intended hosts.

## Stop point

Leave source, tests, tools and documentation for owner review and signing. Include the entire `inc/gmv` tree, including `detail/backend.h`, when staging the implementation. The owner controls commits, tags and publication. Keep RC1 until the remaining platform gates have results.

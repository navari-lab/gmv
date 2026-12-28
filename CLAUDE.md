# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

gmv is a header-only C++17 math library for Vulkan 1.1 and later. The library is `inc/gmv`. Everything else tests, measures or packages it.

## Owner rules

- The owner commits, signs, tags and publishes. Do not run `git commit`, `git tag` or `git push`. Leave changes uncommitted in the working tree.
- Do not credit Claude: no Co-Authored-By trailer, session link or "Generated with" text, also not in a suggested commit message.
- Scratch work goes in `./tmp`, which git ignores, and nowhere else. Move a script worth keeping to `./tools`.
- Update every affected document in the same pass as a change. The table below says which.
- The owner works in Git Bash on Windows. Give commands for Bash, not for PowerShell or cmd.
- Keep the version at 1.0.0-RC1. The owner ends the release candidate.

## Commands

Every build uses a CMake preset and goes to `builds/<preset>`. `cmake --list-presets` shows the ones for this host. On Windows, work in an x64 MSVC developer shell. The first configure downloads the pinned dependencies to `third-party`.

```sh
cmake --preset linux-gcc               # windows-msvc or macos-arm64 on those hosts
cmake --build --preset linux-gcc
ctest --preset linux-gcc               # test suite, self-checking benchmark and CMake package

builds/linux-gcc/gmv_tests "Inverse*"  # one test case by name
builds/linux-gcc/gmv_tests "[batch]"   # or by tag

cmake --build --preset linux-gcc --target benchmark
cmake --build --preset linux-gcc --target dist   # stage the headers in dist/
cmake -P tools/check-docs.cmake        # links and math in the Markdown files
```

After a change to the headers, run these presets:

- `scalar` and the native preset, because each covers one backend.
- `debug`, because only Debug registers the assertion probes, and `sanitize`.
- `sse42`, `avx2` and `avx512`, as far as the CPU supports them. Each one selects different batch code.

CI treats warnings as errors, except on macOS and iOS. Pass `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` to do the same.

## Architecture

```text
detail/backend.h   chooses xsimd or scalar code, defines f32x4, detects fast math
  detail/fast_math.h    finiteness checks and rounding that survive fast math
  gmv_types.h      vectors, quat, mat4, constants, ABI checks
    gmv_ops.h      vec4 and quat math, normalize, slerp, transpose, inverse
      gmv_transform.h   vec3 helpers, products, TRS, look_at, projections
        gmv_compat.h    GLM-style names that only forward
    gmv_batch.h    structure-of-arrays kernels and frustum planes, independent of gmv_ops.h
```

**Two tiers.** Tier A handles single objects and always uses four lanes, so its types keep one ABI for every instruction set. Tier B, `gmv::batch`, uses the widest register that the compiler enables and finishes with a scalar loop.

**Two backends.** `GMV_DETAIL_SIMD` selects xsimd or scalar code at compile time. Tier A is written once, against `f32x4`, `detail::fma`, `detail::reduce_add` and `detail::pick`, which reorders lanes. The scalar `f32x4` therefore needs the same interface as the xsimd type.

**Batch kernels exist twice.** `distance_sq` and `frustum_cull_sphere` have a SIMD loop and a scalar loop, and both must change together. Culling also has separate SIMD paths for boxes, for paired normals, for general planes and for AVX-512. `trs_update` instantiates one template for both loops.

**Two math modes.** Users may compile a file with `-ffast-math`, `-ffinite-math-only` or `/fp:fast`. The headers detect that from compiler macros. For options that define no macro, users define `GMV_FAST_MATH=1`, and the CMake target property of the same name does it for them. In this mode, `GMV_DETAIL_BEGIN_FUNCTIONS` opens the inline namespace `gmv::fast_math`, so the linker never mixes these functions with precise ones. Put every function between that macro and `GMV_DETAIL_END_FUNCTIONS`, and every type outside. GCC and Clang get empty `asm` statements as optimization barriers. MSVC has none and compiles the regions between `GMV_DETAIL_PRECISE_PUSH` and `GMV_DETAIL_MATH_POP` with precise math. It does not inline between precise and fast code on its own, so mark small functions that cross the border with `GMV_DETAIL_FORCE_INLINE`. Use `GMV_DETAIL_SIMD_INLINE` for normalization, because forced inlining makes its scalar code up to three times slower with MSVC. Hide an `f32x4` input with `GMV_DETAIL_OPAQUE`, not `detail::opaque`, because the call alone doubles the time of `slerp` in a scalar MSVC build. The culling loops use `GMV_DETAIL_UNFUSED_PUSH` instead, which only turns off fused multiply-add. MSVC keeps the written order of SIMD operations there, but not of plain `float` code.

**Source build and package.** `gmv_compile_options` in `cmake/gmv-options.cmake` chooses the compiler options. `CMakeLists.txt` calls it for a source build, and `cmake/gmv-config.cmake.in` calls it in the project that runs `find_package(gmv)`. Change an option only there. The function has to work with CMake 3.15.

## Numeric rules

- Batch kernels return the same bits in a lane, in the remainder loop, on every backend and on every platform. Do not use `fma` in `gmv_batch.h` and do not reorder a sum.
- Fast math removes `std::isfinite` and comparisons that detect NaN. Use `detail::is_finite`, `is_finite_above` or `all_finite`, also in code that looks precise, because the linker can pick the fast copy of a `std` function. Pass inputs through `detail::opaque` before such a check. In the kernels, load with `detail::load` and `splat` and calculate with `detail::exact`.
- Two tests compare a hash of results with a constant. One covers the batch kernels, the other one every other function that SPEC.md calls reproducible. Add new functions of that kind to it. A mismatch means that the results changed. Find the cause before you consider a new constant.
- `mul` with a matrix, `lerp`, `nlerp` and `slerp` may differ in the last bits between targets. [SPEC.md](SPEC.md) section 4.1 lists the functions that must not.
- `detail::reduce_add` adds `(x + y) + (z + w)`. xsimd groups differently on SSE2 and WebAssembly, and the difference moves a vector across the normalization cutoff.
- The thresholds in SPEC.md section 5 are part of the API.
- Invalid input never produces NaN or infinity. Normalization returns zero or the identity, and `look_at` returns the identity. `inverse` and the projections assert in Debug and return the identity in Release.
- The headers must stay valid C++17 for GCC 9, Clang 10 and MSVC 19.29, also without exceptions and RTTI.
- System headers define macros such as `min`, `max`, `near`, `far` and `minor`. Do not use these names in `inc/gmv`.

## Tests

- `test_gmv_oracle.cc` compares with independent double-precision code, `test_gmv_glm.cc` with GLM, and `test_gmv_edges.cc` covers fallbacks, limits and parity.
- `test_gmv_fast_math.cc` compares `fast_math_calls.cc`, the one file with fast math, with precise code in the same program. Add every new function to the table in `gmv_calls.h`.
- Put a check of a Release fallback inside `#ifdef NDEBUG`. The same input aborts in Debug.
- To cover the assertion, add an operation to `test_gmv_assert.cc` and to the `assert-` loop in `CMakeLists.txt`. The probe passes only if the message contains `gmv` followed by the operation name.
- The CTest entry `package` installs gmv and builds `tests/package` with `find_package(gmv)`, for native builds only.
- Build random inputs from integers, as the `Random` helper does. Library distributions differ between platforms.

## Documentation

| Change | Update |
| --- | --- |
| Function, formula or threshold | [SPEC.md](SPEC.md) and the header comment. Section 2 holds the formula of every public function. |
| Edge case, fallback or platform requirement | [SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) and SPEC.md section 5 |
| Preset, option, dependency or tool | [README.md](README.md) |
| Platform result, open risk or test command | [HANDOVER.md](HANDOVER.md) |
| Kernel speed | [BENCHMARKS.md](BENCHMARKS.md), with old and new code measured on the same machine |

GitHub runs Markdown before it renders math. Put display math in a `math` fence and inline math in ``$`...`$``. Other forms lose backslashes and underscores. `\operatorname` and `\boldsymbol` do not render there, so use `\mathrm` and `\mathbf`.

## CI

[ci.yml](.github/workflows/ci.yml) builds and tests on Linux, Windows, macOS, the iOS simulator, WebAssembly and QEMU. It also covers the oldest supported toolchain, direct use of the headers and whole programs with fast math. The jobs use the presets, so the same commands reproduce a failure locally. Add a new job to the `needs` list of `passed`, the one check that branch protection has to require. Actions are pinned to commit hashes.

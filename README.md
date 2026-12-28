# gmVulkan (gmv)

[![CI](https://github.com/lwdjohari/gmv/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/lwdjohari/gmv/actions/workflows/ci.yml)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)](#build-and-test)
[![Vulkan 1.1+](https://img.shields.io/badge/Vulkan-1.1%2B-AC162C?logo=vulkan&logoColor=white)](SPEC.md)
[![CMake 3.25+](https://img.shields.io/badge/CMake-3.25%2B-064F8C?logo=cmake&logoColor=white)](#build-and-test)
[![Header-only](https://img.shields.io/badge/library-header--only-2EA44F)](#use)
[![Version 1.0.0-RC1](https://img.shields.io/badge/version-1.0.0--RC1-F39C12)](HANDOVER.md)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](LICENSE)
[![SIMD: SSE, AVX2, AVX-512, NEON, SVE, WebAssembly](https://img.shields.io/badge/SIMD-SSE%20%7C%20AVX2%20%7C%20AVX--512%20%7C%20NEON%20%7C%20SVE%20%7C%20WebAssembly-6F42C1)](#backends)
[![Platforms: Windows, Linux, macOS, Android, iOS, WebAssembly](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS%20%7C%20Android%20%7C%20iOS%20%7C%20WebAssembly-555555)](#profiles)

A Mathlib that targets for strictly Vulkan 1.1 & cross-platforms native C++17 math library powered by xsimd,  
built to eliminate OpenGL legacy baggage, macro footguns (GLM_FORCE_*), and std140/std430 silent padding bugs    
across cross-platform engines (Windows, Linux, Android, macOS, and future WebGPU/WGSL targets).  

**1.0.0-RC1** is a header-only C++17 math library for Vulkan 1.1 and later. It supports xsimd for four-lane vector math and native-width batch kernels, plus a portable scalar backend. The public API lives in five `.h` files under `inc/gmv`.

## Features

The SIMD column shows how a feature uses vector registers when a SIMD backend is active. "4 lanes" works on one object at a time. "Full width" processes as many entities per step as the widest enabled register holds. The scalar backend supports every feature in this table.

| Feature | What you get | SIMD | Why it exists | Benefit |
| --- | --- | --- | --- | --- |
| **Types and memory** | | | | |
| Core types | `vec2`, `vec3`, `vec4`, `quat`, `mat4` | 4 lanes for `vec4`, `quat`, `mat4` | CPU and shader code must agree on the layout. | Matrices are column-major as in SPIR-V, so you upload them without a transpose. |
| Stable layout | Fixed size and alignment on every instruction set | – | Wider registers often change the size of math types. | AVX2 and AVX-512 builds keep the same data layout as SSE2 builds. |
| GPU layout check | `is_gpu_aligned_v<T>` | – | Wrong alignment in a uniform or storage block corrupts data silently. | A `static_assert` finds a struct with the wrong alignment at compile time. |
| **Single objects** | | | | |
| Vectors | Arithmetic, `dot`, `cross`, `length`, `normalize`, `lerp` | 4 lanes for `vec4`, `normalize` and `lerp` | Every camera, light and physics step needs them. | `normalize` returns zero for a vector without a usable direction, never NaN. |
| Quaternions | `mul`, `rotate`, `normalize`, `conjugate`, `nlerp`, `slerp`, `axis_angle`, `to_mat4`, `to_quat` | 4 lanes, except the last three | Animation, cameras and physics combine and blend rotations. | `rotate` turns a vector without a matrix. Interpolation takes the shorter arc. The order `(x, y, z, w)` matches glTF 2.0. |
| Matrices | `mul`, `transpose`, `inverse` | 4 lanes for `mul` | Transforms combine and undo matrices all the time. | `inverse(m)` works in double precision and detects singular matrices at every scale. `inverse(m, min_determinant)` also rejects a determinant below your own limit. |
| Transforms and view | `translate`, `scale`, `trs`, `look_at` | Partly 4 lanes | Every object and every camera needs a matrix. | `look_at` still works if the view direction is parallel to the up vector. |
| Projections | `perspective_zo`, `ortho_zo` | – | Vulkan uses the depth range [0, 1], OpenGL uses [−1, 1]. | The matrices fit Vulkan without a correction matrix or a macro. |
| Reverse-Z | `perspective_rz`, `perspective_rz_inf`, `ortho_rz` | – | Standard depth loses precision far from the camera. | Much less z-fighting in large scenes with a floating-point depth buffer. |
| **Many entities** | | | | |
| Batch transforms | `batch::trs_update` | Full width | Building matrices one by one is slow for thousands of entities. | Up to 6.9× faster than scalar with AVX-512. |
| Batch culling | `batch::frustum_cull_sphere` | Full width | Hidden objects should not cost draw calls. | 8× to 20× faster than scalar for a box with AVX-512, depending on the visibility. |
| Frustum planes | `batch::frustum_planes` | – | Culling needs the six planes of the camera. A wrong sign hides objects at one edge of the screen. | One call for every projection, also for Reverse-Z and an infinite far plane. |
| Batch distances | `batch::distance_sq` | Full width | Level of detail, sorting and range checks need many distances. | One call covers a whole array. Up to 1.5× faster than scalar with AVX-512. |
| Any array alignment | Separate float arrays, any count | Full width | Engine data is rarely aligned to 64 bytes. | You pass existing arrays without copying them. |
| **Reliability** | | | | |
| Reproducible results | Same bits on every platform for all batch kernels and most functions | – | Lockstep multiplayer and replays break if two machines differ in one bit. | You can build a simulation on the functions listed in [SPEC.md](SPEC.md#41-reproducible-results). |
| Safe fallbacks | Zero or identity for the invalid inputs in the [edge-case guide](SPEC_EDGE_CASES.md) | – | One NaN can spread through a whole scene. | Release builds keep running. In Debug, `inverse` and the projections stop with an assertion. |
| Fast math | `-ffast-math`, `-ffinite-math-only` and `/fp:fast` | – | Many engines use these options, and they remove ordinary checks for NaN. | All safe fallbacks still work. Files with and without fast math can share one program. |
| **Integration** | | | | |
| Header-only | Five public headers, C++17 | – | Engines have their own build systems. | You add one include path. There is no library to build or link. |
| CMake package | `find_package(gmv)`, or a subproject | – | Large projects install their libraries once and share them. | The compiler options fit your compiler, not the one that installed gmv. |
| Scalar backend | Automatic, or `GMV_FORCE_SCALAR=1` | Not used | Some targets have no supported SIMD. | The same code compiles without xsimd. |
| Wide platform support | Windows, Linux, macOS, Android, iOS, WebAssembly | SSE2 to AVX-512, NEON, SVE, WebAssembly | One engine often ships on several platforms. | One API everywhere. The [profiles](#profiles) show what each target needs. |
| GLM-style names | `gmv::compat` with `lookAt`, `mix`, `mat4_cast` and more | Same as the function behind it | Existing code often uses GLM. | Less to rewrite when you move from GLM. |

The speedups come from the [benchmarks](BENCHMARKS.md#current-results-in-every-mode) on one laptop.

## Dependency downloads

**CMake fetches enabled dependencies from GitHub during configuration.** The first configure needs network access unless you provide local sources. CMake uses FetchContent and verifies each archive against its pinned SHA-256 hash in [CMakeLists.txt](CMakeLists.txt). Sources and download metadata go into `./third-party`.

| Dependency | Version | Use |
| --- | --- | --- |
| [xsimd](https://github.com/xtensor-stack/xsimd/tree/14.0.0) | 14.0.0 | Public headers and SIMD backend |
| [Catch2](https://github.com/catchorg/Catch2/tree/v3.8.1) | 3.8.1 | Test runner |
| [GLM](https://github.com/g-truc/glm/tree/1.0.1) | 1.0.1 | Test reference for valid inputs |

Set `-DGMV_TESTS=OFF` for a library-only build. The default library build fetches xsimd alone. For a dependency-free build, run `cmake --preset scalar -DGMV_TESTS=OFF`. Re-enable tests with `-DGMV_TESTS=ON` when reusing that build directory. For offline configuration, pass `-DFETCHCONTENT_SOURCE_DIR_XSIMD=<source-directory>` and, for tests, the corresponding `FETCHCONTENT_SOURCE_DIR_CATCH2` and `FETCHCONTENT_SOURCE_DIR_GLM` paths. Verify local sources separately.

## Build and test

Use CMake 3.25 or later, Ninja and a C++17 compiler. GCC 9, Clang 10 and MSVC 19.29 are the oldest supported versions. On Windows, use an x64 MSVC Developer PowerShell or Developer Command Prompt. To work in Git Bash, open the x64 Native Tools Command Prompt and run `"C:\Program Files\Git\bin\bash.exe" -l` there. If MinGW is also on the `PATH`, add `-DCMAKE_CXX_COMPILER=cl` when you configure any preset other than `windows-msvc`. To use clang-cl, add `-DCMAKE_CXX_COMPILER=clang-cl`. The examples use the Windows release profile. Substitute a matching preset on other hosts.

```sh
cmake --preset windows-msvc
cmake --build --preset windows-msvc --target build-deps
cmake --build --preset windows-msvc
ctest --preset windows-msvc
cmake --build --preset windows-msvc --target benchmark
cmake --build --preset windows-msvc --target dist
```

The normal build includes the dependencies. The separate `build-deps` command prepares Catch2 and its test runner. Build artifacts go into `./builds/<preset>`. The `dist` target stages gmv and any enabled xsimd headers under `./dist/include`, their licenses in `./dist/share/licenses` and the CMake package in `./dist/share/cmake/gmv`. Use `./tmp` for scratch work.

To clear fetched sources, stop active builds and run either cleanup command below. The cleanup applies across presets. Reconfigure each preset before its next build.

```sh
cmake -P tools/clean-deps.cmake
cmake --build --preset windows-msvc --target clean-deps
```

## Backends

The default CMake profile supplies xsimd 14. Direct header users get the scalar implementation automatically when compatible xsimd headers or a supported four-lane target are absent. Selection happens at compile time. Use a baseline target for portable executables. Build ISA-specific binaries for machines that support the requested features.

To test without xsimd, use the scalar preset. It applies `GMV_FORCE_SCALAR=1` to consumers of `gmv::gmv`. For direct includes, define that macro consistently across the binary to force scalar execution even when xsimd is installed. Check `gmv::kUseSimd` and `gmv::batch::kLanes` for the selected implementation. GCC and Clang need `-ffp-contract=off`, which the CMake target passes. Files compiled with `-ffast-math`, `-ffinite-math-only` or `/fp:fast` need no other option. The guide to [fast math](SPEC_EDGE_CASES.md#fast-math) explains what changes there. For WebAssembly, compile with `-msimd128`, or gmv selects the scalar implementation. The edge-case guide lists all [platform requirements](SPEC_EDGE_CASES.md#platform-requirements).

```sh
cmake --preset scalar -DGMV_TESTS=ON
cmake --build --preset scalar
ctest --preset scalar
cmake --build --preset scalar --target benchmark
```

## Performance

Median time per call, and the speedup over the scalar mode. Lower times are faster.

| Kernel | Entities | Scalar | SSE2 | SSE4.2 | AVX2 | AVX-512 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| TRS update | 257 | 1,184 ns | 347 ns (3.4×) | 340 ns (3.5×) | 211 ns (5.6×) | 171 ns (6.9×) |
| Culling, axis-aligned box | 100,003 | 439 µs | 75 µs (5.9×) | 75 µs (5.9×) | 42 µs (10.5×) | 32 µs (13.8×) |
| Culling, general frustum | 100,003 | 537 µs | 182 µs (3.0×) | 178 µs (3.0×) | 85 µs (6.3×) | 48 µs (11.3×) |
| `mat4 * mat4` | 1 | 81 ns | 12 ns (6.7×) | 12 ns (6.7×) | 12 ns (6.9×) | 16 ns (5.1×) |
| `rotate` | 1 | 30 ns | 3.1 ns (9.5×) | 3.1 ns (9.5×) | 3.1 ns (9.5×) | 3.1 ns (9.5×) |

The numbers come from MSVC 19.50 on an Intel Core i7-1180G7 laptop. Fast math (`/fp:fast`) takes about the same time. Large TRS updates are limited by memory, so wider registers help most in arrays that fit in the cache. [BENCHMARKS.md](BENCHMARKS.md) has every mode with and without fast math, all kernels, single objects and the method.

## Profiles

| Preset | Target |
| --- | --- |
| `windows-msvc`, `linux-gcc`, `macos-arm64` | Release builds for MSVC, GCC and Apple Clang |
| `scalar` | Portable C++17 math and single-entity batch loops. Tests use Catch2 and GLM. |
| `debug`, `release` | Native toolchain. Debug checks assertions in isolated processes. |
| `sanitize` | MSVC AddressSanitizer on Windows. GCC or Clang AddressSanitizer and UndefinedBehaviorSanitizer elsewhere. |
| `sse42`, `avx2`, `avx512` | x86 profiles. Use CPU support matching the selected ISA. On Windows, SSE4.2 requires MSVC 19.44 or clang-cl. AVX-512 requires GCC 10 or later. |
| `arm64`, `sve` | ARMv8-A and fixed 256-bit SVE with GCC or Clang |
| `android-arm64` | Android NDK, arm64-v8a, API 26. Set `ANDROID_NDK_HOME` and use an authorized adb device. |
| `ios-simulator`, `ios-arm64` | Xcode and Ninja, iOS 15 or later, arm64. Use a booted simulator for CTest. Device builds require a locally signed host for execution. |
| `wasm` | WebAssembly SIMD with Emscripten. Set `EMSDK` to the emsdk folder. CTest runs both programs in Node.js. |

Use `cmake --list-presets` for the available configure profiles. The benchmark prints the active backend and median microseconds over nine samples. It checks distances, TRS coefficients and visibility bytes against scalar calculations for 1, 257 and 100,003 entities. Offset 0 means 64-byte alignment and offset 1 shifts float buffers by one element. The shapes cover axis-aligned boxes, opposing oblique planes, general frusta with axis-aligned depth and six fully oblique planes. A second list shows the nanoseconds per call of functions for single objects. See [benchmark results and methodology](BENCHMARKS.md).

## Continuous integration

[The workflow](.github/workflows/ci.yml) runs for pushes to `main` and for pull requests. It tests the presets on Linux and Windows for x64 and arm64, and on macOS, the iOS simulator and WebAssembly. Under QEMU it tests SVE, Armv7, RISC-V and big-endian s390x. Further jobs cover GCC 9 and Clang 10, flush-to-zero mode, direct use of the headers, whole programs with fast math and the documentation. The Android and iOS device programs are compiled but not run. The `All checks` job succeeds only if every other job does.

## VS Code

Install the recommended CMake Tools extension. Select matching configure, build and test presets from the Command Palette using **CMake: Select Configure Preset**, **CMake: Select Build Preset** and **CMake: Select Test Preset**. On Windows, use an MSVC developer shell to launch VS Code.

Use **Tasks: Run Task** for `gmv: Configure and fetch`, `gmv: Build dependencies`, `gmv: Clean dependencies`, `gmv: Build`, `gmv: Test`, `gmv: Benchmark` and `gmv: Stage distribution`. The benchmark task runs on native hosts. Mobile test presets run the benchmark through CTest.

## Use

Link `gmv::gmv` from a CMake subproject or from the package in `dist`, or add `dist/include` to your include path. Use consistent ISA flags throughout a binary. Files with and without fast math may share it.

For the package, build the `dist` target and set `CMAKE_PREFIX_PATH` to the `dist` folder when you configure your project. The package needs CMake 3.15 or later.

```cmake
find_package(gmv 1.0 CONFIG REQUIRED)
target_link_libraries(engine PRIVATE gmv::gmv)
```

The package uses the instruction set of the preset that staged it. To choose another one, set `GMV_ISA` before `find_package`, for example with `-DGMV_ISA=avx2`. A package from the `scalar` preset has no SIMD backend. The toolchain files for Android, iOS and WebAssembly restrict the search for packages, so set `gmv_DIR` to `dist/share/cmake/gmv` there.

```cpp
#include <gmv/gmv_batch.h>
#include <gmv/gmv_compat.h>

const auto projection = gmv::perspective_rz_inf(gmv::radians(60.0f), 16.0f / 9.0f, 0.1f);
const auto view = gmv::look_at({0, 2, 5}, {0, 0, 0}, {0, 1, 0});
const auto model = gmv::trs({1, 0, 0}, gmv::quat::identity(), {1, 1, 1});
const auto clip = gmv::mul(gmv::mul(gmv::mul(projection, view), model), gmv::vec4(0, 0, 0, 1));

// The planes of the camera in world space, for batch::frustum_cull_sphere
const auto frustum = gmv::batch::frustum_planes(gmv::mul(projection, view));
```

Matrices use column-major storage and column vectors. The view is right-handed with −Z forward and +Y up. Standard projections map depth to [0, 1]. Reverse-Z maps the near plane to 1 and the far plane to 0. Use a zero depth clear and a greater-depth comparison for Reverse-Z. For Vulkan framebuffer Y inversion, set `viewport.y = height` and `viewport.height = -height`.

Quaternions use `(x, y, z, w)`. Supply unit rotations to `rotate`, `to_mat4` and TRS. `mul(a, b)` applies `b` first, for matrices and for quaternions. Keep packed `vec3` in CPU or vertex data. Use `vec4` for uniform and storage blocks and verify aggregate offsets against the shader layout. For uploads, copy the object's bytes directly.

The [specification](SPEC.md) defines the ABI and gives the formula of every function. The [edge-case guide](SPEC_EDGE_CASES.md) documents fallback behavior, platform requirements and GLM comparisons. The [handover](HANDOVER.md) records verification and the next engineering phase. To check the links and the math syntax in these files, run `cmake -P tools/check-docs.cmake`.

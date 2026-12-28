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

**1.0.0-RC1** is a header-only C++17 math library for Vulkan 1.1 and later. It supports xsimd for four-lane vector math and native-width batch kernels, plus a portable scalar backend. The public API lives in five `.h` files under `inc/gmv`.

## Dependency downloads

**CMake fetches enabled dependencies from GitHub during configuration.** The first configure needs network access unless you provide local sources. CMake uses FetchContent and verifies each archive against its pinned SHA-256 hash in [CMakeLists.txt](CMakeLists.txt). Sources and download metadata go into `./third-party`.

| Dependency | Version | Use |
| --- | --- | --- |
| [xsimd](https://github.com/xtensor-stack/xsimd/tree/14.0.0) | 14.0.0 | Public headers and SIMD backend |
| [Catch2](https://github.com/catchorg/Catch2/tree/v3.8.1) | 3.8.1 | Test runner |
| [GLM](https://github.com/g-truc/glm/tree/1.0.1) | 1.0.1 | Test reference for valid inputs |

Set `-DGMV_TESTS=OFF` for a library-only build. The default library build fetches xsimd alone. For a dependency-free build, run `cmake --preset scalar -DGMV_TESTS=OFF`. Re-enable tests with `-DGMV_TESTS=ON` when reusing that build directory. For offline configuration, pass `-DFETCHCONTENT_SOURCE_DIR_XSIMD=<source-directory>` and, for tests, the corresponding `FETCHCONTENT_SOURCE_DIR_CATCH2` and `FETCHCONTENT_SOURCE_DIR_GLM` paths. Verify local sources separately.

## Build and test

Use CMake 3.25 or later, Ninja and a C++17 compiler. GCC 9, Clang 10 and MSVC 19.29 are the oldest supported versions. On Windows, use an x64 MSVC Developer PowerShell or Developer Command Prompt. If MinGW is also on the `PATH`, add `-DCMAKE_CXX_COMPILER=cl` when you configure any preset other than `windows-msvc`. To use clang-cl, add `-DCMAKE_CXX_COMPILER=clang-cl`. The examples use the Windows release profile. Substitute a matching preset on other hosts.

```sh
cmake --preset windows-msvc
cmake --build --preset windows-msvc --target build-deps
cmake --build --preset windows-msvc
ctest --preset windows-msvc
cmake --build --preset windows-msvc --target benchmark
cmake --build --preset windows-msvc --target dist
```

The normal build includes the dependencies. The separate `build-deps` command prepares Catch2 and its test runner. Build artifacts go into `./builds/<preset>`. The `dist` target stages gmv and any enabled xsimd headers under `./dist/include` with their licenses in `./dist/share/licenses`. Use `./tmp` for scratch work.

To clear fetched sources, stop active builds and run either cleanup command below. The cleanup applies across presets. Reconfigure each preset before its next build.

```sh
cmake -P tools/clean-deps.cmake
cmake --build --preset windows-msvc --target clean-deps
```

## Backends

The default CMake profile supplies xsimd 14. Direct header users get the scalar implementation automatically when compatible xsimd headers or a supported four-lane target are absent. Selection happens at compile time. Use a baseline target for portable executables. Build ISA-specific binaries for machines that support the requested features.

To test without xsimd, use the scalar preset. It applies `GMV_FORCE_SCALAR=1` to consumers of `gmv::gmv`. For direct includes, define that macro consistently across the binary to force scalar execution even when xsimd is installed. Check `gmv::kUseSimd` and `gmv::batch::kLanes` for the selected implementation. Use precise floating-point settings including `-ffp-contract=off` on GCC or Clang to preserve plane comparison order. The headers stop a build that uses `-ffast-math` or `/fp:fast`. For WebAssembly, compile with `-msimd128`, or gmv selects the scalar implementation. The edge-case guide lists all [platform requirements](SPEC_EDGE_CASES.md#platform-requirements).

```sh
cmake --preset scalar -DGMV_TESTS=ON
cmake --build --preset scalar
ctest --preset scalar
cmake --build --preset scalar --target benchmark
```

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

Use `cmake --list-presets` for the available configure profiles. The benchmark prints the active backend and median microseconds over nine samples. It checks distances, TRS coefficients and visibility bytes against scalar calculations for 1, 257 and 100,003 entities. Offset 0 means 64-byte alignment and offset 1 shifts float buffers by one element. The shapes cover axis-aligned boxes, opposing oblique planes, general frusta with axis-aligned depth and six fully oblique planes. See [benchmark results and methodology](BENCHMARKS.md).

## Continuous integration

[The workflow](.github/workflows/ci.yml) runs for pushes to `main` and for pull requests. It tests the presets on Linux and Windows for x64 and arm64, and on macOS, the iOS simulator and WebAssembly. Under QEMU it tests SVE, Armv7, RISC-V and big-endian s390x. Further jobs cover GCC 9 and Clang 10, flush-to-zero mode, direct use of the headers and the documentation. The Android and iOS device programs are compiled but not run. The `All checks` job succeeds only if every other job does.

## VS Code

Install the recommended CMake Tools extension. Select matching configure, build and test presets from the Command Palette using **CMake: Select Configure Preset**, **CMake: Select Build Preset** and **CMake: Select Test Preset**. On Windows, use an MSVC developer shell to launch VS Code.

Use **Tasks: Run Task** for `gmv: Configure and fetch`, `gmv: Build dependencies`, `gmv: Clean dependencies`, `gmv: Build`, `gmv: Test`, `gmv: Benchmark` and `gmv: Stage distribution`. The benchmark task runs on native hosts. Mobile test presets run the benchmark through CTest.

## Use

Link `gmv::gmv` from a CMake subproject or add `dist/include` to your include path. Use consistent ISA flags throughout a binary and preserve precise floating-point semantics.

```cpp
#include <gmv/gmv_compat.h>

const auto projection = gmv::perspective_rz_inf(gmv::radians(60.0f), 16.0f / 9.0f, 0.1f);
const auto view = gmv::look_at({0, 2, 5}, {0, 0, 0}, {0, 1, 0});
const auto model = gmv::trs({1, 0, 0}, gmv::quat::identity(), {1, 1, 1});
const auto clip = gmv::mul(gmv::mul(gmv::mul(projection, view), model), gmv::vec4(0, 0, 0, 1));
```

Matrices use column-major storage and column vectors. The view is right-handed with −Z forward and +Y up. Standard projections map depth to [0, 1]. Reverse-Z maps the near plane to 1 and the far plane to 0. Use a zero depth clear and a greater-depth comparison for Reverse-Z. For Vulkan framebuffer Y inversion, set `viewport.y = height` and `viewport.height = -height`.

Quaternions use `(x, y, z, w)`. Supply unit rotations to `to_mat4` and TRS. Keep packed `vec3` in CPU or vertex data. Use `vec4` for uniform and storage blocks and verify aggregate offsets against the shader layout. For uploads, copy the object's bytes directly.

The [specification](SPEC.md) defines the ABI and gives the formula of every function. The [edge-case guide](SPEC_EDGE_CASES.md) documents fallback behavior, platform requirements and GLM comparisons. The [handover](HANDOVER.md) records verification and the next engineering phase. To check the links and the math syntax in these files, run `cmake -P tools/check-docs.cmake`.

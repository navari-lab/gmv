# gmVulkan (gmv)

**1.0.0-RC1** is a header-only C++17 math library for Vulkan 1.1 and later. It uses xsimd for four-lane vector math and native-width batch kernels. The public API lives in five `.h` files under `inc/gmv`.

## Dependency downloads

**CMake fetches dependencies from GitHub during configuration.** The first configure needs network access unless you provide local sources. CMake uses FetchContent and verifies each archive against its pinned SHA-256 hash in [CMakeLists.txt](CMakeLists.txt). Sources and download metadata go into `./third-party`.

| Dependency | Version | Use |
| --- | --- | --- |
| [xsimd](https://github.com/xtensor-stack/xsimd/tree/14.0.0) | 14.0.0 | Public headers and SIMD backend |
| [Catch2](https://github.com/catchorg/Catch2/tree/v3.8.1) | 3.8.1 | Test runner |
| [GLM](https://github.com/g-truc/glm/tree/1.0.1) | 1.0.1 | Test reference for valid inputs |

Set `-DGMV_TESTS=OFF` for a library-only build. This fetches xsimd alone. For offline configuration, pass `-DFETCHCONTENT_SOURCE_DIR_XSIMD=<source-directory>` and, for tests, the corresponding `FETCHCONTENT_SOURCE_DIR_CATCH2` and `FETCHCONTENT_SOURCE_DIR_GLM` paths. Verify local sources separately.

## Build and test

Use CMake 3.25 or later, Ninja and a C++17 compiler. On Windows, use an x64 MSVC Developer PowerShell or Developer Command Prompt. The examples use the Windows release profile. Substitute a matching preset on other hosts.

```sh
cmake --preset windows-msvc
cmake --build --preset windows-msvc --target build-deps
cmake --build --preset windows-msvc
ctest --preset windows-msvc
cmake --build --preset windows-msvc --target benchmark
cmake --build --preset windows-msvc --target dist
```

The normal build includes the dependencies. The separate `build-deps` command prepares Catch2 and its test runner. Build artifacts go into `./builds/<preset>`. The `dist` target stages gmv and xsimd headers under `./dist/include` with their licenses in `./dist/share/licenses`. Use `./tmp` for scratch work.

To clear fetched sources, stop active builds and run either cleanup command below. The cleanup applies across presets. Reconfigure each preset before its next build.

```sh
cmake -P tools/clean-deps.cmake
cmake --build --preset windows-msvc --target clean-deps
```

## Profiles

| Preset | Target |
| --- | --- |
| `windows-msvc`, `linux-gcc`, `macos-arm64` | Release builds for MSVC, GCC and Apple Clang |
| `debug`, `release` | Native toolchain. Debug checks assertions in isolated processes. |
| `sanitize` | MSVC AddressSanitizer on Windows. GCC or Clang AddressSanitizer and UndefinedBehaviorSanitizer elsewhere. |
| `sse42`, `avx2`, `avx512` | x86 profiles. Use CPU support matching the selected ISA. The MSVC SSE4.2 profile requires a recent compiler with `/arch:SSE4.2`. |
| `arm64`, `sve` | ARMv8-A and fixed 256-bit SVE with GCC or Clang |
| `android-arm64` | Android NDK, arm64-v8a, API 26. Set `ANDROID_NDK_HOME` and use an authorized adb device. |
| `ios-simulator`, `ios-arm64` | Xcode, iOS 15 or later, arm64. Use a booted simulator for CTest. Device builds require a locally signed host for execution. |

Use `cmake --list-presets` for the available configure profiles. The native benchmark compares every TRS coefficient and sphere visibility result for 100,003 entities with scalar calculations. The timings are local measurements.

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

The [specification](SPEC.md) defines the ABI and math. The [edge-case guide](SPEC_EDGE_CASES.md) documents fallback behavior and GLM comparisons. The [handover](HANDOVER.md) records verification and the next engineering phase.

# RC1 backend handover

Read [SPEC.md](SPEC.md) and [SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) before changing the implementation. [README.md](README.md) lists the build, test, dependency and distribution commands. [CLAUDE.md](CLAUDE.md) holds the rules for coding agents.

## Implementation

- [Backend selection](inc/gmv/detail/backend.h) chooses a fixed four-component implementation for Tier A. The scalar preset works without xsimd. The default direct-include path falls back automatically if compatible headers or SIMD support are absent. Compile all translation units with the same backend and ISA.
- [Fast math](inc/gmv/detail/fast_math.h) support has three parts. Functions compiled with fast math have their own inline namespace, so the linker keeps them apart from precise ones. GCC and Clang get empty `asm` statements that hide a value from the optimizer. MSVC compiles `distance_sq`, `trs_update`, `inverse`, `look_at` and the projections with precise math through `float_control`, and the culling loops without fused multiply-add.
- [Batch kernels](inc/gmv/gmv_batch.h) use a single-entity scalar loop or native-width SIMD with a scalar remainder. Both round in the same order, so a result never depends on the array position or the instruction set. The four-lane TRS path copies translations separately. Wider kernels store translations with each block. Unit quaternion components are doubled once per entity.
- Sphere culling recognizes paired XYZ bounds, reuses projections for opposing normals and handles general six-plane frusta. Ordered float arithmetic keeps boundary comparisons consistent. Eight-lane blocks can reject the whole group after the first plane pair. Mask output uses four-bit expansion, AVX-512 byte masks where available, NEON narrowing or SVE narrowing stores.
- The [quaternion product](inc/gmv/gmv_ops.h), the [rotation of a vector](inc/gmv/gmv_transform.h) and the [frustum planes](inc/gmv/gmv_batch.h) use no fused multiply-add, so their results are reproducible. The planes come from the rows of the matrix, in double precision.
- [Parity tests](tests/test_gmv_edges.cc) cover all four-bit visibility patterns, oblique tangency, invalid input, offset buffers and scalar remainders. They also hash the results of every reproducible function. [The benchmark](tools/benchmark.cc) validates all three kernels against independent scalar calculations. Run it from the matching build preset with `--target benchmark`.
- [The build](CMakeLists.txt) shares fetched sources between presets and keeps one download step per CMake generator. Compiler flags apply to C++ sources only. An explicit ISA profile fails to compile if another backend gets selected.
- [The CMake package](cmake/gmv-config.cmake.in) chooses the compiler options in the project that uses it, with the same [function](cmake/gmv-options.cmake) as a source build. A [test](tests/check_package.cmake) installs the package and builds a [small project](tests/package/CMakeLists.txt) with it.
- [CI](.github/workflows/ci.yml) runs the presets on every push to `main` and every pull request. Branch protection needs only the `All checks` job.

## RC1 hardening review

- **Normalization**. SSE2 now adds XY and ZW before combining the two sums. The original XZ and YW grouping rounded the regression vector one ULP above the cutoff. At squared length `1e-12f`, vectors return zero and quaternions return identity. [Backend](inc/gmv/detail/backend.h)
- **Interpolation and camera**. `lerp` preserves both endpoints and uses a weighted blend when the difference overflows. `look_at` halves the endpoints before retrying an overflowing separation and computes the view offset in double precision. The tests cover opposite maximum finite floats. [Transforms](inc/gmv/gmv_transform.h)
- **Projection**. A nonzero coefficient that rounds to zero now triggers the invalid projection guard. Infinite Reverse-Z retains its intentional zero depth coefficient. [Edge cases](SPEC_EDGE_CASES.md) · [Regression tests](tests/test_gmv_edges.cc)

## Cross-platform review

A second review covered every header, the build files and the tests. It found and fixed the following.

- **Inverse**. Elimination still inverted some singular matrices. In a run over 1,737,941 of them it returned a result for 199,319. The function now divides the adjugate by the determinant and compares the determinant with its own rounding error. None of these matrices passes now, and the call takes 40% of the earlier time. [Operations](inc/gmv/gmv_ops.h)
- **Small scales**. `inverse` also had a fixed limit of `1e-12` for the determinant. It rejected valid matrices, such as a uniform scale below `1e-4` or an orthographic box above 15,874 units. The comparison with the rounding error does not need that limit, so `inverse(m)` no longer has one. Unity, Unreal, Godot and Cocos document no such limit either. A caller who wants one uses `inverse(m, min_determinant)`, and `inverse(m, 1e-12f)` gives the same bits as before. [Rules and limits](SPEC_EDGE_CASES.md#extreme-ranges-and-singular-inputs)
- **Distance**. SIMD lanes used fused multiply-add and the scalar remainder did not. About 11% of random inputs gave a result that depended on the array position. [Batch kernels](inc/gmv/gmv_batch.h)
- **Normalization**. Vectors with an overflowing squared length were divided by their largest component, which could round differently from the same direction at a normal length. The scale is now an exact power of two.
- **Slerp**. A weight near the end of the float range gave NaN, because its angle overflowed. The function now returns the identity.
- **Compiler options**. The headers turn off contraction for Visual Studio 2019. They compile after `<windows.h>` without `NOMINMAX`. [Backend](inc/gmv/detail/backend.h)
- **Fast math**. With `-ffast-math` the original headers lost their checks for NaN and infinity. All fallbacks now work with `-ffast-math`, `-ffinite-math-only` and `/fp:fast`, and files with and without these options can share a program. [Rules and limits](SPEC_EDGE_CASES.md#fast-math)
- **WebAssembly**. A build without `-msimd128` did not compile, and the horizontal sum had the grouping problem of SSE2. The new `wasm` preset tests the SIMD backend.
- **CMake**. Versions 3.25.0 and 3.25.1 could not configure the project. A second generator in the same checkout failed. The targets `dist`, `build-deps`, `clean-deps` and `benchmark` clashed with those of a parent project.
- **xsimd project**. The build ran the CMake project of xsimd. It needs a C compiler, and the one that CMake picks does not work next to clang-cl. It also built its own tests if a parent project had set the common option `BUILD_TESTS`. The build now takes only the headers.
- **SSE4.2 on Windows**. clang-cl ignored the compiler option. MSVC accepted it but defines no macro for it, so xsimd selected SSE2. The preset now defines `__SSE4_2__`. The tests compare the selected backend with the preset, no longer only the number of lanes.
- **iOS**. The presets use Ninja like all others, so one checkout can build every preset.
- **Specification**. The formulas use the notation that GitHub renders correctly. The earlier notation lost backslashes and underscores there. Section 2 covers every public function, and a script compared the formulas with the code.

Four new test cases fail on the earlier headers: the scale of a normalized vector, singular matrices of mixed scale, the inverse at small scales, and equal bits in lanes and remainder. A fifth covers the limit of `inverse(m, min_determinant)`. With GCC 13, all four fast-math test cases fail without the new checks.

## Results

The current code passed all 40 test cases and the benchmark checks on these targets. MSVC 19.44 and the 32-bit MSVC build last ran before the second `inverse`, the quaternion product, `rotate` and `frustum_planes` were added.

| Target | Compiler | Run on |
| --- | --- | --- |
| x86-64 with SSE2, SSE4.2, AVX2, AVX-512 and scalar code | GCC 9, 10, 13 and 14, Clang 10, 14, 18 and 20. AVX-512 needs GCC 10. | Linux |
| x86-64 with SSE2, SSE4.2, AVX2, AVX-512 and scalar code | MSVC 19.50 | Windows |
| x86-64 with SSE2, AVX2 and AVX-512 | MSVC 19.44 | Windows |
| x86-64 with SSE2, SSE4.2 and AVX2 | clang-cl 18 | Windows |
| x86-32 with SSE2 | Clang 18 on Linux, MSVC 19.50 on Windows | Linux, Windows |
| arm64 with NEON and scalar code | GCC 13, and Clang 18 with NEON | QEMU |
| SVE with 128, 256 and 512 bits, Armv7 NEON | GCC 13, Clang 18 and 20 | QEMU |
| RISC-V, ppc64le and big-endian s390x | GCC 13 | QEMU |
| WebAssembly SIMD | Emscripten 7.0.5 | Node.js |

The Debug and sanitizer builds passed on Linux and Windows, and the flush-to-zero build passed on Linux. Link-time optimization passed with GCC and MSVC. No build gave a warning. With MSVC 19.50, every header also compiles on its own in C++17, C++20 and the latest mode, with and without exceptions and RTTI. CMake 3.25.0, 3.28, 3.31 and 4.5.2 configured the project. Projects with the installed package built with CMake 3.15, 3.16, 3.18, 3.22, 3.25, 3.28 and 4.5, GCC 9 to 14, Clang 10 to 20 and Emscripten.

The clang-cl 18 builds needed the definition `_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH`, because the installed standard library asks for Clang 19. Microsoft does not support that combination. The Windows image of CI brings a newer clang-cl and needs no override.

[The first CI run](https://github.com/lwdjohari/gmv/actions/runs/52287407959) passed all 46 jobs on 28 December 2026 in five minutes. It ran the version before fast-math support, which had 27 test cases. **Apple platforms, Windows on Arm and Arm hardware have results from that run only.** The next run repeats them with the current code. **Android and iOS devices remain untested.** CI only compiles the programs for them.

See [BENCHMARKS.md](BENCHMARKS.md) for the measurements.

## Open decisions

- **FMA with MSVC**. For four lanes, xsimd uses FMA only if the compiler defines `__FMA__` and `__SSE__`, and MSVC defines neither. In a test on two MSVC versions, defining both made a chain of matrix products 7% to 38% faster but `mat4 * mat4` on its own up to 33% slower. The presets therefore do not define them.
- **Missing operations**. No function builds a quaternion from an axis and an angle or from a matrix. Callers have to write their own.

## Cross-platform test commands

CI runs most of these commands. Use them to reproduce a failure or to test other hardware. Use a shell at the repository root on each target host. Install CMake 3.25 or later, Ninja and a C++17 compiler. The first configure fetches the pinned dependencies unless you supply local sources. Run each block in order and stop on a failed command. Use separate build directories for different toolchains.

CTest runs the oracle suite and the benchmark. Native builds also install the CMake package and build a small project with it. Use `-V` to see the backend, lane count and timings. Expect three passing entries in native Release builds, nine in native Debug builds and two in cross-compiled and mobile builds. Record the compiler, backend, lane count and results. Check mixed visibility masks, offset buffers, tangent spheres and partial blocks on NEON and SVE. [Presets](CMakePresets.json) · [Test registration](CMakeLists.txt)

### Windows with MSVC

Use an x64 developer shell. Repeat the block with `scalar`, `sse42`, `avx2`, `avx512`, `debug` and `sanitize` in place of `windows-msvc`. Add `-DCMAKE_CXX_COMPILER=cl` to the first command of each if MinGW is on the `PATH`.

```sh
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc -V
```

### Linux with GCC

```sh
cmake --preset linux-gcc -DGMV_TESTS=ON
cmake --build --preset linux-gcc
ctest --preset linux-gcc -V
```

For x86-64, run only the profiles supported by the host CPU. AVX2 requires FMA. The GCC AVX-512 profile targets Skylake AVX-512.

```sh
cmake --preset sse42 -DCMAKE_CXX_COMPILER=g++
cmake --build --preset sse42
ctest --preset sse42 -V

cmake --preset avx2 -DCMAKE_CXX_COMPILER=g++
cmake --build --preset avx2
ctest --preset avx2 -V

cmake --preset avx512 -DCMAKE_CXX_COMPILER=g++
cmake --build --preset avx512
ctest --preset avx512 -V
```

### macOS on Apple silicon

Use a native arm64 shell with Apple Clang. Expect four NEON lanes.

```sh
cmake --preset macos-arm64 -DGMV_TESTS=ON
cmake --build --preset macos-arm64
ctest --preset macos-arm64 -V
```

### Linux ARM64 and SVE

Run the ARMv8-A profile on an AArch64 host with GCC. Expect four NEON lanes.

```sh
cmake --preset arm64 -DCMAKE_CXX_COMPILER=g++ -DGMV_TESTS=ON
cmake --build --preset arm64
ctest --preset arm64 -V
```

The SVE profile requires a Linux AArch64 host with SVE and a 256-bit vector length for the test process. Check the default length in bytes. Run the remaining commands when the value is `32`. Expect eight float lanes.

```sh
cat /proc/sys/abi/sve_default_vector_length
cmake --preset sve -DCMAKE_CXX_COMPILER=g++ -DGMV_TESTS=ON
cmake --build --preset sve
ctest --preset sve -V
```

### Native scalar, Debug and sanitizer checks

Run this block once per Linux or macOS host with its native compiler. The scalar run should report one lane. The sanitizer preset enables ASan and UBSan with GCC or Clang. The last three commands run the same sanitizer checks on the scalar backend.

```sh
cmake --preset scalar -DGMV_TESTS=ON
cmake --build --preset scalar
ctest --preset scalar -V

cmake --preset debug -DGMV_TESTS=ON
cmake --build --preset debug
ctest --preset debug -V

cmake --preset sanitize -DGMV_TESTS=ON
cmake --build --preset sanitize
ctest --preset sanitize -V

cmake --preset sanitize -B builds/scalar-asan -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/scalar-asan
ctest --test-dir builds/scalar-asan --no-tests=error -V
```

### Android arm64

Set `ANDROID_NDK_HOME` to the installed NDK root. Put `adb` on `PATH` and connect an authorized arm64-v8a device or emulator with API 26 or later. With multiple devices, set `ANDROID_SERIAL` to the serial reported by `adb devices`. CTest pushes each executable to the device, runs it and removes the temporary copy. [Android runner](tools/run-android.cmake)

```sh
adb devices
adb shell getprop ro.product.cpu.abi
adb shell getprop ro.build.version.sdk
cmake --preset android-arm64 -DGMV_TESTS=ON
cmake --build --preset android-arm64
ctest --preset android-arm64 -V

cmake --preset android-arm64 -B builds/android-scalar -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/android-scalar
ctest --test-dir builds/android-scalar --no-tests=error -V
```

### iOS simulator

Use Xcode and Ninja on Apple silicon with one booted arm64 iOS simulator running iOS 15 or later. CTest uses `xcrun simctl spawn booted` for both executables.

```sh
xcrun simctl list devices booted
xcrun simctl bootstatus booted -b
cmake --preset ios-simulator -DGMV_TESTS=ON
cmake --build --preset ios-simulator
ctest --preset ios-simulator -V

cmake --preset ios-simulator -B builds/ios-simulator-scalar -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/ios-simulator-scalar
ctest --test-dir builds/ios-simulator-scalar --no-tests=error -V
```

### Physical iOS device

The `ios-arm64` preset builds unsigned arm64 test and benchmark executables for iOS 15 or later. The repository supplies a simulator runner. Physical execution requires a separate signed Xcode test host. First compile both device variants.

```sh
cmake --preset ios-arm64 -DGMV_TESTS=ON
cmake --build --preset ios-arm64 --target gmv_tests gmv_bench
cmake --preset ios-arm64 -B builds/ios-device-scalar -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/ios-device-scalar --target gmv_tests gmv_bench
```

For a local signed XCTest host, set `GMV_IOS_PROJECT` to its `.xcodeproj` path, `GMV_IOS_SCHEME` to the scheme that runs the oracle and benchmark, and `GMV_IOS_UDID` to the target device identifier. The host must integrate the gmv tests and benchmark and report their failures. Run the command for each configured backend. The device build alone verifies compilation. [Xcode command-line testing](https://developer.apple.com/library/archive/technotes/tn2339/_index.html)

```sh
xcodebuild -project "$GMV_IOS_PROJECT" -scheme "$GMV_IOS_SCHEME" -showdestinations
xcodebuild test -project "$GMV_IOS_PROJECT" -scheme "$GMV_IOS_SCHEME" \
  -configuration Release -destination "platform=iOS,id=$GMV_IOS_UDID"
```

### WebAssembly

Install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) with emsdk and set `EMSDK` to its folder. CTest runs both programs in Node.js. Expect four lanes.

```sh
cmake --preset wasm -DGMV_TESTS=ON
cmake --build --preset wasm
ctest --preset wasm -V
```

### Other CPUs under QEMU

The example tests big-endian s390x on Ubuntu. The `emulated` job in the [workflow](.github/workflows/ci.yml) lists the compiler and QEMU arguments for SVE, Armv7 and RISC-V.

```sh
sudo apt-get install g++-s390x-linux-gnu qemu-user
cmake --preset release -B builds/s390x -DCMAKE_SYSTEM_NAME=Linux \
  -DCMAKE_CXX_COMPILER=s390x-linux-gnu-g++ \
  "-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-s390x;-L;/usr/s390x-linux-gnu"
cmake --build builds/s390x
ctest --test-dir builds/s390x --no-tests=error -V
```

### VS Code

Interactive VS Code task checks also remain open. Select the matching configure, build and test presets before running the shared tasks. [VS Code tasks](.vscode/tasks.json)

## Stop point

Leave source, tests, tools and documentation for owner review and signing. Include the entire `inc/gmv` tree, including `detail/backend.h`, when staging the implementation. The owner controls commits, tags and publication. Keep RC1 until the remaining platform gates have results.

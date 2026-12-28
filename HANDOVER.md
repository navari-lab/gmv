# RC1 backend handover

Read [SPEC.md](SPEC.md) and [SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) before changing the implementation. [README.md](README.md) lists the build, test, dependency and distribution commands.

## Implementation

- [Backend selection](inc/gmv/detail/backend.h) chooses a fixed four-component implementation for Tier A. The scalar preset works without xsimd. The default direct-include path falls back automatically if compatible headers or SIMD support are absent. Compile all translation units with the same backend, ISA and precise floating-point options.
- [Batch kernels](inc/gmv/gmv_batch.h) use a single-entity scalar loop or native-width SIMD with a scalar remainder. The four-lane TRS path copies translations separately. Wider kernels store translations with each block. Unit quaternion components are doubled once per entity.
- Sphere culling recognizes paired XYZ bounds, reuses projections for opposing normals and handles general six-plane frusta. Ordered float arithmetic keeps boundary comparisons consistent. Eight-lane blocks can reject the whole group after the first plane pair. Mask output uses four-bit expansion, AVX-512 byte masks where available, NEON narrowing or SVE narrowing stores.
- [Parity tests](tests/test_gmv_edges.cc) cover all four-bit visibility patterns, oblique tangency, invalid input, offset buffers and scalar remainders. [The benchmark](tools/benchmark.cc) validates all three kernels against independent scalar calculations. Run it from the matching build preset with `--target benchmark`.

## RC1 hardening review

- **Normalization**. SSE2 now adds XY and ZW before combining the two sums. The original XZ and YW grouping rounded the regression vector one ULP above the cutoff. At squared length `1e-12f`, vectors return zero and quaternions return identity. [Backend](inc/gmv/detail/backend.h)
- **Inverse**. Elimination cross-multiplies the remaining coefficients before dividing by the pivot. Repeated rows and columns now cancel in the regression matrix with a `1e10f` scale. Release returns identity. Debug runs the additional `assert-inverse-repeated` probe. [Operations](inc/gmv/gmv_ops.h) · [Assertion probe](tests/test_gmv_assert.cc)
- **Interpolation and camera**. `lerp` preserves both endpoints and uses a weighted blend when the difference overflows. `look_at` halves the endpoints before retrying an overflowing separation and computes the view offset in double precision. The tests cover opposite maximum finite floats. [Transforms](inc/gmv/gmv_transform.h)
- **Projection**. A nonzero coefficient that rounds to zero now triggers the invalid projection guard. Infinite Reverse-Z retains its intentional zero depth coefficient. [Edge cases](SPEC_EDGE_CASES.md) · [Regression tests](tests/test_gmv_edges.cc)

## Local results

After hardening, MSVC x64 C++17 passed CTest in `scalar`, `windows-msvc`, `sse42`, `avx2`, `avx512`, `debug` and `sanitize`. AVX-512 passed 35,308 assertions in 21 test cases. Debug passed all five CTest entries, including three isolated assertion probes. The standalone scalar consumer compiled without xsimd. The staged distribution headers matched the source files.

The separate scalar ASan run also passed. Reproduce it with the following commands.

```sh
cmake --preset sanitize -B builds/scalar-asan -DGMV_ISA=scalar
cmake --build builds/scalar-asan
ctest --test-dir builds/scalar-asan --output-on-failure
```

### Benchmark measurements

See [BENCHMARKS.md](BENCHMARKS.md) for the original x86 comparison and the AVX-512 follow-up. The current AVX-512 culling loop chains comparisons in mask registers and detects an exact +Z/−Z depth pair independently of the side planes. The benchmark includes six fully oblique planes to exercise the unrestricted path.

## Cross-platform test commands

These runs are pending. Use a shell at the repository root on each target host. Install CMake 3.25 or later, Ninja for the Ninja presets and a C++17 compiler. The first configure fetches the pinned dependencies unless you supply local sources. Run each block in order and stop on a failed command. Use separate build directories for different toolchains.

CTest runs the oracle suite and the benchmark. Use `-V` to see the backend, lane count and timings. Expect two passing entries in Release and five in native Debug. Record the compiler, backend, lane count and results. Check mixed visibility masks, offset buffers, tangent spheres and partial blocks on NEON and SVE. [Presets](CMakePresets.json) · [Test registration](CMakeLists.txt)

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

Use Xcode on Apple silicon with one booted arm64 iOS simulator running iOS 15 or later. CTest uses `xcrun simctl spawn booted` for both executables. The Xcode generator requires the Release configuration when running CTest by directory.

```sh
xcrun simctl list devices booted
xcrun simctl bootstatus booted -b
cmake --preset ios-simulator -DGMV_TESTS=ON
cmake --build --preset ios-simulator
ctest --preset ios-simulator -V

cmake --preset ios-simulator -B builds/ios-simulator-scalar -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/ios-simulator-scalar --config Release
ctest --test-dir builds/ios-simulator-scalar -C Release --no-tests=error -V
```

### Physical iOS device

The `ios-arm64` preset builds unsigned arm64 test and benchmark executables for iOS 15 or later. The repository supplies a simulator runner. Physical execution requires a separate signed Xcode test host. First compile both device variants.

```sh
cmake --preset ios-arm64 -DGMV_TESTS=ON
cmake --build --preset ios-arm64 --target gmv_tests gmv_bench
cmake --preset ios-arm64 -B builds/ios-device-scalar -DGMV_ISA=scalar -DGMV_TESTS=ON
cmake --build builds/ios-device-scalar --config Release --target gmv_tests gmv_bench
```

For a local signed XCTest host, set `GMV_IOS_PROJECT` to its `.xcodeproj` path, `GMV_IOS_SCHEME` to the scheme that runs the oracle and benchmark, and `GMV_IOS_UDID` to the target device identifier. The host must integrate the gmv tests and benchmark and report their failures. Run the command for each configured backend. The device build alone verifies compilation. [Xcode command-line testing](https://developer.apple.com/library/archive/technotes/tn2339/_index.html)

```sh
xcodebuild -project "$GMV_IOS_PROJECT" -scheme "$GMV_IOS_SCHEME" -showdestinations
xcodebuild test -project "$GMV_IOS_PROJECT" -scheme "$GMV_IOS_SCHEME" \
  -configuration Release -destination "platform=iOS,id=$GMV_IOS_UDID"
```

Interactive VS Code task checks also remain open. Select the matching configure, build and test presets before running the shared tasks. [VS Code tasks](.vscode/tasks.json)

## Stop point

Leave source, tests, tools and documentation for owner review and signing. Include the entire `inc/gmv` tree, including `detail/backend.h`, when staging the implementation. The owner controls commits, tags and publication. Keep RC1 until the remaining platform gates have results.

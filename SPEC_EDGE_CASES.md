# gmv 1.0.0-RC1 edge cases and test reference

The expected results below define the RC tests. GLM 1.0.1 supplies a second reference for valid inputs. The independent scalar oracle in [test_gmv_oracle.cc](tests/test_gmv_oracle.cc) uses double precision. [test_gmv_glm.cc](tests/test_gmv_glm.cc) compares valid results against GLM. [test_gmv_edges.cc](tests/test_gmv_edges.cc) covers gmv fallbacks and boundary conditions. [SPEC.md](SPEC.md) gives the formulas in section 2 and a summary of the fallbacks in section 5.

## Platform requirements

The results in this document hold for builds that meet these requirements. So do the [reproducible results](SPEC.md#41-reproducible-results).

- **Number format**. `float` is IEEE 754 binary32, which a `static_assert` checks. The CPU rounds to nearest, the default everywhere.
- **Fast math**. gmv supports `-ffast-math`, `-ffinite-math-only` and `/fp:fast`. Every fallback in this document works the same with them, but the last bits of some results change. See [fast math](#fast-math).
- **Contraction**. Without fast math, the compiler must not fuse a multiplication and an addition on its own. The CMake target passes `-ffp-contract=off` to GCC, Clang and clang-cl. Pass it yourself if you only add the include path. GCC and recent Clang versions otherwise fuse on every CPU with FMA, including arm64. MSVC needs no option. Visual Studio 2022 and later do not fuse by default, and the headers turn it off for Visual Studio 2019.
- **Subnormal numbers**. Engines often set the flush-to-zero and denormals-are-zero modes. The test suite passes in both modes. A subnormal input then counts as zero. NEON on Armv7 always flushes, but the scalar remainder loop does not. A subnormal batch result can therefore depend on the array position on that CPU, unless the program sets flush-to-zero mode.
- **32-bit x86**. Use SSE arithmetic, for example `-msse2 -mfpmath=sse` with GCC. MSVC does so by default. The x87 registers keep extra precision and change the results.
- **One instruction set per binary**. Compile every file of an executable or shared library with the same target flags and the same `GMV_FORCE_SCALAR` setting. Only the fast-math options may differ between files. The linker keeps one copy of each inline function, and an AVX-512 copy crashes on a CPU without AVX-512. To choose at run time, build one shared library per instruction set. `vec4`, `quat` and `mat4` have the same layout in all of them.
- **SVE**. The vector length of the CPU must equal the length given at compile time. The `sve` preset uses 256 bits.
- **WebAssembly**. Compile with `-msimd128`. Without it, gmv selects the scalar backend.
- **Alignment**. `vec4`, `quat`, `mat4` and `batch::Plane` need addresses divisible by 16. C++17 `new` and the standard containers provide them. Custom allocators and mapped buffers must do the same. Batch arrays work at any address that is valid for a float.
- **Windows**. `<windows.h>` may come before the headers, also without `NOMINMAX`. On Arm, MSVC gets the scalar backend, because it does not define `__ARM_NEON`.
- **Clang and GCC on Windows**. clang-cl must be recent enough for the installed MSVC standard library. Visual Studio 2022 17.14 requires Clang 19 and otherwise stops with error `STL1000`. GCC can misalign AVX registers on the stack ([GCC bug 54412](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=54412)). Use MSVC or clang-cl for the `avx2` and `avx512` profiles.
- **Threads**. The functions share no state. Several threads may process separate ranges of one batch, and the position of a split does not change any result.

## Fast math

With `-ffast-math`, `-ffinite-math-only` or `/fp:fast` the compiler assumes that NaN and infinity never occur. It may also reorder sums and fuse multiplications with additions. An ordinary check for NaN disappears from such a build. gmv tests the bits of a value instead and hides that test from the optimizer, or compiles the function with precise math on MSVC. [Implementation](inc/gmv/detail/fast_math.h)

| Behavior | With fast math |
| --- | --- |
| Fallbacks, assertions and culling of invalid spheres and planes | The same as without fast math |
| Batch kernels with SIMD | The same bits as without fast math |
| Batch kernels with scalar code | The same bits with MSVC. With GCC and Clang the last bits can differ. |
| Everything else | The last bits can differ, also between compilers. A value within rounding of a threshold can fall on the other side. |
| Memory layout of all types | The same |

- **Mixed programs**. Files with and without fast math can share one program. In a file with fast math, the functions are in the inline namespace `gmv::fast_math`. The linker therefore never replaces a precise function with a fast one. The types are the same, so both kinds of files can exchange them. Your own inline functions have no such separation. If a header of yours defines one and both kinds of files include it, the linker keeps either copy.
- **Checks in your own code**. gmv protects only its own functions. In a file with fast math, the compiler may treat `std::isnan(x)` and `x != x` as always false.
- **Constants**. The compiler may drop a NaN or infinity that it already knows at compile time, before gmv receives it. Recent GCC and Clang versions do. With link-time optimization, this includes a constant that a function in another file returns. The fallbacks hold for values that come from memory or from a calculation.
- **Other options**. Clang and GCC 11 report only `-ffast-math`, `-Ofast` and `-ffinite-math-only` to the code. If you use another option that relaxes floating-point math, define `GMV_FAST_MATH=1` for the same files. Examples are `-funsafe-math-optimizations` and `-ffast-math -fno-finite-math-only`. Without the macro, gmv treats such a file as precise, and its batch results can depend on the array position.
- **Pragmas**. Use a compiler option, not a pragma or function attribute around the include. gmv cannot detect those.
- **CMake**. The target `gmv::gmv` turns fused multiply-add off for every target that links it. If a whole target uses fast math, set its property `GMV_FAST_MATH` to `ON`. The rest of its code can then fuse again, and the property also defines the macro. gmv itself needs no option there. A generator expression limits the property to some configurations, for example `$<CONFIG:Release>`. Without the property, Clang also gets `-Wno-overriding-option`. Clang 20 otherwise warns about every file that combines the contraction option with `-ffast-math` or `-ffp-model=precise`.
- **Linker**. On Linux, GCC and Clang add startup code that sets the flush-to-zero and denormals-are-zero modes if the link command contains `-ffast-math`. This affects the whole program.

[test_gmv_fast_math.cc](tests/test_gmv_fast_math.cc) runs in every build. One source file of the test program uses fast math, and the tests compare each function in it with the precise one. They cover ordinary inputs, every fallback, NaN and infinity in each position, and the bits of the batch kernels.

## Coordinate conversion for GLM tests

Use explicit `glm::lookAtRH`, `glm::perspectiveRH_ZO`, `glm::infinitePerspectiveRH_ZO` and `glm::orthoRH_ZO`. Pass radians, keep +Y up, and use column vectors with forward along −Z. Compare `m[column][row]` directly. Vulkan applies the Y flip through the viewport. [GLM view](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_transform.inl#L136) · [GLM clip space](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_clip_space.inl)

For Reverse-Z, transform the double-precision GLM matrix by setting `m[c][2] = m[c][3] - m[c][2]` for each column. This implements `z' = w - z` before the perspective divide. Check both coefficients and depth at the near plane, an interior point and the far plane. For infinite Reverse-Z, check the limit using a large finite distance.

Construct GLM quaternions with `glm::dquat(q.w, q.x, q.y, q.z)` under default settings. Read components by name. Use an asymmetric unit quaternion to detect component swaps. For shortest-arc interpolation compare the signed result against the hemisphere of the first operand. [GLM quaternion declaration](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/type_quat.hpp) · [GLM rotation conversion](https://github.com/g-truc/glm/blob/1.0.1/glm/gtc/quaternion.inl)

Use absolute errors up to `1e-5` for ordinary inputs and `1e-4` for inverse and slerp. Check finiteness before any tolerance comparison. Check exact fallback values, visibility bytes and ABI separately. Use scale-aware comparisons for large values and well-conditioned matrices for numerical accuracy tests.

## GLM behavior and gmv expectations

| Operation | GLM 1.0.1 behavior | gmv test cases |
| --- | --- | --- |
| Vector normalization | Scales by reciprocal square root of the squared norm. Zero has no defined direction. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/func_geometric.inl#L81) | For vec3 and vec4, zero, subnormal and squared length ≤ `1e-12f` return zero. Just above the cutoff, expect unit length. Test large finite components whose squares overflow float. The direction must not depend on the scale. |
| Quaternion normalization | Nonpositive length gives identity. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/quaternion_geometric.inl) | Zero and squared length ≤ `1e-12f` produce `(0,0,0,1)`. Test a large finite quaternion and signed components. |
| View | Normalizes the forward vector and its cross product with up. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_transform.inl#L136) | Coincident or near-coincident eye and target return identity. For zero up or `abs(dot(f, normalize(up))) > 0.9999f`, use +Z when `abs(f.z) < 0.9f` and +X otherwise. Test both signs, orthonormality, eye at origin and target on −Z. |
| Slerp | Negates the second quaternion for negative dot. Near one it switches to a linear blend at `1 - epsilon`. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/quaternion_common.inl#L43) | Use unit inputs. Test identical, opposite, orthogonal and negative-dot pairs, endpoints, intermediate weights and weights outside [0, 1]. Use normalized linear interpolation when absolute dot exceeds `0.9995f`. Test both sides of this threshold. |
| Inverse | Divides the adjugate by the determinant. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/func_matrix.inl) | For either sign with absolute determinant ≤ `1e-12f`, assert in Debug and return identity in Release. Do the same if the determinant is within its rounding error. Check immediately above the threshold, a reflection, a general matrix and both multiplication orders. |
| Projection | RH ZO uses the supplied plane distances in the denominator. The perspective aspect assertion alone does not validate the frustum. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_clip_space.inl#L213) | Check invalid parameters separately from GLM. Validate the finite and infinite forms and both orthographic depth directions. |

## gmv-specific boundaries

- **Finiteness**. Normalization maps nonfinite vectors to zero and nonfinite quaternions to identity. Invalid camera coordinates return identity. A nonfinite up vector uses the same fallback as zero up. `slerp` and `nlerp` return the identity for a nonfinite operand or weight. Test NaN and both infinities. Ordinary arithmetic requires representable results.
- **Interpolation weights**. No function clamps the weight, so values outside [0, 1] extrapolate. A slerp from the identity to a quarter turn with weight 2 gives a half turn. `q` and `-q` describe one rotation, and an interpolation between them stands still. `slerp` returns the identity if a huge weight makes an angle overflow, for example `2.2e38f` between two orthogonal quaternions.
- **Perspective**. Require finite `0 < fov_y < kPi`, `aspect > kEpsilon`, `near > 0` and, for finite depth, `far > near`. Invalid parameters or unrepresentable coefficients assert in Debug and return identity in Release. Check zero, negative, equal, reversed and nonfinite inputs, and an aspect of exactly `kEpsilon`. An infinite far distance is invalid in the finite forms, so use `perspective_rz_inf`. Large finite near and far values must avoid intermediate product overflow.
- **Orthographic**. Require finite, distinct horizontal and vertical bounds and `far > near`. Mirrored axes and signed near distances are valid. Invalid or unrepresentable projections use the same guard as perspective.
- **Rotation and transforms**. `to_mat4`, `trs` and batch TRS require unit quaternions. Test nonuniform, negative and zero scales, translation and the homogeneous row. A zero scale is valid for transformation and singular for inversion. `batch::trs_update` returns the same bits as `trs` unless a product of quaternion components is subnormal.
- **Storage**. Index only valid components. Verify the byte layout by copying the object representation. `value_ptr` points to the first float. Use the object address and byte count for uploads. Keep vec3 out of uniform and storage blocks. An array of vec2 has a stride of 8 bytes, but std140 pads each element to 16. Pack two of them into a vec4 or use std430. The alignment trait checks the outer type only.
- **Batch arrays**. Zero count accepts null pointers. Otherwise each input covers count floats and output spans are disjoint from inputs and each other. Test offset arrays, single elements, exact SIMD widths and partial tails. Compare every result against scalar calculations on at least 10,000 entities.
- **Spheres**. A sphere tangent to any plane remains visible. So does a point on a plane, with a radius of `0` or `-0`. Negative or nonfinite radii and nonfinite positions are culled.
- **Planes**. Planes have finite unit normals. An offset of positive infinity leaves a side open, for example the far side of an infinite projection. A plane of four zeros does the same. An offset of NaN or negative infinity culls every sphere, and so does NaN in the normal. An infinite normal component is not supported, and its result can differ with fast math. The dot product of a normal and a position near the end of the float range can overflow. If it overflows to negative infinity, the sphere is culled, even on an open side. Test each case at all six positions and on every culling path.
- **Debug checks**. Exercise assertions in isolated processes. Release tests check the fallback matrices directly. The sanitizer preset covers the file with fast math as well.

## Backend parity

The cutoff vector `(7.63774608e-7f, 2.55069039e-7f, 5.92948652e-7f)` has squared length `1e-12f` when evaluated in XYZ order. The four-lane reduction groups XY and ZW. xsimd groups differently on SSE2 and WebAssembly, so gmv replaces its horizontal sum there. Test this vector with a zero fourth component on every backend. Vector normalization returns zero and quaternion normalization returns identity.

Run the same suite with `scalar` and each available ISA preset. Compare all four-lane component layouts, transformation results and fallback outcomes. The scalar build reports one batch lane. The SIMD build processes a scalar remainder for incomplete vectors.

For visibility, evaluate the float products in XYZ order, add the plane offset last and include equality at the radius boundary. The test uses `(0.6, 0.8, 0, 4)`, center `(-3, -4, 0)`, and radii 1 and the preceding float. All sixteen four-bit visibility patterns must survive packing, including at offset addresses. Scalar and vector loops round after every operation for this comparison, also with fast math. The benchmark checks both asymmetric side planes with a +Z/−Z depth pair and a dense set of six oblique normals. The general-frustum parity test compares 1,031 output bytes per shape to one-sphere calls, including the scalar remainder, invalid lanes and tangent spheres.

The batch kernels use only correctly rounded operations in a fixed order and no fused multiply-add. An entity therefore gets the same bits in a SIMD lane, in the remainder loop and on every backend. One test runs 259 entities through all three kernels, compares each result with a single-entity call and compares a hash of all result bits with a constant. The constant holds for every compiler, instruction set and byte order.

For TRS and distance, exercise counts 0 through 35 with one-float offsets. Verify the neighboring sentinels and compare the written coefficients against single-transform and double-precision results. Test normalized quaternions, finite position inputs and representable outputs.

## Extreme ranges and singular inputs

- **Interpolation**. For finite endpoints, `lerp` returns the original endpoints at weights 0 and 1. The midpoint of opposite maximum finite floats is zero even when subtracting the endpoints overflows.
- **Normalization**. If the squared length overflows, the function multiplies the vector by 2⁻⁶⁶ first. The factor is a power of two, so the direction stays the same. The vector `(3, -4, 12)` times any power of two from 2⁻²⁰ to 2¹²⁴ gives the same bits.
- **View**. An eye at `(FLT_MAX, 0, 0)` looking toward `(-FLT_MAX, 0, 0)` has a valid view with a depth offset of `-FLT_MAX`. Scale the displacement when the separation exceeds float range. An eye at `(FLT_MAX, FLT_MAX, FLT_MAX)` looking at the origin returns identity, because its distance does not fit a float.
- **Singular matrices**. Rounding can turn a zero determinant into a small number, and a large scale lifts that number above any fixed cutoff. `inverse` therefore also compares the determinant with its rounding error, which grows with the matrix. Test the matrix with columns `(49,49,0,0)`, `(1,1,0,0)`, `(0,0,1e10,0)` and `(0,0,0,1)` and its transpose. Test 4,000 integer matrices, half of them singular, with a power of two applied to each row and column. Check identity in Release and an isolated assertion in Debug.
- **Small scales**. The fixed cutoff also rejects some valid matrices. A uniform scale of `s` has the determinant `s³`, so `inverse` treats a matrix with a scale below about `1e-4` as singular. For such objects, build the inverse from the parts: the reciprocal scale times `to_mat4(conjugate(q))` times the negative translation.
- **Affine matrices**. The inverse of an affine matrix has the exact last row `(0, 0, 0, 1)`, with positive zeros.
- **Projection**. Treat a nonzero coefficient that rounds to zero as unrepresentable. Test a field of view immediately below `kPi` with maximum aspect and a finite Reverse-Z range from the smallest positive subnormal to the largest finite float. The explicit zero in infinite Reverse-Z remains valid.

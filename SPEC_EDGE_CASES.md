# gmv 1.0.0-RC1 edge cases and test reference

The expected results below define the RC tests. GLM 1.0.1 supplies a second reference for valid inputs. The independent scalar oracle in [test_gmv_oracle.cc](tests/test_gmv_oracle.cc) uses double precision. [test_gmv_glm.cc](tests/test_gmv_glm.cc) compares valid results against GLM. [test_gmv_edges.cc](tests/test_gmv_edges.cc) covers gmv fallbacks and boundary conditions.

## Coordinate conversion for GLM tests

Use explicit `glm::lookAtRH`, `glm::perspectiveRH_ZO`, `glm::infinitePerspectiveRH_ZO` and `glm::orthoRH_ZO`. Pass radians, keep +Y up, and use column vectors with forward along −Z. Compare `m[column][row]` directly. Vulkan applies the Y flip through the viewport. [GLM view](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_transform.inl#L136) · [GLM clip space](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_clip_space.inl)

For Reverse-Z, transform the double-precision GLM matrix by setting `m[c][2] = m[c][3] - m[c][2]` for each column. This implements `z' = w - z` before the perspective divide. Check both coefficients and depth at the near plane, an interior point and the far plane. For infinite Reverse-Z, check the limit using a large finite distance.

Construct GLM quaternions with `glm::dquat(q.w, q.x, q.y, q.z)` under default settings. Read components by name. Use an asymmetric unit quaternion to detect component swaps. For shortest-arc interpolation compare the signed result against the hemisphere of the first operand. [GLM quaternion declaration](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/type_quat.hpp) · [GLM rotation conversion](https://github.com/g-truc/glm/blob/1.0.1/glm/gtc/quaternion.inl)

Use absolute errors up to `1e-5` for ordinary inputs and `1e-4` for inverse and slerp. Check finiteness before any tolerance comparison. Check exact fallback values, visibility bytes and ABI separately. Use scale-aware comparisons for large values and well-conditioned matrices for numerical accuracy tests.

## GLM behavior and gmv expectations

| Operation | GLM 1.0.1 behavior | gmv test cases |
| --- | --- | --- |
| Vector normalization | Scales by reciprocal square root of the squared norm. Zero has no defined direction. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/func_geometric.inl#L81) | For vec3 and vec4, zero, subnormal and squared length ≤ `1e-12f` return zero. Just above the cutoff, expect unit length. Test large finite components whose squares overflow float. |
| Quaternion normalization | Nonpositive length gives identity. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/quaternion_geometric.inl) | Zero and squared length ≤ `1e-12f` produce `(0,0,0,1)`. Test a large finite quaternion and signed components. |
| View | Normalizes the forward vector and its cross product with up. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_transform.inl#L136) | Coincident or near-coincident eye and target return identity. For zero up or `abs(dot(f, normalize(up))) > 0.9999f`, use +Z when `abs(f.z) < 0.9f` and +X otherwise. Test both signs, orthonormality, eye at origin and target on −Z. |
| Slerp | Negates the second quaternion for negative dot. Near one it switches to a linear blend at `1 - epsilon`. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/quaternion_common.inl#L43) | Use unit inputs. Test identical, opposite, orthogonal and negative-dot pairs, endpoints and intermediate weights. Use normalized linear interpolation when absolute dot exceeds `0.9995f`. Test both sides of this threshold. |
| Inverse | Divides the adjugate by the determinant. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/detail/func_matrix.inl) | For either sign with absolute determinant ≤ `1e-12f`, assert in Debug and return identity in Release. Check immediately above the threshold, a reflection, a general matrix and both multiplication orders. |
| Projection | RH ZO uses the supplied plane distances in the denominator. The perspective aspect assertion alone does not validate the frustum. [Source](https://github.com/g-truc/glm/blob/1.0.1/glm/ext/matrix_clip_space.inl#L213) | Check invalid parameters separately from GLM. Validate the finite and infinite forms and both orthographic depth directions. |

## gmv-specific boundaries

- **Finiteness**. Normalization maps nonfinite vectors to zero and nonfinite quaternions to identity. Invalid camera coordinates return identity. A nonfinite up vector uses the same fallback as zero up. Test NaN and both infinities. Ordinary arithmetic requires representable results.
- **Perspective**. Require finite `0 < fov_y < kPi`, `aspect > kEpsilon`, `near > 0` and, for finite depth, `far > near`. Invalid parameters or unrepresentable coefficients assert in Debug and return identity in Release. Check zero, negative, equal, reversed and nonfinite inputs. Large finite near and far values must avoid intermediate product overflow.
- **Orthographic**. Require finite, distinct horizontal and vertical bounds and `far > near`. Mirrored axes and signed near distances are valid. Invalid or unrepresentable projections use the same guard as perspective.
- **Rotation and transforms**. `to_mat4`, `trs` and batch TRS require unit quaternions. Test nonuniform, negative and zero scales, translation and the homogeneous row. A zero scale is valid for transformation and singular for inversion.
- **Storage**. Index only valid components. Verify the byte layout by copying the object representation. `value_ptr` points to the first float. Use the object address and byte count for uploads. Keep vec3 out of uniform and storage blocks. The alignment trait checks the outer type only.
- **Batch arrays**. Zero count accepts null pointers. Otherwise each input covers count floats and output spans are disjoint from inputs and each other. Test offset arrays, single elements, exact SIMD widths and partial tails. Planes have finite unit normals. A sphere tangent to any plane remains visible. Negative or nonfinite radii and nonfinite positions are culled. Compare every result against scalar calculations on at least 10,000 entities.
- **Debug checks**. Exercise assertions in isolated processes. Release tests check the fallback matrices directly. Run the sanitizer preset with precise floating-point semantics.

## Backend parity

The cutoff vector `(7.63774608e-7f, 2.55069039e-7f, 5.92948652e-7f)` has squared length `1e-12f` when evaluated in XYZ order. The four-lane reduction groups XY and ZW. Test this vector with a zero fourth component on scalar, SSE2 and wider backends. Vector normalization returns zero and quaternion normalization returns identity.

Run the same suite with `scalar` and each available ISA preset. Compare all four-lane component layouts, transformation results and fallback outcomes. The scalar build reports one batch lane. The SIMD build processes a scalar remainder for incomplete vectors.

For visibility, evaluate the float products in XYZ order, add the plane offset last and include equality at the radius boundary. The test uses `(0.6, 0.8, 0, 4)`, center `(-3, -4, 0)`, and radii 1 and the preceding float. All sixteen four-bit visibility patterns must survive packing, including at offset addresses. Scalar and vector loops use precise operations for this comparison. The benchmark checks both asymmetric side planes with a +Z/−Z depth pair and a dense set of six oblique normals. The general-frustum parity test compares 1,031 output bytes per shape to one-sphere calls, including the scalar remainder, invalid lanes and tangent spheres.

For TRS and distance, exercise counts 0 through 35 with one-float offsets. Verify the neighboring sentinels and compare the written coefficients against single-transform and double-precision results. Test normalized quaternions, finite position inputs and representable outputs.

## Extreme ranges and singular inputs

- **Interpolation**. For finite endpoints, `lerp` returns the original endpoints at weights 0 and 1. The midpoint of opposite maximum finite floats is zero even when subtracting the endpoints overflows.
- **View**. An eye at `(FLT_MAX, 0, 0)` looking toward `(-FLT_MAX, 0, 0)` has a valid view with a depth offset of `-FLT_MAX`. Scale the displacement when the separation exceeds float range.
- **Inverse**. Test the matrix with columns `(49,49,0,0)`, `(1,1,0,0)`, `(0,0,1e10,0)` and `(0,0,0,1)` and its transpose. Both are singular. The large scale can amplify an elimination rounding error past the determinant cutoff. Check identity in Release and an isolated assertion in Debug.
- **Projection**. Treat a nonzero coefficient that rounds to zero as unrepresentable. Test a field of view immediately below `kPi` with maximum aspect and a finite Reverse-Z range from the smallest positive subnormal to the largest finite float. The explicit zero in infinite Reverse-Z remains valid.

# `gmVulkan` (`gmv`) — Tier-1 Engineering Architecture & Specification

| Metadata | Value |
| --- | --- |
| **Version** | 1.0.0-RC1 |
| **Language Standard** | C++17 (no C++20 modules/concepts; GCC 9+, Clang 10+, MSVC 19.29+; AVX-512 needs GCC 10+) |
| **Target Graphics API** | Vulkan 1.1+ core (WebGPU/WGSL forward-compatible) |
| **SIMD Backend** | `xsimd` (v14.x+, SSE2 / SSE4.2 / AVX2 / AVX-512 / NEON / SVE / WebAssembly SIMD) or portable scalar |
| **Namespace** | `gmv` (zero global pollution, zero `GLM_FORCE_*` macros) |
| **License / Scope** | Clean-room internal engine math foundation (5 public headers) |

---

## 1. Canonical Mathematical & Coordinate Contract

Every function in `gmv` enforces a single immutable mathematical convention. Callers supply angles in radians and upload the column-major object representation.

* **Handedness:** Right-Handed (`+X` right, `+Y` up, `-Z` forward in view space).
* **Clip-Space Depth:** `[0, 1]` native. Both standard zero-to-one (`_zo`) and Reverse-Z (`_rz`, `[1, 0]`) are explicit functions.
* **NDC Y-Axis:** Standard `+Y` up in clip space. Framebuffer Y inversion is handled strictly by Vulkan 1.1 core `VK_KHR_maintenance1` negative viewport height (`viewport.y = height; viewport.height = -height;`), preserving CCW front-face culling and identical math across shadow maps and main passes.
* **Matrix Storage:** **Column-major** (`m[col][row]`), matching SPIR-V, Slang, and WGSL `mat4` identically. Zero transpose on upload.
* **Vector-Matrix Convention:** Column vectors, post-multiplied (`v_clip = P * V * M * v_local`).
* **Quaternion Storage:** Scalar-last `(x, y, z, w)` matching glTF 2.0 and Jolt Physics.
* **Angles:** Radians only. Explicit `gmv::radians(deg)` / `gmv::degrees(rad)` helpers.

---

## 2. Mathematics

This section gives the formula of every public function. [Section 5](#5-edge-case-contract) lists the inputs that select a fallback instead.

### 2.1 Notation

* Vectors are columns. $`m_{c,r}`$ is the element in column $`c`$ and row $`r`$, both counted from 0, in the same order as `m[c][r]` in code. $`\mathbf m_c`$ is a whole column.
* Matrices are printed in the usual layout, with rows running down the page.
* $`n`$ and $`f`$ are the distances to the near and far planes, `z_near` and `z_far`.
* Arithmetic is IEEE 754 single precision with rounding to nearest. The inverse, the view offset, the projections and the frustum planes compute in double precision and round once at the end.
* Parentheses in a formula show the evaluation order where the order matters.

### 2.2 Angles and constants (`gmv_types.h`)

```math
\mathrm{radians}(\alpha) = \frac{\pi}{180}\,\alpha
\qquad
\mathrm{degrees}(\alpha) = \frac{180}{\pi}\,\alpha
```

| Constant | Value | Use |
| --- | --- | --- |
| `kPi`, `kTwoPi`, `kHalfPi` | $`\pi`$, $`2\pi`$, $`\pi / 2`$ | Angles |
| `kDegToRad`, `kRadToDeg` | $`\pi / 180`$, $`180 / \pi`$ | Angle conversion |
| `kEpsilon` | $`10^{-6}`$ | Smallest usable length and aspect ratio |
| `kEpsilonSq` | $`10^{-12}`$ | Smallest usable squared length |

### 2.3 Vectors (`gmv_ops.h`, `gmv_transform.h`)

| Function | Types | Formula |
| --- | --- | --- |
| `a + b` | `vec3`, `vec4` | $`a_i + b_i`$ |
| `a - b` | `vec3`, `vec4` | $`a_i - b_i`$ |
| `-v` | `vec3`, `vec4` | $`-v_i`$ |
| `s * v`, `v * s` | `vec3`, `vec4` | $`s\,v_i`$ |
| `dot(a, b)` | `vec3` | $`(a_x b_x + a_y b_y) + a_z b_z`$ |
| `dot(a, b)` | `vec4`, `quat` | $`(a_x b_x + a_y b_y) + (a_z b_z + a_w b_w)`$ |
| `length_sq(v)` | `vec3`, `vec4` | $`\mathbf v \cdot \mathbf v`$ |
| `length(v)` | `vec3`, `vec4` | $`\sqrt{\mathbf v \cdot \mathbf v}`$ |

The cross product of two `vec3` follows the right-hand rule, so $`\mathbf x \times \mathbf y = \mathbf z`$:

```math
\mathbf a \times \mathbf b =
\begin{bmatrix}
a_y b_z - a_z b_y \\
a_z b_x - a_x b_z \\
a_x b_y - a_y b_x
\end{bmatrix}
```

`normalize(v)` accepts `vec3` and `vec4`:

```math
\mathrm{normalize}(\mathbf v) =
\begin{cases}
\mathbf 0 & \text{if } \mathbf v \cdot \mathbf v \le 10^{-12} \text{ or } \mathbf v \text{ is not finite} \\[1.5ex]
\dfrac{\mathbf v}{\sqrt{\mathbf v \cdot \mathbf v}} & \text{otherwise}
\end{cases}
```

If the squared length overflows, the function first multiplies $`\mathbf v`$ by $`2^{-66}`$. The factor is a power of two, so it changes the length and not the direction.

`lerp(a, b, t)` blends two `vec3` or two `vec4`. The weight is not clamped, so values outside $`[0, 1]`$ extrapolate:

```math
\mathrm{lerp}(\mathbf a, \mathbf b, t) =
\begin{cases}
\mathbf a & \text{if } t = 0 \\
\mathbf b & \text{if } t = 1 \\
(1 - t)\,\mathbf a + t\,\mathbf b & \text{if } \mathbf b - \mathbf a \text{ overflows} \\
\mathbf a + t\,(\mathbf b - \mathbf a) & \text{otherwise}
\end{cases}
```

### 2.4 Quaternions (`gmv_ops.h`, `gmv_transform.h`)

A unit quaternion turns a vector by the angle $`\theta`$ around the unit axis $`\mathbf n`$, counterclockwise when the axis points at the viewer. Its components are

```math
(x, y, z, w) = \left( n_x \sin\frac{\theta}{2},\; n_y \sin\frac{\theta}{2},\; n_z \sin\frac{\theta}{2},\; \cos\frac{\theta}{2} \right)
```

$`q`$ and $`-q`$ describe the same rotation. `dot(a, b)` is listed in section 2.3. `normalize(q)` uses the vector formula and returns the identity $`(0, 0, 0, 1)`$ in place of the zero vector. `conjugate(q)` is the inverse rotation of a unit quaternion:

```math
q^{*} = (-x, -y, -z, w)
```

`mul(a, b)` is the Hamilton product. The right operand rotates first, as in the matrix product, so $`R(ab) = R(a)\,R(b)`$ with the matrix $`R`$ from section 2.7:

```math
ab =
\begin{bmatrix}
(a_w b_x + a_x b_w) + (a_y b_z - a_z b_y) \\
(a_w b_y + a_y b_w) + (a_z b_x - a_x b_z) \\
(a_w b_z + a_z b_w) + (a_x b_y - a_y b_x) \\
(a_w b_w - a_x b_x) - (a_y b_y + a_z b_z)
\end{bmatrix}
```

`rotate(q, v)` turns a `vec3` by a unit quaternion. Apart from rounding, it returns $`R(q)\,\mathbf v`$ without building the matrix. $`\mathbf u`$ is the vector part $`(x, y, z)`$ of $`q`$:

```math
\mathbf c = \mathbf u \times \mathbf v
\qquad
\mathrm{rotate}(q, \mathbf v) = \mathbf v + 2\,(w\,\mathbf c + \mathbf u \times \mathbf c)
```

`axis_angle(axis, angle)` builds the quaternion at the start of this section from an axis of any length and an angle $`\theta`$ in radians. It normalizes the axis with the vector formula. [Section 2.7](#27-translation-scale-and-rotation-gmv_transformh) describes `to_quat(m)`, which reads the rotation out of a matrix.

Both interpolations take the shorter arc. They flip the second operand if the dot product is negative:

```math
\mathbf b' =
\begin{cases}
-\mathbf b & \text{if } \mathbf a \cdot \mathbf b < 0 \\
\mathbf b & \text{otherwise}
\end{cases}
```

```math
\mathrm{nlerp}(\mathbf a, \mathbf b, t) = \mathrm{normalize}\left( \mathbf a + t\,(\mathbf b' - \mathbf a) \right)
```

```math
\cos\varphi = \left| \mathbf a \cdot \mathbf b \right|
\qquad
\mathrm{slerp}(\mathbf a, \mathbf b, t) =
\begin{cases}
\mathrm{nlerp}(\mathbf a, \mathbf b, t) & \text{if } \cos\varphi > 0.9995 \\[1.5ex]
\dfrac{\sin((1 - t)\varphi)}{\sin\varphi}\,\mathbf a + \dfrac{\sin(t\varphi)}{\sin\varphi}\,\mathbf b' & \text{otherwise}
\end{cases}
```

$`\varphi`$ is half of the rotation angle between the two operands. The switch to `nlerp` happens below a rotation of 3.6 degrees, where the two paths differ by at most $`1.1 \times 10^{-6}`$ radians of rotation. Neither function clamps the weight.

### 2.5 Matrix product and transpose (`gmv_transform.h`, `gmv_ops.h`)

```math
M \mathbf v = \left( (\mathbf m_0 v_x + \mathbf m_1 v_y) + \mathbf m_2 v_z \right) + \mathbf m_3 v_w
```

`mul(a, b)` multiplies each column of the right operand by the left matrix. The right operand applies first:

```math
AB = \begin{bmatrix} A\mathbf b_0 & A\mathbf b_1 & A\mathbf b_2 & A\mathbf b_3 \end{bmatrix}
\qquad
(AB)\,\mathbf v = A\,(B\mathbf v)
```

`transpose(m)` swaps the indices:

```math
(M^{\top})_{c,r} = m_{r,c}
```

### 2.6 Inverse (`gmv_ops.h`)

`inverse(m)` and `inverse(m, min_determinant)` divide the adjugate by the determinant. They start with twelve minors of size 2, six from columns 0 and 1 and six from columns 2 and 3, for each pair of rows $`i < j`$:

```math
s_{ij} = m_{0,i}\,m_{1,j} - m_{1,i}\,m_{0,j}
\qquad
t_{ij} = m_{2,i}\,m_{3,j} - m_{3,i}\,m_{2,j}
```

The determinant is the Laplace expansion along the first two columns:

```math
\det M = s_{01}t_{23} - s_{02}t_{13} + s_{03}t_{12} + s_{12}t_{03} - s_{13}t_{02} + s_{23}t_{01}
```

A column $`\mathbf x`$ of $`M`$ and one set of minors $`p`$ give four cofactors:

```math
\mathbf h(\mathbf x, p) =
\begin{bmatrix}
x_1 p_{23} - x_2 p_{13} + x_3 p_{12} \\
-x_0 p_{23} + x_2 p_{03} - x_3 p_{02} \\
x_0 p_{13} - x_1 p_{03} + x_3 p_{01} \\
-x_0 p_{12} + x_1 p_{02} - x_2 p_{01}
\end{bmatrix}
```

They fill the rows of the inverse:

```math
M^{-1} = \frac{1}{\det M}
\begin{bmatrix}
\mathbf h(\mathbf m_1, t)^{\top} \\
-\mathbf h(\mathbf m_0, t)^{\top} \\
\mathbf h(\mathbf m_3, s)^{\top} \\
-\mathbf h(\mathbf m_2, s)^{\top}
\end{bmatrix}
```

The product of two floats is exact in double precision. The determinant therefore has a rounding error of at most $`2^{-50} \sum_k |\tau_k|`$, where $`\tau_1, \dots, \tau_6`$ are the six products in the expansion. Both functions treat the matrix as singular if the determinant does not exceed twice that error:

```math
\left| \det M \right| \le 2^{-49} \sum_{k=1}^{6} \left| \tau_k \right|
```

This test catches every exactly singular matrix and accepts every matrix with a condition number below $`10^7`$. The scale of the rows and columns plays no role, because a factor on a whole row or column changes both sides alike. The products cannot underflow or overflow either, because every nonzero $`\tau_k`$ lies between $`2^{-596}`$ and $`2^{514}`$ and a double reaches from $`2^{-1022}`$ to $`2^{1024}`$.

`inverse(m)` has no fixed lower limit for the determinant. `inverse(m, min_determinant)` also treats the matrix as singular in this case:

```math
\left| \det M \right| \le d_{\min}
```

Here $`d_{\min}`$ is `min_determinant`. Zero or a negative value adds no limit. Every matrix that passes gives the same bits as `inverse(m)`. A uniform scale $`s`$ has the determinant $`s^3`$, so the right limit depends on the units and scales of the caller.

### 2.7 Translation, scale and rotation (`gmv_transform.h`)

`translate(t)` and `scale(s)`:

```math
T(\mathbf t) =
\begin{bmatrix}
1 & 0 & 0 & t_x \\
0 & 1 & 0 & t_y \\
0 & 0 & 1 & t_z \\
0 & 0 & 0 & 1
\end{bmatrix}
\qquad
S(\mathbf s) =
\begin{bmatrix}
s_x & 0 & 0 & 0 \\
0 & s_y & 0 & 0 \\
0 & 0 & s_z & 0 \\
0 & 0 & 0 & 1
\end{bmatrix}
```

`to_mat4(q)` for a unit quaternion:

```math
R(q) =
\begin{bmatrix}
1 - 2(y^2 + z^2) & 2(xy - wz) & 2(xz + wy) & 0 \\
2(xy + wz) & 1 - 2(x^2 + z^2) & 2(yz - wx) & 0 \\
2(xz - wy) & 2(yz + wx) & 1 - 2(x^2 + y^2) & 0 \\
0 & 0 & 0 & 1
\end{bmatrix}
```

`trs(t, q, s)` scales first, then rotates, then translates. $`\mathbf r_c`$ is a column of $`R(q)`$:

```math
\mathrm{trs}(\mathbf t, q, \mathbf s) = T(\mathbf t)\,R(q)\,S(\mathbf s) =
\begin{bmatrix}
s_x \mathbf r_0 & s_y \mathbf r_1 & s_z \mathbf r_2 & (t_x, t_y, t_z, 1)^{\top}
\end{bmatrix}
```

`to_quat(m)` is the inverse of `to_mat4`, up to the sign of $`q`$. It ignores the translation and removes any positive scale, so it also accepts a matrix from `trs`. $`A`$ is the upper left 3×3 block of $`M`$ with each column divided by its length. In double precision, the function calculates the four vectors

```math
\begin{aligned}
4x\,q &= (1 + A_{0,0} - A_{1,1} - A_{2,2},\; A_{0,1} + A_{1,0},\; A_{0,2} + A_{2,0},\; A_{1,2} - A_{2,1}) \\
4y\,q &= (A_{0,1} + A_{1,0},\; 1 - A_{0,0} + A_{1,1} - A_{2,2},\; A_{1,2} + A_{2,1},\; A_{2,0} - A_{0,2}) \\
4z\,q &= (A_{0,2} + A_{2,0},\; A_{1,2} + A_{2,1},\; 1 - A_{0,0} - A_{1,1} + A_{2,2},\; A_{0,1} - A_{1,0}) \\
4w\,q &= (A_{1,2} - A_{2,1},\; A_{2,0} - A_{0,2},\; A_{0,1} - A_{1,0},\; 1 + A_{0,0} + A_{1,1} + A_{2,2})
\end{aligned}
```

As in section 2.1, the first index is the column. The function takes the vector of the component with the largest square, normalizes it and flips its sign if $`w`$ is negative. That square is at least 1/4, so rounding errors stay small for every angle.

### 2.8 View matrix (`gmv_transform.h`)

`look_at(eye, target, up)` builds a right-handed basis from the forward vector $`\mathbf f`$, the side vector $`\mathbf s`$ and the corrected up vector $`\mathbf u`$. $`\mathbf e`$ is the eye position:

```math
\mathbf f = \mathrm{normalize}(\mathbf{target} - \mathbf e)
\qquad
\mathbf s = \mathrm{normalize}(\mathbf f \times \hat{\mathbf u})
\qquad
\mathbf u = \mathbf s \times \mathbf f
```

```math
V =
\begin{bmatrix}
s_x & s_y & s_z & -\mathbf s \cdot \mathbf e \\
u_x & u_y & u_z & -\mathbf u \cdot \mathbf e \\
-f_x & -f_y & -f_z & \mathbf f \cdot \mathbf e \\
0 & 0 & 0 & 1
\end{bmatrix}
```

$`\hat{\mathbf u}`$ is the normalized `up` argument. If that vector is zero, not finite or almost parallel to $`\mathbf f`$, which means $`|\mathbf f \cdot \hat{\mathbf u}| > 0.9999`$, a world axis replaces it:

```math
\hat{\mathbf u} =
\begin{cases}
(0, 0, 1) & \text{if } |f_z| < 0.9 \\
(1, 0, 0) & \text{otherwise}
\end{cases}
```

The view matrix moves the eye to the origin and the target onto the −Z axis. The offsets in the last column are computed in double precision.

### 2.9 Perspective projections (`gmv_transform.h`)

All three share the focal scale $`g`$ and the aspect ratio $`a`$, which is width divided by height:

```math
g = \frac{1}{\tan(\mathrm{fov} / 2)}
```

`perspective_zo(fov_y, aspect, z_near, z_far)` maps the near plane to depth 0 and the far plane to depth 1:

```math
P_{\mathrm{zo}} =
\begin{bmatrix}
\dfrac{g}{a} & 0 & 0 & 0 \\[1.5ex]
0 & g & 0 & 0 \\[1.5ex]
0 & 0 & \dfrac{f}{n - f} & \dfrac{f n}{n - f} \\[1.5ex]
0 & 0 & -1 & 0
\end{bmatrix}
```

`perspective_rz(fov_y, aspect, z_near, z_far)` is Reverse-Z. It maps the near plane to depth 1 and the far plane to depth 0:

```math
P_{\mathrm{rz}} =
\begin{bmatrix}
\dfrac{g}{a} & 0 & 0 & 0 \\[1.5ex]
0 & g & 0 & 0 \\[1.5ex]
0 & 0 & \dfrac{n}{f - n} & \dfrac{f n}{f - n} \\[1.5ex]
0 & 0 & -1 & 0
\end{bmatrix}
```

`perspective_rz_inf(fov_y, aspect, z_near)` is the limit of Reverse-Z for an infinitely distant far plane:

```math
P_{\infty} = \lim_{f \to \infty} P_{\mathrm{rz}} =
\begin{bmatrix}
\dfrac{g}{a} & 0 & 0 & 0 \\[1.5ex]
0 & g & 0 & 0 \\
0 & 0 & 0 & n \\
0 & 0 & -1 & 0
\end{bmatrix}
```

A point at distance $`d = -z_{\mathrm{view}}`$ in front of the camera gets the clip coordinate $`w = d`$ and, after the divide, this depth:

```math
z_{\mathrm{zo}} = \frac{f\,(d - n)}{d\,(f - n)}
\qquad
z_{\mathrm{rz}} = \frac{n\,(f - d)}{d\,(f - n)}
\qquad
z_{\infty} = \frac{n}{d}
```

Prefer Reverse-Z with a floating-point depth buffer such as `D32_SFLOAT` for large scenes. Floats are densest near 0, where Reverse-Z places the distant geometry, and that greatly reduces z-fighting. Clear the depth to 0 and compare with `VK_COMPARE_OP_GREATER`.

### 2.10 Orthographic projections (`gmv_transform.h`)

`ortho_zo(l, r, b, t, n, f)` maps the near plane to 0 and `ortho_rz(l, r, b, t, n, f)` maps it to 1:

```math
O_{\mathrm{zo}} =
\begin{bmatrix}
\dfrac{2}{r - l} & 0 & 0 & -\dfrac{r + l}{r - l} \\[1.5ex]
0 & \dfrac{2}{t - b} & 0 & -\dfrac{t + b}{t - b} \\[1.5ex]
0 & 0 & \dfrac{-1}{f - n} & \dfrac{-n}{f - n} \\[1.5ex]
0 & 0 & 0 & 1
\end{bmatrix}
```

```math
O_{\mathrm{rz}} =
\begin{bmatrix}
\dfrac{2}{r - l} & 0 & 0 & -\dfrac{r + l}{r - l} \\[1.5ex]
0 & \dfrac{2}{t - b} & 0 & -\dfrac{t + b}{t - b} \\[1.5ex]
0 & 0 & \dfrac{1}{f - n} & \dfrac{f}{f - n} \\[1.5ex]
0 & 0 & 0 & 1
\end{bmatrix}
```

Depth is linear in the distance $`d`$:

```math
z_{\mathrm{zo}} = \frac{d - n}{f - n}
\qquad
z_{\mathrm{rz}} = \frac{f - d}{f - n}
```

### 2.11 Clip space, Reverse-Z and viewport

Vulkan keeps the points with $`-w \le x \le w`$, $`-w \le y \le w`$ and $`0 \le z \le w`$, and then divides by $`w`$. Every `_rz` projection is its `_zo` form with the clip depth replaced by

```math
z' = w - z
```

In matrix form, the fourth row minus the third row becomes the new third row.

With `viewport.y = H` and `viewport.height = -H`, normalized coordinates with +Y up reach a framebuffer of width $`W`$ and height $`H`$ with its origin at the top left:

```math
x_{\mathrm{fb}} = \frac{W}{2}\,(x_{\mathrm{ndc}} + 1)
\qquad
y_{\mathrm{fb}} = \frac{H}{2}\,(1 - y_{\mathrm{ndc}})
```

### 2.12 Frustum planes (`gmv_batch.h`)

`batch::frustum_planes(m)` returns the six planes around the points that Vulkan keeps after a multiplication by $`M`$. The planes are in the space that $`M`$ maps from. That is view space for a projection and world space for projection times view.

$`\mathbf r_0, \dots, \mathbf r_3`$ are the rows of $`M`$, and $`(x, y, z, w) = M \mathbf v`$ are the clip coordinates of a point $`\mathbf v`$ whose fourth component is 1. Each clip condition means the same as $`\mathbf k \cdot \mathbf v \ge 0`$:

| Plane | Clip condition | $`\mathbf k`$ | Side |
| --- | --- | --- | --- |
| 0 | $`-w \le x`$ | $`\mathbf r_3 + \mathbf r_0`$ | Left |
| 1 | $`x \le w`$ | $`\mathbf r_3 - \mathbf r_0`$ | Right |
| 2 | $`-w \le y`$ | $`\mathbf r_3 + \mathbf r_1`$ | Bottom |
| 3 | $`y \le w`$ | $`\mathbf r_3 - \mathbf r_1`$ | Top |
| 4 | $`0 \le z`$ | $`\mathbf r_2`$ | Near for `_zo`, far for `_rz` |
| 5 | $`z \le w`$ | $`\mathbf r_3 - \mathbf r_2`$ | Far for `_zo`, near for `_rz` |

A division gives each normal unit length and turns the offset into a distance:

```math
(n_x, n_y, n_z, d) = \frac{(k_0, k_1, k_2, k_3)}{\sqrt{k_0^2 + k_1^2 + k_2^2}}
```

A side without a boundary, such as the far side of $`P_{\infty}`$, has $`k_0 = k_1 = k_2 = 0`$ and $`k_3 \ge 0`$. The plane then has a zero normal and the offset `FLT_MAX`, so it rejects no sphere. If $`k_3`$ is negative, no point meets the condition and the offset is `-FLT_MAX`. These two values also replace an offset outside float range.

### 2.13 Batch kernels (`gmv_batch.h`)

Each formula applies to every entity $`i`$ on its own. The kernels do not fuse multiply and add, so an entity gets the same bits in a SIMD lane, in the remainder loop and in the scalar backend. With SIMD, this also holds in a file with [fast math](SPEC_EDGE_CASES.md#fast-math).

`batch::distance_sq` with the reference point $`\mathbf o`$:

```math
\delta_i^2 = \left( (x_i - o_x)^2 + (y_i - o_y)^2 \right) + (z_i - o_z)^2
```

`batch::frustum_cull_sphere` with the sphere center $`\mathbf c_i`$, the radius $`\rho_i`$ and six planes with inward unit normals $`\mathbf n_p`$ and offsets $`d_p`$:

```math
\mathrm{visible}_i =
\begin{cases}
1 & \text{if } \left( (n_{p,x} c_{i,x} + n_{p,y} c_{i,y}) + n_{p,z} c_{i,z} \right) + d_p \ge -\rho_i \text{ for all } p \\
0 & \text{otherwise}
\end{cases}
```

A sphere that touches a plane from outside is visible. A sphere outside the frustum near an edge or a corner can also pass all six tests, so the result is conservative.

`batch::trs_update` writes the first three rows of the matrix in section 2.7, so `cols[c][r][i]` holds

```math
\mathrm{trs}(\mathbf t_i, q_i, \mathbf s_i)_{c,r} \qquad 0 \le c \le 3, \quad 0 \le r \le 2
```

---

## 3. Memory Layout, Alignment & C++17 GPU Parity

All core types must satisfy `std::is_trivially_copyable_v<T> == true` and `std::is_standard_layout_v<T> == true`. Verified via compile-time `static_assert` on every target.

| Type | `sizeof` | `alignof` | Fields | Allowed Usage |
| --- | --- | --- | --- | --- |
| `gmv::vec2` | 8 B | 8 B | `float x, y` | UVs, 2D ground/UI coords, UBO/SSBO |
| `gmv::vec3` | 12 B | 4 B | `float x, y, z` | **VBO vertex streams & CPU-only positions only** |
| `gmv::vec4` | 16 B | 16 B | `float x, y, z, w` | UBO/SSBO vectors, colors, packed `(xyz, scalar)` |
| `gmv::quat` | 16 B | 16 B | `float x, y, z, w` | Rotations (scalar-last `w`) |
| `gmv::mat4` | 64 B | 16 B | `vec4 cols[4]` | Model/View/Proj, skinning matrices |
| `gmv::batch::Plane` | 16 B | 16 B | `float nx, ny, nz, d` | Culling planes, `vec4` layout |
| `gmv::batch::Frustum` | 96 B | 16 B | `Plane planes[6]` | The six planes of a view, UBO/SSBO |

* **C++17 GPU Alignment Trait:**
```cpp
template <typename T>
inline constexpr bool is_gpu_aligned_v =
    (alignof(T) >= 16) && std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>;
```

* **Ban `vec3` in UBO/SSBO Structs:** Eliminates silent `std140`/`std430` 4-byte padding bugs across CPU/GPU boundaries.

---

## 4. Scalar and two-tier xsimd execution

The library selects a backend at compile time. A forced scalar build or a target without compatible xsimd support uses portable C++17 arithmetic, four-component Tier A storage and one entity per Tier B iteration. The scalar profile omits xsimd. Every translation unit in a binary must use consistent feature flags and include paths. Only the fast-math options may differ, because the functions then have their own names in the inline namespace `gmv::fast_math`. Both backends share the public layout and mathematical contract.

The following widths apply when SIMD is enabled.

| Tier | Header(s) | SIMD Width | Data Layout | Purpose |
| --- | --- | --- | --- | --- |
| **Tier A (AoS)** | `gmv_types.h`, `gmv_ops.h`, `gmv_transform.h` | **Locked 128-bit (`xsimd::make_sized_batch_t<float, 4>`)** | `vec4`, `quat`, `mat4` | Single-entity math, cameras, UI bounds. Struct ABI **never mutates** when compiling with `-mavx2` or `-mavx512f`. |
| **Tier B (SoA)** | `gmv_batch.h` | **Native full-width (`xsimd::batch<float>`)** | One float array per component, any alignment | RTS/MOBA bulk ECS kernels: `batch::trs_update`, `batch::frustum_cull_sphere`, `batch::distance_sq`. |

The batch API accepts unaligned SoA arrays and supports zero-count calls. `batch::trs_update(count, input, output)` consumes `batch::Trs` with ten component arrays and writes `batch::Affine::cols[4][3]`. The homogeneous row is implicitly `(0, 0, 0, 1)`.

### 4.1 Reproducible results

Most functions use only correctly rounded operations in a fixed order. They return the same bits on every backend, compiler and CPU that meets the [platform requirements](SPEC_EDGE_CASES.md#platform-requirements).

| Results | Functions |
| --- | --- |
| Same bits everywhere | All batch kernels, `batch::frustum_planes`, `radians`, `degrees`, vector arithmetic, `dot`, `length_sq`, `length`, `cross`, `normalize`, `conjugate`, `mul` of two quaternions, `rotate`, `transpose`, `inverse`, `translate`, `scale`, `to_mat4`, `to_quat`, `trs`, `look_at`, `ortho_*` |
| Last bits depend on fused multiply-add | `lerp`, `nlerp`, `mul` with a matrix |
| Last bits also depend on the C library | `slerp` (`sin`, `acos`), `axis_angle` (`sin`, `cos`), `perspective_*` (`tan`) |

The table applies to files without fast math. In a file with [fast math](SPEC_EDGE_CASES.md#fast-math), only the batch kernels keep their bits, and with GCC and Clang only in a SIMD build. Lockstep simulations should build their state from the first group. Two tests hash the results of this group and compare them with constants on all platforms. One covers the batch kernels and the other one covers the rest.

---

## 5. Edge-case contract

[SPEC_EDGE_CASES.md](SPEC_EDGE_CASES.md) explains these rules, the platform requirements and the tests behind them.

| Function | Degenerate input | Mandatory `gmv` behavior |
| --- | --- | --- |
| `normalize(vec3)`, `normalize(vec4)` | `length_sq(v) <= 1e-12f`, NaN or infinity | Return the zero vector. Never emit NaN or infinity. |
| `normalize(quat)`, `nlerp` | Same test on the quaternion or on the blend | Return the identity `(0, 0, 0, 1)`. |
| `lerp(a, b, t)` | `b - a` overflows | Blend with `(1 - t) * a + t * b`. `t == 0` returns `a` and `t == 1` returns `b` in every case. |
| `slerp(a, b, t)` | `dot(a, b) < 0.0f` | Negate `b` to enforce shortest-arc interpolation. |
| `slerp(a, b, t)` | `abs(dot(a, b)) > 0.9995f` | Use `nlerp`, because `1 / sin(phi)` grows without bound near zero. |
| `slerp(a, b, t)` | `dot(a, b)`, `t`, `t * phi` or `(1 - t) * phi` is NaN or infinite | Return the identity. |
| `look_at(eye, target, up)` | `length_sq(target - eye) <= 1e-12f`, a nonfinite eye or target, or a view offset outside float range | Return `mat4::identity()`. |
| `look_at(eye, target, up)` | `normalize(up)` is zero, or `abs(dot(f, normalize(up))) > 0.9999f` | Use +Z as `up` if `abs(f.z) < 0.9f` and +X otherwise. |
| `inverse(m)` | A nonfinite element, a determinant within twice its rounding error (section 2.6), or a result outside float range | Assert in Debug and return `mat4::identity()` in Release. |
| `inverse(m, min_determinant)` | The same cases, `abs(det) <= min_determinant`, or a nonfinite limit | Assert in Debug and return `mat4::identity()` in Release. |
| `perspective_*` | `fov_y <= 0`, `fov_y >= kPi`, `aspect <= 1e-6f`, `z_near <= 0`, `z_far <= z_near`, a nonfinite argument, or a coefficient outside float range | Assert in Debug and return `mat4::identity()` in Release. |
| `ortho_*` | `left == right`, `bottom == top`, `z_far <= z_near`, a nonfinite argument, or a coefficient outside float range | Assert in Debug and return `mat4::identity()` in Release. |
| `rotate`, `to_mat4`, `trs`, `batch::trs_update` | Unnormalized quaternion | Caller contract: the input must be unit length. This avoids a redundant `sqrt` on hot paths. |
| `batch::frustum_cull_sphere` | Nonfinite center, negative or nonfinite radius, or NaN in a plane | Mark the sphere invisible. |
| `axis_angle(axis, angle)` | `normalize(axis)` is zero, or the angle is NaN or infinite | Return the identity. |
| `to_quat(m)` | A nonfinite element in the upper left 3×3 block, or $`\det A \le 10^{-6}`$ in section 2.7, as for a mirrored or flat matrix | Assert in Debug and return the identity in Release. |
| `batch::frustum_planes(m)` | A nonfinite element | Assert in Debug and return six open sides in Release. Culling with them hides nothing. |
| `batch::frustum_planes(m)` | A side with a zero normal, or an offset outside float range | Set the offset to `FLT_MAX` or `-FLT_MAX` as in section 2.12. |
| All batch kernels | `count == 0` | Touch no memory. Null pointers are allowed. |

**References**

* [GLM 1.0.1](https://github.com/g-truc/glm/tree/1.0.1) (test reference only)
* [Vulkan VkViewport](https://registry.khronos.org/vulkan/specs/1.3-extensions/man/html/VkViewport.html)
* [glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)
* [xsimd documentation](https://xsimd.readthedocs.io/)

---

## 6. Compatibility shim (`gmv_compat.h`)

* **Design Rule:** Use a direct alias for matching signatures and a 1–2 line inline forward for renamed operations. Zero hidden SIMD intrinsics, zero template metaprogramming, zero macro switches.
* **Default Vulkan Depth:** `gmv::perspective(...)` and `gmv::ortho(...)` forward directly to `perspective_zo` / `ortho_zo`.
* **No Silent Stubs:** Unsupported GLM `gtx/` extensions fail to compile immediately rather than stubbing incorrect behavior.
* **Return Value Safety:** All pure functions carry `[[nodiscard]]`.

| Compatibility name | Definition |
| --- | --- |
| `gmv::perspective(fov_y, aspect, n, f)` | $`P_{\mathrm{zo}}`$, `perspective_zo` |
| `gmv::ortho(l, r, b, t, n, f)` | $`O_{\mathrm{zo}}`$, `ortho_zo` |
| `compat::lookAt(eye, target, up)` | $`V`$, `look_at` |
| `compat::mat4_cast(q)` | $`R(q)`$, `to_mat4` |
| `compat::quat_cast(m)` | `to_quat(m)` |
| `compat::angleAxis(angle, axis)` | `axis_angle(axis, angle)`, takes the angle first |
| `compat::mix(a, b, t)` | $`\mathrm{lerp}(\mathbf a, \mathbf b, t)`$ |
| `compat::translate(m, t)` | $`M\,T(\mathbf t)`$, applies the translation first |
| `compat::scale(m, s)` | $`M\,S(\mathbf s)`$, applies the scale first |

`gmv::compat` also exports `perspective`, `ortho`, `radians`, `degrees`, `dot`, `cross`, `length`, `normalize`, `slerp`, `rotate`, `transpose`, `inverse` (both forms) and `value_ptr` unchanged.

---

## 7. Verification & Acceptance Gates

The C++17 test sources use `.cc`. The [scalar oracle](tests/test_gmv_oracle.cc), [GLM comparisons](tests/test_gmv_glm.cc), [edge cases](tests/test_gmv_edges.cc), [fast-math comparison](tests/test_gmv_fast_math.cc) and [Debug assertion probe](tests/test_gmv_assert.cc) implement the contract. The [batch benchmark](tools/benchmark.cc) checks every output against a scalar calculation.

1. **ABI Gate:** Compile-time `static_assert` for `sizeof`, `alignof`, `is_trivially_copyable_v`, and `is_standard_layout_v` on every target. Explicit ISA profiles also check the selected backend, so a profile cannot fall back to another one unnoticed.
2. **Double-Precision Reference Oracle:** Every `gmv_ops` and `gmv_transform` function validated against an independent `double`-precision scalar oracle within `1e-5f` epsilon (`1e-4f` for `inverse` and `slerp`), plus `M * inverse(M) == I` checks.
3. **Sanitizer & Edge-Case Gate:** Zero `NaN`/`Inf` across all documented degenerate inputs; clean run under `-fsanitize=address,undefined` on GCC or Clang and `/fsanitize=address` on MSVC.
4. **Tier B SoA Benchmark:** Validate `batch::frustum_cull_sphere` and `batch::trs_update` on 10,000+ dummy RTS entities against naive scalar loops.
5. **Reproducibility Gate:** Batch results match single-entity calls bit for bit. A hash of these results and a hash of the other functions in the first group of section 4.1 match constants on every platform.
6. **Fast-Math Gate:** A file compiled with `-ffast-math` or `/fp:fast` returns the same fallbacks and visibility bytes as the precise files in the same program, and ordinary results within rounding.
7. **Package Gate:** Native builds install gmv and build a separate project against it with `find_package(gmv)`. That project checks the backend, the culling of a camera, and that fused multiply-add stays off next to a library with fast math.

The [CI workflow](.github/workflows/ci.yml) runs these gates on Linux, Windows, macOS, the iOS simulator and WebAssembly, and under QEMU for SVE, Armv7, RISC-V and s390x. It compiles the Android and iOS device builds.

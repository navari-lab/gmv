# `gmVulkan` (`gmv`) — Tier-1 Engineering Architecture & Specification

| Metadata | Value |
| --- | --- |
| **Version** | 1.0.0-RC1 |
| **Language Standard** | C++17 (no C++20 modules/concepts; GCC 9+, Clang 10+, MSVC 19.29+) |
| **Target Graphics API** | Vulkan 1.1+ core (WebGPU/WGSL forward-compatible) |
| **SIMD Backend** | `xsimd` (v14.x+, SSE4.2 / AVX2 / AVX-512 / ARM64 NEON / SVE) |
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

## 2. Exact Column-Major Matrix Formulations (`gmv_transform.h`)

Let $m_{c,r}$ denote element at column $c \in [0,3]$, row $r \in [0,3]$.

### 2.1 `perspective_zo(fov_y, aspect, z_near, z_far)` (`[0, 1]` depth)

Let $f = \frac{1}{\tan(\text{fov\_y} / 2)}$. Maps $z_{\text{view}} = -z_{\text{near}} \mapsto 0$ and $z_{\text{view}} = -z_{\text{far}} \mapsto 1$:


$$P_{\text{zo}} = \begin{bmatrix} \frac{f}{\text{aspect}} & 0 & 0 & 0 \\ 0 & f & 0 & 0 \\ 0 & 0 & \frac{z_{\text{far}}}{z_{\text{near}} - z_{\text{far}}} & \frac{z_{\text{far}} \cdot z_{\text{near}}}{z_{\text{near}} - z_{\text{far}}} \\ 0 & 0 & -1 & 0 \end{bmatrix}$$

### 2.2 `perspective_rz(fov_y, aspect, z_near, z_far)` (Reverse-Z, `[1, 0]` depth)

Maps $z_{\text{view}} = -z_{\text{near}} \mapsto 1$ and $z_{\text{view}} = -z_{\text{far}} \mapsto 0$ (recommended for RTS/MOBA terrain with `D32_SFLOAT` to eliminate z-fighting):


$$P_{\text{rz}} = \begin{bmatrix} \frac{f}{\text{aspect}} & 0 & 0 & 0 \\ 0 & f & 0 & 0 \\ 0 & 0 & \frac{z_{\text{near}}}{z_{\text{far}} - z_{\text{near}}} & \frac{z_{\text{far}} \cdot z_{\text{near}}}{z_{\text{far}} - z_{\text{near}}} \\ 0 & 0 & -1 & 0 \end{bmatrix}$$

### 2.3 `perspective_rz_inf(fov_y, aspect, z_near)` (Infinite Reverse-Z)

Maps $z_{\text{view}} = -z_{\text{near}} \mapsto 1$ and $z_{\text{view}} = -\infty \mapsto 0$:


$$P_{\text{rz\_inf}} = \begin{bmatrix} \frac{f}{\text{aspect}} & 0 & 0 & 0 \\ 0 & f & 0 & 0 \\ 0 & 0 & 0 & z_{\text{near}} \\ 0 & 0 & -1 & 0 \end{bmatrix}$$

### 2.4 `ortho_zo(l, r, b, t, n, f)` & `ortho_rz(l, r, b, t, n, f)`

$$O_{\text{zo}} = \begin{bmatrix} \frac{2}{r-l} & 0 & 0 & -\frac{r+l}{r-l} \\ 0 & \frac{2}{t-b} & 0 & -\frac{t+b}{t-b} \\ 0 & 0 & \frac{-1}{f-n} & -\frac{n}{f-n} \\ 0 & 0 & 0 & 1 \end{bmatrix} \qquad O_{\text{rz}} = \begin{bmatrix} \frac{2}{r-l} & 0 & 0 & -\frac{r+l}{r-l} \\ 0 & \frac{2}{t-b} & 0 & -\frac{t+b}{t-b} \\ 0 & 0 & \frac{1}{f-n} & \frac{f}{f-n} \\ 0 & 0 & 0 & 1 \end{bmatrix}$$

### 2.5 `look_at(eye, target, up)` (RH, Y-Up)

$$\mathbf{f} = \text{normalize}(\text{target} - \text{eye}), \quad \mathbf{s} = \text{normalize}(\mathbf{f} \times \text{up}), \quad \mathbf{u} = \mathbf{s} \times \mathbf{f}$$

$$V = \begin{bmatrix} s_x & s_y & s_z & -\mathbf{s}\cdot\text{eye} \\ u_x & u_y & u_z & -\mathbf{u}\cdot\text{eye} \\ -f_x & -f_y & -f_z & \mathbf{f}\cdot\text{eye} \\ 0 & 0 & 0 & 1 \end{bmatrix}$$

---

## 3. Memory Layout, Alignment & C++17 GPU Parity

All core types must satisfy `std::is_trivially_copyable_v<T> == true` and `std::is_standard_layout_v<T> == true`. Verified via compile-time `static_assert` across x86-64 (SSE/AVX2/AVX-512) and ARM64 (NEON).

| Type | `sizeof` | `alignof` | Fields | Allowed Usage |
| --- | --- | --- | --- | --- |
| `gmv::vec2` | 8 B | 8 B | `float x, y` | UVs, 2D ground/UI coords, UBO/SSBO |
| `gmv::vec3` | 12 B | 4 B | `float x, y, z` | **VBO vertex streams & CPU-only positions only** |
| `gmv::vec4` | 16 B | 16 B | `float x, y, z, w` | UBO/SSBO vectors, colors, packed `(xyz, scalar)` |
| `gmv::quat` | 16 B | 16 B | `float x, y, z, w` | Rotations (scalar-last `w`) |
| `gmv::mat4` | 64 B | 16 B | `vec4 cols[4]` | Model/View/Proj, skinning matrices |

* **C++17 GPU Alignment Trait:**
```cpp
template <typename T>
inline constexpr bool is_gpu_aligned_v =
    (alignof(T) >= 16) && std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>;

```


* **Ban `vec3` in UBO/SSBO Structs:** Eliminates silent `std140`/`std430` 4-byte padding bugs across CPU/GPU boundaries.

---

## 4. Scalar and two-tier xsimd execution

The library selects a backend at compile time. A forced scalar build or a target without compatible xsimd support uses portable C++17 arithmetic, four-component Tier A storage and one entity per Tier B iteration. The scalar profile omits xsimd. Every translation unit in a binary must use consistent feature flags and include paths. Both backends share the public layout and mathematical contract.

The following widths apply when SIMD is enabled.

| Tier | Header(s) | SIMD Width | Data Layout | Purpose |
| --- | --- | --- | --- | --- |
| **Tier A (AoS)** | `gmv_types.h`, `gmv_ops.h`, `gmv_transform.h` | **Locked 128-bit (`xsimd::make_sized_batch_t<float, 4>`)** | `vec4`, `quat`, `mat4` | Single-entity math, cameras, UI bounds. Struct ABI **never mutates** when compiling with `-mavx2` or `-mavx512f`. |
| **Tier B (SoA)** | `gmv_batch.h` | **Native full-width (`xsimd::batch<float>`)** | Flat aligned arrays (`float* x, y, z, w`) | RTS/MOBA bulk ECS kernels: `batch::trs_update`, `batch::frustum_cull_sphere`, `batch::distance_sq`. |

The batch API accepts unaligned SoA arrays and supports zero-count calls. `batch::trs_update(count, input, output)` consumes `batch::Trs` with ten component arrays and writes `batch::Affine::cols[4][3]`. The homogeneous row is implicitly `(0, 0, 0, 1)`.

---

## 5. [Edge-case contract and test reference](SPEC_EDGE_CASES.md)

| Function | Degenerate Input | Mandatory `gmv` Behavior |
| --- | --- | --- |
| `normalize(v)` | `length_sq(v) <= 1e-12f` | Return zero vector `(0, 0, 0, 0)` / `(0, 0, 0)`. Never emit `NaN` or `Inf`. |
| `look_at(eye, target, up)` | `length_sq(target - eye) <= 1e-12f` or `abs(dot(f, normalize(up))) > 0.9999f` | Fallback `up` to `(0, 0, 1)` (if collinear with `Y`) or return `mat4::identity()` for a degenerate direction. |
| `slerp(a, b, t)` | `dot(a, b) < 0.0f` | Negate `b` to enforce shortest-arc interpolation. |
| `slerp(a, b, t)` | `abs(dot(a, b)) > 0.9995f` | Fallback to normalized linear interpolation (`nlerp`) to prevent `sin(theta) -> 0` division blowup. |
| `inverse(m)` | `abs(det(m)) <= 1e-12f` | Return `mat4::identity()` (debug assert enabled in non-`NDEBUG` builds). |
| `perspective_*` | `z_near <= 0.0f` or `fov_y <= 0.0f` or `fov_y >= kPi` | Assert in Debug and return identity in Release. |
| `quat -> mat4` | Unnormalized quaternion | Caller contract: input must be unit length. Documented explicitly to avoid redundant `sqrt` on hot paths. |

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

---

## 7. Verification & Acceptance Gates

The C++17 test sources use `.cc`. The [scalar oracle](tests/test_gmv_oracle.cc), [GLM comparisons](tests/test_gmv_glm.cc), [edge cases](tests/test_gmv_edges.cc) and [Debug assertion probe](tests/test_gmv_assert.cc) implement the contract. The [batch benchmark](tools/benchmark.cc) checks every output against a scalar calculation.

1. **ABI Gate:** Compile-time `static_assert` for `sizeof`, `alignof`, `is_trivially_copyable_v`, and `is_standard_layout_v` under `-msse4.2`, `-mavx2`, and `-march=armv8-a`.
2. **Double-Precision Reference Oracle:** Every `gmv_ops` and `gmv_transform` function validated against an independent `double`-precision scalar oracle within `1e-5f` epsilon (`1e-4f` for `inverse` and `slerp`), plus `M * inverse(M) == I` checks.
3. **Sanitizer & Edge-Case Gate:** Zero `NaN`/`Inf` across all documented degenerate inputs; clean run under `-fsanitize=address,undefined` on GCC or Clang and `/fsanitize=address` on MSVC.
4. **Tier B SoA Benchmark:** Validate `batch::frustum_cull_sphere` and `batch::trs_update` on 10,000+ dummy RTS entities against naive scalar loops.

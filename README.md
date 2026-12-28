# gmVulkan (`gmv`)

Mathlib that tragets strictly starting from **Vulkan 1.1** and **native C++17 math library** powered by **xsimd**,  
built to eliminate OpenGL legacy baggage, macro footguns (`GLM_FORCE_*`), and `std140`/`std430` silent padding bugs   
across cross-platform forward-rendering engines (Windows, Linux, Android, macOS, and future WebGPU/WGSL targets).

---

## Why `gmv` Instead of GLM?

| Feature | `gmVulkan` (`gmv`) | GLM |
| :--- | :--- | :--- |
| **Default Depth Range** | **`[0, 1]` native** + explicit Reverse-Z (`_rz`, `_rz_inf`) | OpenGL `[-1, 1]` unless `GLM_FORCE_DEPTH_ZERO_TO_ONE` is defined everywhere |
| **Configuration Macros** | **Zero** | Fragile `GLM_FORCE_*` macros across translation units |
| **SIMD Architecture** | Two-tier `xsimd`: locked 128-bit AoS + native full-width SoA bulk kernels | AoS-only; intrinsics disabled by default |
| **GPU Memory Parity** | Enforced via `alignas(16)` + `is_gpu_aligned_v<T>` (`vec3` banned in UBO/SSBO) | `glm::vec3` allowed in UBO/SSBO (silent padding bugs) |
| **Footprint** | 5 small headers (~500–800 LoC), `xsimd` only | Large template tree |

---

## Canonical Mathematical Contract

Every function in `gmv` obeys a single immutable convention:

* **Handedness:** Right-Handed (`+X` right, `+Y` up, `-Z` forward in view space).
* **Clip-Space Depth:** `[0, 1]` native.
  * `gmv::perspective_zo(...)` — standard `[0, 1]` (`-z_near -> 0.0`, `-z_far -> 1.0`).
  * `gmv::perspective_rz(...)` — Reverse-Z `[1, 0]` (`-z_near -> 1.0`, `-z_far -> 0.0`).
  * `gmv::perspective_rz_inf(...)` — infinite Reverse-Z (`-z_near -> 1.0`, `-inf -> 0.0`).
  * `gmv::ortho_zo(...)` / `gmv::ortho_rz(...)` — orthographic equivalents.
* **NDC Y-Axis:** Standard `+Y` up in clip space. Flip the framebuffer Y-axis in hardware using **Vulkan 1.1 core** negative viewport height (`VK_KHR_maintenance1`):
  ```cpp
  VkViewport viewport{};
  viewport.x        = 0.0f;
  viewport.y        = static_cast<float>(extent.height);
  viewport.width    = static_cast<float>(extent.width);
  viewport.height   = -static_cast<float>(extent.height);
  viewport.minDepth = 0.0f;
  viewport.maxDepth = 1.0f;
  vkCmdSetViewport(cmd, 0, 1, &viewport);

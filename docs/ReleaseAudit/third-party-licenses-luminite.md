# Luminite RT — third-party SDK licenses

Vendored for the Luminite real-time path-tracing pipeline. Built from source;
no prebuilt binaries distributed by these vendors are shipped.

| SDK | Path | Pinned version | License | Notes |
|-----|------|----------------|---------|-------|
| NVIDIA RTXGI-DDGI | `ThirdParty/RTXGI-DDGI` | (pre-existing) | NVIDIA RTXGI SDK License | Radiance cache; already in tree. |
| NVIDIA NRD (Real-Time Denoisers) | `ThirdParty/NRD` | tag `v4.9.4` | see `ThirdParty/NRD/LICENSE.txt` (NVIDIA) | Diffuse/specular/shadow denoisers (ReBLUR/ReLAX/SIGMA). Submodules: MathLib, ShaderMake. |
| NVIDIA RTXDI (ReSTIR) | `ThirdParty/RTXDI` | tag `v3.2.0` | see `ThirdParty/RTXDI/LICENSE.txt` (NVIDIA) | Only the `Libraries/Rtxdi` runtime (ReSTIR DI/GI/PT) is used; demo deps (donut, NVAPI, media, cxxopts) are not initialized. |
| MathLib | `ThirdParty/NRD/External/MathLib` | submodule | see its `LICENSE.txt` | NRD build dependency. |
| ShaderMake | `ThirdParty/NRD/External/ShaderMake` | submodule | see its `LICENSE.txt` | NRD shader-compile tool (drives Vulkan SDK DXC). |

**Distribution obligations:** review each `LICENSE.txt` before any public beta
distribution (roadmap item: "third-party licenses and distribution obligations").
All are NVIDIA source-available / permissive licenses permitting redistribution
with attribution; retain the license files in any shipped package.

**Build gate:** all gated behind the CMake option `LUMA_ENABLE_RT_SDKS` (default
ON). Turning it OFF produces a fallback-only engine with no NVIDIA RT SDK link.

**Local modifications:**
- `ThirdParty/NRD/CMakeLists.txt`: the SPIR-V ShaderMake command passes
  `-X "-fspv-use-unknown-image-format"` so NRD storage images are typeless
  (DXC otherwise declares them `Rgba32f`, mismatching NRD's pool formats).
  Requires `shaderStorageImageReadWithoutFormat` / `WriteWithoutFormat`, which
  Luma enables on hardware-RT devices.

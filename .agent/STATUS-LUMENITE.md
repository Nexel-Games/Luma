# Lumenite hardware GI status

Active task: integrate a production Vulkan RTXGI/DDGI backend with a capability-gated fallback.

Completed in this pass:
- Inspector settings now reach the deferred Lumenite shader path (reflections, GI scale, filtering and debug modes).
- Vulkan device selection now detects and enables the complete hardware ray-tracing feature cluster only when it is supported.
- Hardware-capable mesh uploads now request device-address and acceleration-structure build-input usage; fallback uploads are unchanged.

Verification: the Vulkan renderer DLL compiled after the capability, buffer-address and acceleration-structure changes. The focused Lumenite test executable returned exit code 0 afterwards. The deferred Lumenite shader also compiles against Vulkan 1.3.

Next: connect RTXGI DDGI probe-ray dispatch and deferred sampling. Do not advertise the hardware backend as active until those passes are operational.

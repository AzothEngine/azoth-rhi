# Use the API

## Backend selection

backend_preference::requested takes precedence. In development builds, AZOTH_RHI_BACKEND overrides
AZOTH_RHI_DEFAULT_BACKEND. Device creation tries other compiled backends unless forced. Null succeeds without drawing.

## Results and capabilities

Query device_caps. Unsupported operations can report eUnsupportedFeature and unsupported formats can report
eUnsupportedFormat. Exceptions do not cross the public API.

## Presentation and native access

Provide rhi::surface_source with a Vulkan surface, CAMetalLayer, or HWND. Link azoth::rhi-native-vulkan or
azoth::rhi-native-metal for native types. Direct3D 12 native declarations are in azoth/rhi/native/d3d12_native.hpp.

## Profiling and memory

Set device_desc::allocator before device creation and keep it alive until device destruction. Install rhi::profiler
with rhi::scoped_profiler and keep it alive through callbacks.

## Custom backends

Link azoth::rhi-backend-sdk for embedded backends. Use azoth_rhi_add_backend_module and AZO_RHI_DEFINE_MODULE for
loadable modules. Match the host ABI and language settings. Export only the module entry point.
No exceptions may cross the module boundary.

Cooperative waits can resume a fiber on another thread. Reacquire thread-local state afterward.

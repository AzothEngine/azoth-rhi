# Common options

These are CMake cache variables unless marked as environment variables.

- AZOTH_RHI_BACKEND_VULKAN, AZOTH_RHI_BACKEND_D3D12: Compile Vulkan or Direct3D 12.
- AZOTH_RHI_BACKEND_METAL, AZOTH_RHI_BACKEND_METAL4: Compile Metal 3 or Metal 4.
- AZOTH_RHI_DEFAULT_BACKEND: Preferred backend.
- AZOTH_RHI_BUILD_TESTS, AZOTH_RHI_BUILD_BENCHMARKS: Tests and benchmarks. Both default on for top-level builds.
- AZOTH_RHI_INSTALL: Install rules. Defaults on for top-level builds.
- AZOTH_RHI_FETCH_SLANG: Fetch pinned Slang for shader tools.
- AZOTH_RHI_BUILD_IMGUI: Optional Dear ImGui renderer. Requires ImGui and a shader compiler.
- AZOTH_RHI_FETCH_IMGUI: Fetch pinned Dear ImGui.
- AZOTH_RHI_NO_EXCEPTIONS: Compile without exceptions.
- AZOTH_RHI_SANITIZER: OFF, THREAD, ADDRESS, or UNDEFINED. MSVC supports OFF or ADDRESS.
- AZOTH_RHI_METAL_CPP_TAG: Select metal-cpp with MTL4 headers for Metal 4.

AZOTH_RHI_BACKEND and AZOTH_RHI_BACKEND_FORCE are environment variables read only in development builds. The former
selects a backend and the latter disables fallback.

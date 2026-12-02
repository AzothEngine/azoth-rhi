# Build and link

Requires CMake 4.3, C++23, and Azoth Base and Core sources. Set AZOTH_LIBRARY_DIR to their parent directory for local copies.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    cmake --install build --config Release --prefix "$PWD/install"

Add the install directory to CMAKE_PREFIX_PATH. Use find_package(AzothRHI CONFIG REQUIRED) and link azoth::rhi.

Direct3D 12 uses the Windows SDK. Enabled hardware backends need runtime drivers. [Common options](options.md) control which backends are built.

The resampler needs Slang and a hardware backend. Check the AZOTH_RHI_HAS_RESAMPLER property of azoth::rhi before using its header.

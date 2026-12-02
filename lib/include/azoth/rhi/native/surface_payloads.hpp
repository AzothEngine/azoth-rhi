// Copyright (c) 2026 Ian Pike.
// SPDX-License-Identifier: LicenseRef-Azoth-Public-1.0 OR LicenseRef-Azoth-Commercial
//
// Licensed under the Azoth Public License, Version 1.0 (the "License"). You may
// not use this file except in compliance with the License. You may obtain a copy
// of the License in LICENSES/LicenseRef-Azoth-Public-1.0.txt or in a LICENSE
// file at the root of the repository or package that contains this file.
//
// Unless a Commercial License covers it, copying, modifying, distributing,
// deploying, installing, or running this file, or Training an AI System on it,
// with notice of the License accepts the License as its Section 8 provides. The
// License allows noncommercial use only, requires everything built from this
// file, including trained models and their weights, to be shared under the
// License with its source, and forbids Military Use and License Washing. Text
// and data mining of this file is reserved under Section 11.5 of the License.
//
// This file is provided "AS IS", WITHOUT WARRANTY OF ANY KIND. See the License
// for the terms governing it.
//
// Commercial licensing: ianpike98cs@gmail.com.

#pragma once

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/api.hpp"

#include <cstdint>
#include <filesystem>
#include <type_traits>

namespace azo::rhi::native
{

	struct vulkan_loader_payload final
	{
		static constexpr interface_id Id = make_interface_id("azoth.rhi.surface.vulkanLoader");

		void * getInstanceProcAddr = nullptr;
	};

	struct vulkan_surface_payload final
	{
		static constexpr interface_id Id = make_interface_id("azoth.rhi.surface.vulkan");

		void * instance = nullptr;

		std::uint64_t surface = 0;
	};

	struct metal_surface_payload final
	{
		static constexpr interface_id Id = make_interface_id("azoth.rhi.surface.metal");

		void * layer = nullptr;
	};

	struct win32_surface_payload final
	{
		static constexpr interface_id Id = make_interface_id("azoth.rhi.surface.win32");

		void * window = nullptr;
	};

	[[nodiscard]] AZO_RHI_API void * resolve_vulkan_loader();

	// The loader staged beside the executable or empty. On Apple it also points VK_DRIVER_FILES at the staged driver when the caller chose none.
	[[nodiscard]] AZO_RHI_API std::filesystem::path staged_vulkan_loader();

	// Payloads carry function pointers as void * so the header stays free of loader types.
	template <typename Function>
	requires std::is_function_v<Function>
	[[nodiscard]] void * function_address(Function * function) AZO_NOEXCEPT
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): POSIX and Win32 both round-trip a function pointer through void *.
		return reinterpret_cast<void *>(function);
	}

	template <typename Function>
	requires std::is_function_v<Function>
	[[nodiscard]] Function * function_from_address(void * address) AZO_NOEXCEPT
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): POSIX and Win32 both round-trip a function pointer through void *.
		return reinterpret_cast<Function *>(address);
	}

} // namespace azo::rhi::native

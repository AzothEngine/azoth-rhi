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

#include "azoth/base/config/platform.hpp"
#include "azoth/base/pp/discard.hpp"
#include "azoth/core/platform/env.hpp"
#include "azoth/core/platform/executable_path.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/presentation_backend.hpp"
#include "azoth/rhi/host/surface_source.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"
#include "azoth/rhi/native/vulkan_native.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>

#include <bit>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
#include <system_error>

namespace azo::rhi
{
	namespace
	{
		static_assert(sizeof(VkSurfaceKHR) == sizeof(std::uint64_t), "VkSurfaceKHR is expected to be 64 bits wide");

		class vulkan_presentation_backend final : public presentation_backend
		{
		public:
			bool init_instance_loader(surface_source & source) override
			{
				AZO_RHI_PROFILE_ZONE("rhi.presentation.vulkan.initInstanceLoader");
				native::vulkan_loader_payload payload{};
				const surface_request request
				{
					.id		  = native::vulkan_loader_payload::Id,
					.byteSize = sizeof(payload),
					.payload  = &payload,
				};

				if (!source.provide(request) || payload.getInstanceProcAddr == nullptr)
				{
					payload.getInstanceProcAddr = native::resolve_vulkan_loader();
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a loader entry point arrives as a void pointer.
				const auto getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(payload.getInstanceProcAddr);
				if (getInstanceProcAddr == nullptr)
				{
					return false;
				}

				// NOLINTNEXTLINE(misc-include-cleaner): VULKAN_HPP_DEFAULT_DISPATCHER is provided by Vulkan-Hpp.
				VULKAN_HPP_DEFAULT_DISPATCHER.init(getInstanceProcAddr);

				return true;
			}

			surface_handle create_surface(surface_source & source, rhi::device device) override
			{
				AZO_RHI_PROFILE_ZONE("rhi.presentation.vulkan.createSurface");
				const rhi::result<vulkan_native_device> native = get_vulkan_native_device(device);
				if (!native)
				{
					return {};
				}

				const vk::Instance instance = native.value().instance;

				const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;

				native::vulkan_surface_payload payload{};
				payload.instance = static_cast<VkInstance>(instance);

				const surface_request request
				{
					.id		  = native::vulkan_surface_payload::Id,
					.byteSize = sizeof(payload),
					.payload  = &payload,
				};

				if (!source.provide(request) || payload.surface == 0)
				{
					return {};
				}

				const std::uint64_t raw = payload.surface;

				m_surface  = vk::SurfaceKHR(std::bit_cast<VkSurfaceKHR>(raw));
				m_instance = instance;

				if (const rhi::result<void> attached = set_vulkan_device_surface(device, m_surface); !attached)
				{
					instance.destroySurfaceKHR(m_surface, nullptr, dispatch);
					m_surface = nullptr;
					return {};
				}

				return surface_handle{ raw };
			}

		private:
			vk::Instance m_instance;
			vk::SurfaceKHR m_surface;
		};

#if AZOTH_OS_WINDOWS
		constexpr std::string_view StagedLoaderName = "vulkan-1.dll";
#elif AZOTH_OS_APPLE
		constexpr std::string_view StagedLoaderName = "libvulkan.1.dylib";
#else
		constexpr std::string_view StagedLoaderName = "libvulkan.so.1";
#endif

		[[nodiscard]] bool is_staged(const std::filesystem::path & path)
		{
			std::error_code error;

			return std::filesystem::is_regular_file(path, error);
		}

#if AZOTH_OS_APPLE
		// The loader looks for no manifest beside a plain executable.
		void pin_staged_driver(const std::filesystem::path & folder)
		{
			constexpr azo::array<std::string_view, 3> CallerChoices = { "VK_DRIVER_FILES", "VK_ICD_FILENAMES", "VK_ADD_DRIVER_FILES" };
			for (const std::string_view name : CallerChoices)
			{
				if (azo::getenv(name).has_value())
				{
					return;
				}
			}

			if (const std::filesystem::path manifest = folder / "MoltenVK_icd.json"; is_staged(manifest))
			{
				AZO_DISCARD(azo::setenv("VK_DRIVER_FILES", manifest.string()));
			}
		}
#endif

	} // namespace

	// NOLINTNEXTLINE(misc-use-internal-linkage)
	std::unique_ptr<presentation_backend> make_vulkan_presentation_backend()
	{
		return std::make_unique<vulkan_presentation_backend>();
	}

	namespace native
	{

		void * resolve_vulkan_loader()
		{
			AZO_RHI_PROFILE_ZONE("rhi.presentation.vulkan.resolveLoader");
			static const vk::detail::DynamicLoader * s_Loader = [] -> const vk::detail::DynamicLoader *
			{
				auto opened = std::make_unique<vk::detail::DynamicLoader>(staged_vulkan_loader().string());
				if (!opened->success())
				{
					return nullptr;
				}

				return opened.release();
			}();

			if (s_Loader == nullptr)
			{
				return nullptr;
			}

			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the host takes a loader entry point as a void pointer.
			return reinterpret_cast<void *>(s_Loader->getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr"));
		}

		std::filesystem::path staged_vulkan_loader()
		{
			AZO_RHI_PROFILE_ZONE("rhi.presentation.vulkan.stagedLoader");
			const std::filesystem::path folder = azo::executable_path().parent_path();
			if (folder.empty())
			{
				return {};
			}

#if AZOTH_OS_APPLE
			pin_staged_driver(folder);
#endif

			std::filesystem::path loader = folder / StagedLoaderName;

			return is_staged(loader) ? loader : std::filesystem::path{};
		}

	} // namespace native

} // namespace azo::rhi

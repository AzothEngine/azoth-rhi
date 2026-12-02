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

#include "azoth/rhi/host/presentation_backend.hpp"

#include "azoth/core/platform/env.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/surface_source.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace azo::rhi
{
	namespace
	{
		template <class Payload, void * Payload::* Member>
		class handle_passthrough_backend final : public presentation_backend
		{
		public:
			bool init_instance_loader(surface_source & /*source*/) override
			{
				return true;
			}

			surface_handle create_surface(surface_source & source, device /*device*/) override
			{
				AZO_RHI_PROFILE_ZONE("rhi.presentation.createSurface");
				Payload payload{};
				const surface_request request
				{
					.id		  = Payload::Id,
					.byteSize = sizeof(Payload),
					.payload  = &payload,
				};

				if (!source.provide(request) || payload.*Member == nullptr)
				{
					return {};
				}

				return surface_handle{ std::bit_cast<std::uint64_t>(payload.*Member) };
			}
		};

	} // namespace

#ifdef AZOTH_RHI_BACKEND_VULKAN
	std::unique_ptr<presentation_backend> make_vulkan_presentation_backend();
#else
	namespace native
	{

		void * resolve_vulkan_loader()
		{
			return nullptr;
		}

		std::filesystem::path staged_vulkan_loader()
		{
			return {};
		}

	} // namespace native
#endif

	graphics_api_id select_graphics_api(const char * requestedOverride)
	{
		AZO_RHI_PROFILE_ZONE("rhi.presentation.selectGraphicsApi");

		const std::optional<std::string> fromEnvironment = requestedOverride != nullptr ? std::nullopt : azo::getdevenv("AZOTH_RHI_BACKEND");
		const char * requested = requestedOverride != nullptr ? requestedOverride : fromEnvironment ? fromEnvironment->c_str() : nullptr;
		const char * name	   = requested != nullptr ? requested : AZOTH_RHI_BACKEND_DEFAULT;

		if (std::strcmp(name, "vulkan") == 0)
		{
			return vulkan_api::Id;
		}

		if (std::strcmp(name, "d3d12") == 0)
		{
			return d3d12_api::Id;
		}

		if (std::strcmp(name, "metal") == 0)
		{
			return metal_api::Id;
		}

		if (std::strcmp(name, "metal4") == 0)
		{
			return metal4_api::Id;
		}

		if (std::strcmp(name, "null") == 0)
		{
			return null_api::Id;
		}

		return vulkan_api::Id;
	}

	std::unique_ptr<presentation_backend> make_presentation_backend(graphics_api_id api)
	{
		AZO_RHI_PROFILE_ZONE("rhi.presentation.makeBackend");

#ifdef AZOTH_RHI_BACKEND_VULKAN
		if (api == vulkan_api::Id)
		{
			return make_vulkan_presentation_backend();
		}
#endif

#if defined(AZOTH_RHI_BACKEND_METAL) || defined(AZOTH_RHI_BACKEND_METAL4)
		if (is_metal_family(api))
		{
			return std::make_unique<handle_passthrough_backend<native::metal_surface_payload, &native::metal_surface_payload::layer>>();
		}
#endif

#ifdef AZOTH_RHI_BACKEND_D3D12
		if (api == d3d12_api::Id)
		{
			return std::make_unique<handle_passthrough_backend<native::win32_surface_payload, &native::win32_surface_payload::window>>();
		}
#endif

		return nullptr;
	}

} // namespace azo::rhi

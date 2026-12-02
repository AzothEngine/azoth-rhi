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

#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/surface_source.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT

namespace rhi = azo::rhi;

namespace
{

	template <class Payload>
	[[nodiscard]] rhi::surface_request request_for(Payload & payload)
	{
		return rhi::surface_request{
			.id		  = Payload::Id,
			.byteSize = sizeof(Payload),
			.payload  = &payload,
		};
	}

	TEST(SurfaceRequest, EveryPayloadAnswersToItsOwnId)
	{
		EXPECT_NE(rhi::native::vulkan_loader_payload::Id, rhi::native::vulkan_surface_payload::Id);
		EXPECT_NE(rhi::native::vulkan_surface_payload::Id, rhi::native::metal_surface_payload::Id);
		EXPECT_NE(rhi::native::metal_surface_payload::Id, rhi::native::win32_surface_payload::Id);
		EXPECT_NE(rhi::native::win32_surface_payload::Id, rhi::native::vulkan_loader_payload::Id);
	}

	TEST(SurfaceRequest, APayloadIsHandedBackOnlyForTheRequestThatNamesIt)
	{
		rhi::native::metal_surface_payload metal{};
		const rhi::surface_request request = request_for(metal);

		EXPECT_EQ(rhi::surface_payload_of<rhi::native::metal_surface_payload>(request), &metal);

		EXPECT_EQ(rhi::surface_payload_of<rhi::native::vulkan_surface_payload>(request), nullptr);
		EXPECT_EQ(rhi::surface_payload_of<rhi::native::win32_surface_payload>(request), nullptr);
	}

	TEST(SurfaceRequest, ARequestShorterThanThePayloadIsRefused)
	{
		rhi::native::vulkan_surface_payload payload{};

		rhi::surface_request older = request_for(payload);
		older.byteSize			   = sizeof(payload) - 1;
		EXPECT_EQ(rhi::surface_payload_of<rhi::native::vulkan_surface_payload>(older), nullptr) << "a request too short to hold the payload was accepted";

		rhi::surface_request newer = request_for(payload);
		newer.byteSize			   = sizeof(payload) + 64;
		EXPECT_EQ(rhi::surface_payload_of<rhi::native::vulkan_surface_payload>(newer), &payload)
			<< "a request from newer headers was refused, not read as a prefix";
	}

	TEST(SurfaceRequest, ARequestCarryingNothingIsRefused)
	{
		rhi::surface_request empty{};
		empty.id	   = rhi::native::metal_surface_payload::Id;
		empty.byteSize = sizeof(rhi::native::metal_surface_payload);

		EXPECT_EQ(rhi::surface_payload_of<rhi::native::metal_surface_payload>(empty), nullptr) << "a request with no payload behind it was accepted";
	}

	TEST(SurfaceSource, AHostAnswersOneRequestAndDeclinesTheRest)
	{
		class metal_only_window final : public rhi::surface_source
		{
		public:
			[[nodiscard]] bool provide(const rhi::surface_request & request) override
			{
				auto * metal = rhi::surface_payload_of<rhi::native::metal_surface_payload>(request);
				if (metal == nullptr)
				{
					return false;
				}

				metal->layer = &m_layer;

				return true;
			}

			std::uint8_t m_layer = 0;
		};

		metal_only_window window;

		rhi::native::metal_surface_payload metal{};
		EXPECT_TRUE(window.provide(request_for(metal)));
		EXPECT_EQ(metal.layer, &window.m_layer);

		rhi::native::vulkan_surface_payload vulkan{};
		EXPECT_FALSE(window.provide(request_for(vulkan))) << "a window that has no Vulkan claimed to have answered";
		EXPECT_EQ(vulkan.surface, 0u);
	}

	TEST(ResolveVulkanLoader, ReturnsNullWithoutVulkanBackend)
	{
		if (rhi::find_available_backend(rhi::vulkan_api::Id) != nullptr)
		{
			GTEST_SKIP() << "Vulkan backend is compiled in";
		}

		EXPECT_EQ(rhi::native::resolve_vulkan_loader(), nullptr);
	}

	TEST(ResolveVulkanLoader, AnswersTheSameThingEveryTime)
	{
		EXPECT_EQ(rhi::native::resolve_vulkan_loader(), rhi::native::resolve_vulkan_loader());
	}

} // namespace

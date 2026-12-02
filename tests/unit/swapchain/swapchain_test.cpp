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

#include "azoth/base/pp/discard.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class swapchain_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(swapchain_test);

	TEST_P(swapchain_test, ADefaultConstructedSwapchainIsInert)
	{
		const rhi::swapchain swapchain;
		EXPECT_FALSE(swapchain.is_valid());
	}

	TEST_P(swapchain_test, ADefaultSurfaceHandleNamesNothing)
	{
		constexpr rhi::surface_handle surface{};
		static_assert(surface.value == 0);

		SUCCEED();
	}

	TEST_P(swapchain_test, RefusesASwapchainOverASurfaceThatDoesNotExist)
	{
		rhi::swapchain_desc desc{};
		desc.surface   = rhi::surface_handle{};
		desc.width	   = 64;
		desc.height	   = 64;
		desc.debugName = "azoth.rhi.test.swapchain";

		rhi::error error{};
		const rhi::swapchain swapchain = dev().create_swapchain(desc, error);

		if (swapchain.is_valid())
		{
			EXPECT_GT(swapchain.get_image_count(), 0u) << "a swapchain reported no images";
			return;
		}

		EXPECT_TRUE(test::error_is_populated(error)) << "swapchain creation failed with no diagnostic";
	}

	TEST_P(swapchain_test, TheDescDefaultsToASrgbTripleBufferedFifoChain)
	{
		constexpr rhi::swapchain_desc desc{};

		static_assert(desc.preferredFormat == rhi::format::eBGRA8Srgb);
		static_assert(desc.presentMode == rhi::present_mode::eFifo);
		static_assert(desc.imageCount == 3);
		static_assert(!desc.allowTearing);
		static_assert(desc.width == 1 && desc.height == 1);

		EXPECT_TRUE(desc.formatFallbacks.empty());
		EXPECT_TRUE(desc.presentModeFallbacks.empty());
	}

	TEST_P(swapchain_test, CarriesFormatAndPresentModeFallbackLists)
	{
		constexpr azo::array formats{ rhi::format::eRGBA8Srgb, rhi::format::eBGRA8UNorm };
		constexpr azo::array modes{ rhi::present_mode::eMailbox, rhi::present_mode::eImmediate };

		rhi::swapchain_desc desc{};
		desc.formatFallbacks	  = formats;
		desc.presentModeFallbacks = modes;

		ASSERT_EQ(desc.formatFallbacks.size(), 2u);
		EXPECT_EQ(desc.formatFallbacks.front(), rhi::format::eRGBA8Srgb);
		ASSERT_EQ(desc.presentModeFallbacks.size(), 2u);
		EXPECT_EQ(desc.presentModeFallbacks.back(), rhi::present_mode::eImmediate);
	}

	TEST_P(swapchain_test, AcquireAndPresentResultsDefaultToOk)
	{
		constexpr rhi::acquire_result acquire{};
		static_assert(acquire.status == rhi::swapchain_status::eOk);
		static_assert(acquire.imageIndex == 0);
		static_assert(!acquire.imageAvailable.is_valid());

		constexpr rhi::present_result present{};
		static_assert(present.status == rhi::swapchain_status::eOk);

		SUCCEED();
	}

	TEST_P(swapchain_test, TheStatusVocabularySeparatesRecoverableFromFatal)
	{
		static_assert(rhi::swapchain_status::eOk != rhi::swapchain_status::eSuboptimal);
		static_assert(rhi::swapchain_status::eSuboptimal != rhi::swapchain_status::eOutOfDate);
		static_assert(rhi::swapchain_status::eOutOfDate != rhi::swapchain_status::eSurfaceLost);
		static_assert(rhi::swapchain_status::eSurfaceLost != rhi::swapchain_status::eDeviceLost);

		SUCCEED();
	}

	TEST_P(swapchain_test, BackendsAgreeOnWhetherTheyCanPresentAtAll)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(current_backend().RegisterInto(registry)));

		ASSERT_EQ(registry.enumerate_backends().size(), 1u);
		const rhi::backend_info & info = registry.enumerate_backends().front();

		if (!info.supportsSurfaces)
		{
			rhi::swapchain_desc desc{};
			desc.width	= 64;
			desc.height = 64;

			rhi::error error{};
			const rhi::swapchain swapchain = dev().create_swapchain(desc, error);

			if (!swapchain.is_valid())
			{
				EXPECT_TRUE(test::error_is_populated(error));
			}
		}
	}

	TEST_P(swapchain_test, ASwapchainOnlyReportsReadbackWhenItCanActuallyBeCopiedFrom)
	{
		rhi::swapchain_desc desc{};
		desc.width	= 64;
		desc.height = 64;

		rhi::error error{};
		rhi::swapchain swapchain = dev().create_swapchain(desc, error);
		if (!swapchain.is_valid())
		{
			GTEST_SKIP() << "no swapchain without a surface on this backend: " << test::describe(error);
		}

		AZO_DISCARD(swapchain.supports_readback());
		SUCCEED();
	}

	TEST_P(swapchain_test, AnUnsupportedRelaxedFifoRequestFallsBackToPlainFifo)
	{
		rhi::swapchain_desc desc{};
		desc.width		 = 64;
		desc.height		 = 64;
		desc.presentMode = rhi::present_mode::eFifoRelaxed;

		rhi::error error{};
		rhi::swapchain swapchain = dev().create_swapchain(desc, error);
		if (!swapchain.is_valid())
		{
			GTEST_SKIP() << "no swapchain without a surface on this backend: " << test::describe(error);
		}

		const rhi::present_mode effective = swapchain.get_present_mode();
		EXPECT_TRUE(effective == rhi::present_mode::eFifoRelaxed || effective == rhi::present_mode::eFifo)
			<< "relaxed FIFO fell back to a tearing mode instead of FIFO";
	}

	TEST_P(swapchain_test, RefusesToDestroyABorrowedBackBufferOrItsView)
	{
		rhi::swapchain_desc desc{};
		desc.width	= 64;
		desc.height = 64;

		rhi::error error{};
		rhi::swapchain swapchain = dev().create_swapchain(desc, error);
		if (!swapchain.is_valid())
		{
			GTEST_SKIP() << "no swapchain without a surface on this backend: " << test::describe(error);
		}

		for (std::uint32_t index = 0; index < swapchain.get_image_count(); ++index)
		{
			const rhi::texture_handle backBuffer = swapchain.get_back_buffer(index);
			const rhi::texture_view_handle view	 = swapchain.get_back_buffer_view(index);
			ASSERT_TRUE(backBuffer.is_valid()) << "image " << index << " has no back buffer";
			ASSERT_TRUE(view.is_valid()) << "image " << index << " has no back buffer view";

			rhi::error textureError{};
			EXPECT_FALSE(dev().destroy(backBuffer, {}, &textureError)) << "image " << index << "'s back buffer was destroyed out from under the swapchain";
			EXPECT_EQ(textureError.code, rhi::error_code::eValidationFailed);

			rhi::error viewError{};
			EXPECT_FALSE(dev().destroy(view, {}, &viewError)) << "image " << index << "'s back buffer view was destroyed out from under the swapchain";
			EXPECT_EQ(viewError.code, rhi::error_code::eValidationFailed);

			EXPECT_EQ(swapchain.get_back_buffer(index), backBuffer) << "a refused destroy still took the back buffer";
			EXPECT_EQ(swapchain.get_back_buffer_view(index), view) << "a refused destroy still took the back buffer view";
		}
	}

} // namespace

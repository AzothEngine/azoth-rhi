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

#include "azoth/rhi/backend/blocks/swapchain.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <CoreFoundation/CFCGTypes.h>

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTL4CommandQueue.hpp>
#include <Metal/MTLTexture.hpp>
#include <QuartzCore/CAMetalDrawable.hpp>

#include <cstdint>
#include <memory>
#include <utility>

namespace azo::rhi::metal4
{
	acquire_result metal4_swapchain_acquire(void * impl, [[maybe_unused]] std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.acquire");

		auto * swapchain							  = static_cast<metal4_swapchain *>(impl);
		metal4_device * device						  = swapchain->owner;
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		CA::MetalDrawable * drawable = swapchain->layer->nextDrawable();
		if (drawable == nullptr)
		{
			fail(error, error_code::eNativeApiError, "CAMetalLayer nextDrawable returned null");
			return acquire_result{ .status = swapchain_status::eOutOfDate };
		}

		swapchain->currentDrawable = NS::RetainPtr(drawable);

		if (MTL4::CommandQueue * queue = device->command_queue_for(queue_type::eGraphics); queue != nullptr)
		{
			queue->wait(drawable);
		}

		{
			NS::SharedPtr<MTL::Texture> texture = NS::RetainPtr(drawable->texture());

			if (metal4_texture_slot * slot = device->textures.resolve(swapchain->backBuffer, false); slot != nullptr)
			{
				slot->texture = texture;
				slot->format  = swapchain->format;
			}

			if (metal4_texture_view_slot * view = device->textureViews.resolve(swapchain->backBufferView, false); view != nullptr)
			{
				view->texture = std::move(texture);
			}
		}

		const std::uint32_t imageIndex = swapchain->frameCursor;
		swapchain->frameCursor		   = (swapchain->frameCursor + 1) % swapchain->imageCount;

		succeed(error);

		return acquire_result{
			.status			= swapchain_status::eOk,
			.imageIndex		= imageIndex,
			.imageAvailable = swapchain->imageAvailable,
		};
	}

	present_result metal4_swapchain_present(void * impl, [[maybe_unused]] std::uint32_t imageIndex, binary_semaphore_handle renderFinished,
		[[maybe_unused]] void * queueImpl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.present");

		auto * swapchain							  = static_cast<metal4_swapchain *>(impl);
		metal4_device * device						  = swapchain->owner;
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		if (!swapchain->currentDrawable)
		{
			fail(error, error_code::eInvalidState, "Metal present called without an acquired drawable");
			return present_result{ .status = swapchain_status::eError };
		}

		MTL4::CommandQueue * presentQueue = device->command_queue_for(queue_type::eGraphics);
		if (presentQueue == nullptr)
		{
			fail(error, error_code::eInvalidState, "Metal present requires a graphics queue");
			return present_result{ .status = swapchain_status::eError };
		}

		if (const auto * tracked = device->binarySemaphores.resolve(renderFinished, HandleAlreadyChecked); tracked != nullptr)
		{
			presentQueue->wait(tracked->event.get(), tracked->value);
		}

		presentQueue->signalDrawable(swapchain->currentDrawable.get());
		swapchain->currentDrawable->present();
		swapchain->currentDrawable.reset();

		succeed(error);

		return present_result{ .status = swapchain_status::eOk };
	}

	texture_handle metal4_swapchain_back_buffer(void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->backBuffer;
	}

	texture_view_handle metal4_swapchain_back_buffer_view(void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->backBufferView;
	}

	binary_semaphore_handle metal4_swapchain_present_semaphore(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		auto * swapchain = static_cast<metal4_swapchain *>(impl);

		if (swapchain->presentSemaphores.empty())
		{
			return {};
		}

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the wrap above bounds this.
		return swapchain->presentSemaphores[imageIndex % swapchain->presentSemaphores.size()];
	}

	rhi::format metal4_swapchain_format(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->format;
	}

	bool metal4_swapchain_supports_readback([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return true;
	}

	std::uint32_t metal4_swapchain_image_count(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->imageCount;
	}

	std::uint32_t metal4_swapchain_width(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->width;
	}

	std::uint32_t metal4_swapchain_height(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_swapchain *>(impl)->height;
	}

	bool metal4_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.swapchainResize");
		auto * swapchain  = static_cast<metal4_swapchain *>(impl);
		swapchain->width  = width;
		swapchain->height = height;
		swapchain->layer->setDrawableSize(CGSize{
			.width	= static_cast<CGFloat>(width),
			.height = static_cast<CGFloat>(height),
		});

		return succeed(error);
	}

	namespace
	{
		[[nodiscard]] present_mode effective_present_mode(present_mode mode) AZO_NOEXCEPT
		{
			return mode == present_mode::eImmediate ? present_mode::eImmediate : present_mode::eFifo;
		}

		present_mode metal4_swapchain_get_present_mode(void * impl) AZO_NOEXCEPT
		{
			return static_cast<metal4_swapchain *>(impl)->presentMode;
		}
	} // namespace

	bool metal4_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT
	{
		auto * swapchain	   = static_cast<metal4_swapchain *>(impl);
		swapchain->presentMode = effective_present_mode(mode);
		swapchain->layer->setDisplaySyncEnabled(swapchain->presentMode != present_mode::eImmediate);

		return succeed(error);
	}

	const swapchain_api & swapchain_block() AZO_NOEXCEPT
	{
		static const swapchain_api block
		{
			.acquireNextImage			 = &metal4_swapchain_acquire,
			.present					 = &metal4_swapchain_present,
			.getBackBuffer				 = &metal4_swapchain_back_buffer,
			.getBackBufferView			 = &metal4_swapchain_back_buffer_view,
			.getPerImagePresentSemaphore = &metal4_swapchain_present_semaphore,
			.getFormat					 = &metal4_swapchain_format,
			.getPresentMode				 = &metal4_swapchain_get_present_mode,
			.getImageCount				 = &metal4_swapchain_image_count,
			.getWidth					 = &metal4_swapchain_width,
			.getHeight					 = &metal4_swapchain_height,
			.resize						 = &metal4_swapchain_resize,
			.setPresentMode				 = &metal4_swapchain_set_present_mode,
			.supportsReadback			 = &metal4_swapchain_supports_readback,
		};

		return block;
	}

	void * metal4_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createSwapchain");

		auto * device								  = static_cast<metal4_device *>(impl);
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		// The surface handle is the CAMetalLayer pointer from the presentation backend.
		// NOLINTNEXTLINE(performance-no-int-to-ptr,cppcoreguidelines-pro-type-reinterpret-cast)
		auto * layer = reinterpret_cast<CA::MetalLayer *>(static_cast<std::uintptr_t>(desc.surface.value));
		if (layer == nullptr)
		{
			return fail_value<void *>(error, error_code::eInvalidArgument, "Metal swapchain requires a CAMetalLayer surface");
		}

		const std::uint32_t imageCount = desc.imageCount == 0 ? 3 : desc.imageCount;

		layer->setDevice(device->device.get());
		layer->setPixelFormat(metal_pixel_format(desc.preferredFormat));
		layer->setDrawableSize(CGSize{
			.width	= static_cast<CGFloat>(desc.width),
			.height = static_cast<CGFloat>(desc.height),
		});
		layer->setFramebufferOnly(false);
		const present_mode presentMode = effective_present_mode(desc.presentMode);
		layer->setDisplaySyncEnabled(presentMode != present_mode::eImmediate);

		auto swapchain			  = std::make_unique<metal4_swapchain>();
		swapchain->object		  = publishing_object<published<swapchain_api, &swapchain_block>>();
		swapchain->owner		  = device;
		swapchain->layer		  = layer;
		swapchain->format		  = desc.preferredFormat;
		swapchain->presentMode	  = presentMode;
		swapchain->width		  = desc.width;
		swapchain->height		  = desc.height;
		swapchain->imageCount	  = imageCount;
		swapchain->backBuffer	  = device->textures.store(metal4_texture_slot{
			.format	  = swapchain->format,
			.lifetime = slot_lifetime::eSwapchainBorrowed,
		});
		swapchain->backBufferView = device->textureViews.store(metal4_texture_view_slot{ .lifetime = slot_lifetime::eSwapchainBorrowed });
		swapchain->imageAvailable = metal4_create_binary_semaphore(device, binary_semaphore_desc{}, nullptr);
		swapchain->presentSemaphores.reserve(imageCount);
		for (std::uint32_t i = 0; i < imageCount; ++i)
		{
			swapchain->presentSemaphores.push_back(metal4_create_binary_semaphore(device, binary_semaphore_desc{}, nullptr));
		}

		metal4_swapchain * raw = swapchain.get();

		{
			device->swapchains.push_back(std::move(swapchain));
		}

		return return_value<void *>(raw, error);
	}

} // namespace azo::rhi::metal4

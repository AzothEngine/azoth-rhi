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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/swapchain_bundle.hpp"

#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <utility>

namespace azo::rhi::vulkan
{
	bool rebuild_swapchain_semaphores(vulkan_swapchain * swapchain)
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.rebuildSwapchainSemaphores");
		for (vk::Semaphore sem : swapchain->semaphores)
		{
			if (sem)
			{
				swapchain->owner->device.destroySemaphore(sem, nullptr, swapchain->owner->dispatch);
			}
		}

		const auto imageCount	 = static_cast<std::uint32_t>(swapchain->bundle.Images.size());
		swapchain->acquireBase	 = imageCount;
		swapchain->acquireCount	 = imageCount + 1;
		swapchain->acquireCursor = 0;

		const std::size_t total = static_cast<std::size_t>(imageCount) + swapchain->acquireCount;
		swapchain->semaphores.clear();
		if (!detail_rhi::try_reserve(swapchain->semaphores, total))
		{
			return false;
		}

		swapchain->semaphores.resize(total, vk::Semaphore{});

		for (vk::Semaphore & sem : swapchain->semaphores)
		{
			const auto created = swapchain->owner->device.createSemaphore({}, nullptr, swapchain->owner->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return false;
			}

			sem = created.value;
		}

		return true;
	}

	bool register_swapchain_back_buffers(vulkan_swapchain * swapchain)
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.registerSwapchainBackBuffers");
		vulkan_device * device		 = swapchain->owner;
		const std::size_t imageCount = swapchain->bundle.Images.size();

		if (swapchain->bundle.Views.size() != imageCount || swapchain->backBufferViews.size() != swapchain->backBufferTextures.size())
		{
			return false;
		}

		const std::size_t shared = std::min(imageCount, swapchain->backBufferTextures.size());

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		for (std::size_t i = 0; i < shared; ++i)
		{
			AZO_DISCARD(device->textureSlots.retire(swapchain->backBufferTextures[i], true));
			swapchain->backBufferTextures[i] = device->textureSlots.store(texture_slot{
				.image	  = swapchain->bundle.Images[i],
				.format	  = swapchain->bundle.ColorFormat,
				.lifetime = slot_lifetime::eSwapchainBorrowed,
			});

			AZO_DISCARD(device->textureViewSlots.retire(swapchain->backBufferViews[i], true));
			swapchain->backBufferViews[i] = device->textureViewSlots.store(texture_view_slot{
				.view	  = swapchain->bundle.Views[i],
				.format	  = swapchain->bundle.ColorFormat,
				.lifetime = slot_lifetime::eSwapchainBorrowed,
			});

			if (!swapchain->backBufferTextures[i].is_valid() || !swapchain->backBufferViews[i].is_valid())
			{
				return false;
			}
		}

		if (!detail_rhi::try_reserve(swapchain->backBufferTextures, imageCount) || !detail_rhi::try_reserve(swapchain->backBufferViews, imageCount))
		{
			return false;
		}

		for (std::size_t i = shared; i < imageCount; ++i)
		{
			const texture_handle texture = device->textureSlots.store(texture_slot{
				.image	  = swapchain->bundle.Images[i],
				.format	  = swapchain->bundle.ColorFormat,
				.lifetime = slot_lifetime::eSwapchainBorrowed,
			});

			const texture_view_handle view = device->textureViewSlots.store(texture_view_slot{
				.view	  = swapchain->bundle.Views[i],
				.format	  = swapchain->bundle.ColorFormat,
				.lifetime = slot_lifetime::eSwapchainBorrowed,
			});

			if (!texture.is_valid() || !view.is_valid())
			{
				return false;
			}

			swapchain->backBufferTextures.push_back(texture);
			swapchain->backBufferViews.push_back(view);
		}

		for (std::size_t i = imageCount; i < swapchain->backBufferTextures.size(); ++i)
		{
			AZO_DISCARD(device->textureSlots.retire(swapchain->backBufferTextures[i], true));
			AZO_DISCARD(device->textureViewSlots.retire(swapchain->backBufferViews[i], true));
		}

		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		swapchain->backBufferTextures.resize(imageCount);
		swapchain->backBufferViews.resize(imageCount);

		return true;
	}

	namespace
	{
		void release_unowned_swapchain(vulkan_device * device, vulkan_swapchain * swapchain) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.releaseUnownedSwapchain");
			for (const vk::Semaphore sem : swapchain->semaphores)
			{
				if (sem)
				{
					device->device.destroySemaphore(sem, nullptr, device->dispatch);
				}
			}

			swapchain->semaphores.clear();
			destroy_swapchain(device->device, device->dispatch, device->allocator, swapchain->bundle);
		}
	} // namespace

	void * vulkan_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createSwapchain");
		auto * device = static_cast<vulkan_device *>(impl);

		if (desc.surface.value == 0)
		{
			return fail_value<void *>(error, error_code::eInvalidHandle, "swapchain creation requires a valid surface");
		}

		const vk::SurfaceKHR surface(std::bit_cast<VkSurfaceKHR>(desc.surface.value));

		if (device->graphicsQueues.empty())
		{
			return fail_value<void *>(error, error_code::eInvalidState, "swapchain creation requires a graphics queue");
		}

		const auto presentSupport = device->phys.getSurfaceSupportKHR(device->graphicsFamily, surface, device->dispatch);
		if (presentSupport.result != vk::Result::eSuccess || presentSupport.value == VK_FALSE)
		{
			return fail_value<void *>(error, error_code::eUnsupportedFeature, "the graphics queue family cannot present to this surface");
		}

		azo::vector<vk::Format> desiredFormats;
		azo::vector<vk::PresentModeKHR> desiredPresentModes;
		if (!detail_rhi::try_reserve(desiredFormats, 1 + desc.formatFallbacks.size()) ||
			!detail_rhi::try_reserve(desiredPresentModes, 1 + desc.presentModeFallbacks.size()))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan swapchain preference list allocation failed");
		}

		desiredFormats.push_back(map_format(desc.preferredFormat));
		for (const rhi::format format : desc.formatFallbacks)
		{
			desiredFormats.push_back(map_format(format));
		}

		desiredPresentModes.push_back(map_present_mode(desc.presentMode));
		for (const present_mode mode : desc.presentModeFallbacks)
		{
			desiredPresentModes.push_back(map_present_mode(mode));
		}

		swapchain_bundle bundle = create_swapchain(device->device,
			device->dispatch,
			device->phys,
			device->allocator,
			surface,
			desc.width,
			desc.height,
			nullptr,
			desiredFormats,
			desiredPresentModes,
			desc.imageCount);
		if (!bundle.Swapchain)
		{
			return fail_native_value<void *>(error, "Vulkan swapchain creation failed", bundle.Failure);
		}

		std::unique_ptr<vulkan_swapchain> swapchain{ new (std::nothrow) vulkan_swapchain() };
		if (swapchain == nullptr)
		{
			destroy_swapchain(device->device, device->dispatch, device->allocator, bundle);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan swapchain allocation failed");
		}

		swapchain->object  = publishing_object<published<swapchain_api, &swapchain_block>>();
		swapchain->owner   = device;
		swapchain->surface = surface;
		swapchain->bundle  = std::move(bundle);
		if (!rebuild_swapchain_semaphores(swapchain.get()) || !register_swapchain_back_buffers(swapchain.get()))
		{
			release_unowned_swapchain(device, swapchain.get());
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan swapchain back buffer registration failed");
		}

		swapchain->desiredFormats	   = std::move(desiredFormats);
		swapchain->desiredPresentModes = std::move(desiredPresentModes);
		swapchain->desiredImageCount   = desc.imageCount;

		vulkan_swapchain * raw = swapchain.get();
		swapchain->id		   = device->nextSwapchainId++ & SwapchainIdMask;
		if (!detail_rhi::try_push_back(device->swapchains, std::move(swapchain)))
		{
			release_unowned_swapchain(device, raw);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan swapchain allocation failed");
		}

		return return_value(raw, error);
	}

	bool vulkan_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.swapchain.resize");
		auto * swapchain	   = static_cast<vulkan_swapchain *>(impl);
		vulkan_device * device = swapchain->owner;

		swapchain_bundle next = create_swapchain(device->device,
			device->dispatch,
			device->phys,
			device->allocator,
			swapchain->surface,
			width,
			height,
			swapchain->bundle.Swapchain,
			swapchain->desiredFormats,
			swapchain->desiredPresentModes,
			swapchain->desiredImageCount);

		if (!next.Swapchain)
		{
			return fail_native(error, "Vulkan swapchain resize failed", next.Failure);
		}

		destroy_swapchain(device->device, device->dispatch, device->allocator, swapchain->bundle);
		swapchain->bundle = std::move(next);
		if (!rebuild_swapchain_semaphores(swapchain) || !register_swapchain_back_buffers(swapchain))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan swapchain back buffer registration failed");
		}

		return succeed(error);
	}

	bool vulkan_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT
	{
		auto * swapchain = static_cast<vulkan_swapchain *>(impl);
		swapchain->desiredPresentModes.assign(1, map_present_mode(mode));

		return succeed(error);
	}

	[[nodiscard]] swapchain_status map_swapchain_status(vk::Result result) AZO_NOEXCEPT
	{
		switch (result)
		{
		case vk::Result::eSuboptimalKHR:	   return swapchain_status::eSuboptimal;
		case vk::Result::eErrorOutOfDateKHR:   return swapchain_status::eOutOfDate;
		case vk::Result::eErrorSurfaceLostKHR: return swapchain_status::eSurfaceLost;
		case vk::Result::eErrorDeviceLost:	   return swapchain_status::eDeviceLost;
		case vk::Result::eTimeout:
		case vk::Result::eNotReady:			   return swapchain_status::eTimeout;
		default:							   return swapchain_status::eOk;
		}
	}

	acquire_result vulkan_acquire(void * impl, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.acquire");
		auto * swapchain		 = static_cast<vulkan_swapchain *>(impl);
		const std::uint32_t slot = swapchain->acquireBase + (swapchain->acquireCursor % swapchain->acquireCount);
		swapchain->acquireCursor = (swapchain->acquireCursor + 1) % swapchain->acquireCount;
		const vk::Semaphore sem	 = azo::rhi::detail_rhi::at(swapchain->semaphores, slot);

		const vk::ResultValue<std::uint32_t> acquired =
			swapchain->owner->device.acquireNextImageKHR(swapchain->bundle.Swapchain, timeoutNanoseconds, sem, nullptr, swapchain->owner->dispatch);
		const swapchain_status status = map_swapchain_status(acquired.result);

		if (status == swapchain_status::eDeviceLost || (status == swapchain_status::eOk && acquired.result != vk::Result::eSuccess))
		{
			fail_native(error, "vkAcquireNextImageKHR failed", acquired.result);
			return acquire_result{ .status = status == swapchain_status::eDeviceLost ? status : swapchain_status::eError };
		}

		if (acquired.result != vk::Result::eSuccess && acquired.result != vk::Result::eSuboptimalKHR)
		{
			return return_value(
				acquire_result{
					.status			= status,
					.imageIndex		= 0,
					.imageAvailable = {},
				},
				error);
		}

		return return_value(
			acquire_result{
				.status			= status,
				.imageIndex		= acquired.value,
				.imageAvailable = {
					.index		= encode_wsi_semaphore(swapchain->id, slot),
					.generation = 1,
				},
			},
			error);
	}

	present_result vulkan_present(void * impl, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, void * queueImpl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.present");
		auto * swapchain = static_cast<vulkan_swapchain *>(impl);
		auto * queue	 = static_cast<vulkan_queue *>(queueImpl);

		const std::uint32_t swapchainId = (renderFinished.index >> SwapchainIdShift) & SwapchainIdMask;
		const std::uint32_t slot		= renderFinished.index & SwapchainSlotMask;
		if ((renderFinished.index & DeviceBinarySemaphoreBit) != 0 || swapchainId != swapchain->id || slot >= swapchain->semaphores.size())
		{
			fail(error, error_code::eInvalidHandle, "present render-finished semaphore is not a back buffer semaphore of this swapchain");
			return present_result{ .status = swapchain_status::eError };
		}

		const vk::Semaphore wait = azo::rhi::detail_rhi::at(swapchain->semaphores, slot);

		if (imageIndex >= swapchain->backBufferTextures.size())
		{
			fail(error, error_code::eInvalidArgument, "present names an image index this swapchain does not have");
			return present_result{ .status = swapchain_status::eError };
		}

		const vk::PresentInfoKHR present(wait, swapchain->bundle.Swapchain, imageIndex);
		const vk::Result result		  = queue->queue.presentKHR(present, queue->owner->dispatch);
		const swapchain_status status = map_swapchain_status(result);

		if (status == swapchain_status::eDeviceLost || (status == swapchain_status::eOk && result != vk::Result::eSuccess))
		{
			fail_native(error, "vkQueuePresentKHR failed", result);
			return present_result{ .status = status == swapchain_status::eDeviceLost ? status : swapchain_status::eError };
		}

		return return_value(present_result{ .status = status }, error);
	}

	rhi::format vulkan_swapchain_format(void * impl) AZO_NOEXCEPT
	{
		return map_vk_format(static_cast<vulkan_swapchain *>(impl)->bundle.ColorFormat);
	}

	present_mode vulkan_swapchain_get_present_mode(void * impl) AZO_NOEXCEPT
	{
		return map_vk_present_mode(static_cast<vulkan_swapchain *>(impl)->bundle.PresentMode);
	}

	bool vulkan_swapchain_supports_readback(void * impl) AZO_NOEXCEPT
	{
		return static_cast<vulkan_swapchain *>(impl)->bundle.CaptureCapable;
	}

	std::uint32_t vulkan_swapchain_image_count(void * impl) AZO_NOEXCEPT
	{
		return static_cast<std::uint32_t>(static_cast<vulkan_swapchain *>(impl)->bundle.Images.size());
	}

	std::uint32_t vulkan_swapchain_width(void * impl) AZO_NOEXCEPT
	{
		return static_cast<vulkan_swapchain *>(impl)->bundle.Extent.width;
	}

	std::uint32_t vulkan_swapchain_height(void * impl) AZO_NOEXCEPT
	{
		return static_cast<vulkan_swapchain *>(impl)->bundle.Extent.height;
	}

	texture_handle vulkan_swapchain_back_buffer(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		const auto * swapchain = static_cast<vulkan_swapchain *>(impl);
		if (imageIndex >= swapchain->backBufferTextures.size())
		{
			return {};
		}

		return swapchain->backBufferTextures[imageIndex]; // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	texture_view_handle vulkan_swapchain_back_buffer_view(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		const auto * swapchain = static_cast<vulkan_swapchain *>(impl);
		if (imageIndex >= swapchain->backBufferViews.size())
		{
			return {};
		}

		return swapchain->backBufferViews[imageIndex]; // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	binary_semaphore_handle vulkan_swapchain_present_semaphore(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		const auto * swapchain = static_cast<vulkan_swapchain *>(impl);

		if (imageIndex >= swapchain->acquireBase)
		{
			return {};
		}

		return binary_semaphore_handle{
			.index		= encode_wsi_semaphore(swapchain->id, imageIndex),
			.generation = 1,
		};
	}

} // namespace azo::rhi::vulkan

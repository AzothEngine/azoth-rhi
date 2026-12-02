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

#include "__backends/vulkan/swapchain_bundle.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/profiling.hpp"

#include "__backends/vulkan/enumeration.hpp"

#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>

namespace azo::rhi::vulkan
{

	vk::PresentModeKHR select_present_mode(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, vk::SurfaceKHR surface, std::span<const vk::PresentModeKHR> desired)
	{
		const auto supported = enumerate<vk::PresentModeKHR>(
			[&](std::uint32_t * count, vk::PresentModeKHR * values)
			{
				return phys.getSurfacePresentModesKHR(surface, count, values, dispatch);
			});
		if (supported.result != vk::Result::eSuccess)
		{
			return vk::PresentModeKHR::eFifo;
		}

		for (const vk::PresentModeKHR mode : desired)
		{
			if (mode == vk::PresentModeKHR::eFifo || std::ranges::find(supported.value, mode) != supported.value.end())
			{
				return mode;
			}
		}

		return vk::PresentModeKHR::eFifo;
	}

	swapchain_bundle create_swapchain(vk::Device device, const vk::detail::DispatchLoaderDynamic & dispatch, vk::PhysicalDevice phys, VmaAllocator allocator,
		vk::SurfaceKHR surface, std::uint32_t width, std::uint32_t height, vk::SwapchainKHR old, std::span<const vk::Format> desiredFormats,
		std::span<const vk::PresentModeKHR> desiredPresentModes, std::uint32_t desiredImageCount)
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createSwapchainBundle");

		swapchain_bundle sc;

		const auto failed = [](vk::Result result) AZO_NOEXCEPT
		{
			swapchain_bundle bundle;
			bundle.Failure = result;
			return bundle;
		};

		const auto surfaceCaps = phys.getSurfaceCapabilitiesKHR(surface, dispatch);
		if (surfaceCaps.result != vk::Result::eSuccess)
		{
			return failed(surfaceCaps.result);
		}

		const vk::SurfaceCapabilitiesKHR & caps = surfaceCaps.value;

		const auto surfaceFormats = enumerate<vk::SurfaceFormatKHR>(
			[&](std::uint32_t * count, vk::SurfaceFormatKHR * values)
			{
				return phys.getSurfaceFormatsKHR(surface, count, values, dispatch);
			});
		if (surfaceFormats.result != vk::Result::eSuccess || surfaceFormats.value.empty())
		{
			return failed(surfaceFormats.result);
		}

		const azo::vector<vk::SurfaceFormatKHR> & formats = surfaceFormats.value;
		sc.ColorFormat									  = formats.front().format;
		vk::ColorSpaceKHR colorSpace					  = formats.front().colorSpace;

		for (const vk::Format desiredFormat : desiredFormats)
		{
			const vk::SurfaceFormatKHR * match = nullptr;
			for (const vk::SurfaceFormatKHR & f : formats)
			{
				if (f.format != desiredFormat)
				{
					continue;
				}

				if (f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
				{
					match = &f;
					break;
				}

				if (match == nullptr)
				{
					match = &f;
				}
			}

			if (match != nullptr)
			{
				sc.ColorFormat = match->format;
				colorSpace	   = match->colorSpace;
				break;
			}
		}

		sc.Extent = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent
														   : vk::Extent2D(std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width),
																 std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height));

		std::uint32_t imageCount = desiredImageCount != 0 ? desiredImageCount : caps.minImageCount + 1;
		imageCount				 = std::max(imageCount, caps.minImageCount);
		if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount)
		{
			imageCount = caps.maxImageCount;
		}

		sc.PresentMode = select_present_mode(phys, dispatch, surface, desiredPresentModes);

		vk::ImageUsageFlags scUsage = vk::ImageUsageFlagBits::eColorAttachment;
		if (caps.supportedUsageFlags & vk::ImageUsageFlagBits::eTransferSrc)
		{
			scUsage |= vk::ImageUsageFlagBits::eTransferSrc;
			sc.CaptureCapable = true;
		}

		vk::SwapchainCreateInfoKHR const info({},
			surface,
			imageCount,
			sc.ColorFormat,
			colorSpace,
			sc.Extent,
			1,
			scUsage,
			vk::SharingMode::eExclusive,
			{},
			caps.currentTransform,
			vk::CompositeAlphaFlagBitsKHR::eOpaque,
			sc.PresentMode,
			VK_TRUE,
			old);

		const auto created = device.createSwapchainKHR(info, nullptr, dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return failed(created.result);
		}

		sc.Swapchain = created.value;

		auto images = enumerate<vk::Image>(
			[&](std::uint32_t * count, vk::Image * values)
			{
				return device.getSwapchainImagesKHR(sc.Swapchain, count, values, dispatch);
			});
		if (images.result != vk::Result::eSuccess)
		{
			destroy_swapchain(device, dispatch, allocator, sc);
			return failed(images.result);
		}

		sc.Images = std::move(images.value);

		for (vk::Image const img : sc.Images)
		{
			const auto view = device.createImageView(
				vk::ImageViewCreateInfo(
					{}, img, vk::ImageViewType::e2D, sc.ColorFormat, {}, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)),
				nullptr,
				dispatch);
			if (view.result != vk::Result::eSuccess || !detail_rhi::try_push_back(sc.Views, view.value))
			{
				if (view.result == vk::Result::eSuccess)
				{
					device.destroyImageView(view.value, nullptr, dispatch);
				}

				destroy_swapchain(device, dispatch, allocator, sc);
				return failed(view.result);
			}
		}

		const VkImageCreateInfo depthInfo = vk::ImageCreateInfo({},
			vk::ImageType::e2D,
			sc.DepthFormat,
			vk::Extent3D(sc.Extent.width, sc.Extent.height, 1),
			1,
			1,
			vk::SampleCountFlagBits::e1,
			vk::ImageTiling::eOptimal,
			vk::ImageUsageFlagBits::eDepthStencilAttachment);

		VmaAllocationCreateInfo depthAllocInfo{};
		depthAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

		VkImage rawDepth = VK_NULL_HANDLE;
		if (const VkResult depthCreated = vmaCreateImage(allocator, &depthInfo, &depthAllocInfo, &rawDepth, &sc.DepthAllocation, nullptr);
			depthCreated != VK_SUCCESS)
		{
			destroy_swapchain(device, dispatch, allocator, sc);
			return failed(static_cast<vk::Result>(depthCreated));
		}

		sc.DepthImage		 = vk::Image(rawDepth);
		const auto depthView = device.createImageView(
			vk::ImageViewCreateInfo(
				{}, sc.DepthImage, vk::ImageViewType::e2D, sc.DepthFormat, {}, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1)),
			nullptr,
			dispatch);
		if (depthView.result != vk::Result::eSuccess)
		{
			destroy_swapchain(device, dispatch, allocator, sc);
			return failed(depthView.result);
		}

		sc.DepthView = depthView.value;

		return sc;
	}

	void destroy_swapchain(vk::Device device, const vk::detail::DispatchLoaderDynamic & dispatch, VmaAllocator allocator, swapchain_bundle & sc)
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.destroySwapchainBundle");

		if (sc.DepthView)
		{
			device.destroyImageView(sc.DepthView, nullptr, dispatch);
		}

		if (sc.DepthImage)
		{
			vmaDestroyImage(allocator, sc.DepthImage, sc.DepthAllocation);
		}

		for (vk::ImageView const v : sc.Views)
		{
			device.destroyImageView(v, nullptr, dispatch);
		}

		sc.Views.clear();
		sc.Images.clear();

		if (sc.Swapchain)
		{
			device.destroySwapchainKHR(sc.Swapchain, nullptr, dispatch);
		}

		sc = {};
	}

} // namespace azo::rhi::vulkan

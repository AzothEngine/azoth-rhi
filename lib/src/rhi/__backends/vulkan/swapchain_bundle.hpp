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

#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/api.hpp"

#include <vk_mem_alloc.h>

#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <span>

namespace azo::rhi::vulkan
{

	struct swapchain_bundle
	{
		vk::SwapchainKHR Swapchain;
		vk::Format ColorFormat = vk::Format::eB8G8R8A8Srgb;
		vk::Extent2D Extent;
		azo::vector<vk::Image> Images;
		azo::vector<vk::ImageView> Views;
		vk::Image DepthImage;
		VmaAllocation DepthAllocation = nullptr;
		vk::ImageView DepthView;
		vk::Format DepthFormat = vk::Format::eD32Sfloat;

		vk::PresentModeKHR PresentMode = vk::PresentModeKHR::eFifo;

		bool CaptureCapable = false;

		vk::Result Failure = vk::Result::eSuccess;
	};

	vk::PresentModeKHR select_present_mode(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, vk::SurfaceKHR surface, std::span<const vk::PresentModeKHR> desired);

	swapchain_bundle create_swapchain(vk::Device device, const vk::detail::DispatchLoaderDynamic & dispatch, vk::PhysicalDevice phys, VmaAllocator allocator,
		vk::SurfaceKHR surface, std::uint32_t width, std::uint32_t height, vk::SwapchainKHR old, std::span<const vk::Format> desiredFormats,
		std::span<const vk::PresentModeKHR> desiredPresentModes, std::uint32_t desiredImageCount = 0);

	AZO_RHI_API void destroy_swapchain(vk::Device device, const vk::detail::DispatchLoaderDynamic & dispatch, VmaAllocator allocator, swapchain_bundle & sc);

} // namespace azo::rhi::vulkan

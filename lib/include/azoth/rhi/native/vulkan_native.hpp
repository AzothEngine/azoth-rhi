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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <span>

struct VmaAllocator_T;

namespace azo::rhi
{

	template <>
	struct native_buffer<vulkan_api> final
	{
		vk::Buffer buffer;
	};

	template <>
	struct native_texture<vulkan_api> final
	{
		vk::Image image;
	};

	template <>
	struct native_texture_view<vulkan_api> final
	{
		vk::ImageView view;
	};

	template <>
	struct native_sampler<vulkan_api> final
	{
		vk::Sampler sampler;
	};

	template <>
	struct native_timeline<vulkan_api> final
	{
		vk::Semaphore semaphore;
	};

	template <>
	struct native_binary_semaphore<vulkan_api> final
	{
		vk::Semaphore semaphore;
	};

	struct vulkan_native_device final
	{
		vk::Instance instance;
		vk::PhysicalDevice physicalDevice;
		vk::Device device;
		vk::Queue graphicsQueue;
		std::uint32_t graphicsQueueFamily = 0;
		VmaAllocator_T * allocator		  = nullptr;
		bool debugUtils					  = false;

		const vk::detail::DispatchLoaderDynamic * dispatch = nullptr;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<vulkan_native_device> get_vulkan_native_device(rhi::device device);

	[[nodiscard]] AZO_RHI_API rhi::result<void> set_vulkan_device_surface(rhi::device device, vk::SurfaceKHR surface);

	struct vulkan_native_swapchain final
	{
		vk::SwapchainKHR swapchain;
		vk::Format colorFormat = vk::Format::eUndefined;
		vk::Format depthFormat = vk::Format::eUndefined;
		vk::Extent2D extent;
		std::span<const vk::Image> images;
		std::span<const vk::ImageView> views;
		vk::Image depthImage;
		vk::ImageView depthView;
		vk::PresentModeKHR presentMode = vk::PresentModeKHR::eFifo;
		bool captureCapable			   = false;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<vulkan_native_swapchain> get_vulkan_native_swapchain(rhi::swapchain swapchain);

	[[nodiscard]] AZO_RHI_API rhi::result<vk::Semaphore> get_vulkan_semaphore(rhi::swapchain swapchain, binary_semaphore_handle semaphore);

	[[nodiscard]] AZO_RHI_API vk::CommandBuffer get_vulkan_command_buffer(command_list commandList);

	[[nodiscard]] AZO_RHI_API vk::CommandPool get_vulkan_command_pool(command_pool commandPool);

} // namespace azo::rhi

namespace azo::rhi::native
{

	struct vulkan_queue_view final
	{
		vk::Queue queue;
		std::uint32_t familyIndex = 0;
	};

	struct vulkan_command_list_view final
	{
		vk::CommandBuffer commandBuffer;
	};

	template <>
	struct native_access<vulkan_api> final
	{
		using queue_view		= vulkan_queue_view;
		using command_list_view = vulkan_command_list_view;

		[[nodiscard]] static AZO_RHI_API vulkan_command_list_view make_command_list_view(void * commandListImpl) AZO_NOEXCEPT;
	};

} // namespace azo::rhi::native

namespace azo::rhi
{

	[[nodiscard]] AZO_RHI_API rhi::result<native::vulkan_queue_view> get_vulkan_queue_view(rhi::queue queue);

} // namespace azo::rhi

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

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/flat_hash_map.hpp"
#include "azoth/core/stl/hash.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/rhi.hpp"

#include "vulkan/vk_platform.h"
#include "vulkan/vulkan_core.h"

#include "__backends/vulkan/enumeration.hpp"
#include "__backends/vulkan/swapchain_bundle.hpp"

#include <vk_mem_alloc.h>

#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace azo::rhi::vulkan
{
	struct vulkan_instance final
	{
		const backend_object * object = nullptr;
		api_version apiVersion{};
		vk::Instance instance;

		vk::detail::DispatchLoaderDynamic dispatch;

		bool debugUtils = false;
		azo::vector<azo::string> adapterNames;
		azo::vector<azo::string> driverInfos;
		azo::vector<azo::string> driverVersions;

		vk::DebugUtilsMessengerEXT debugMessenger;
		std::atomic<std::uint64_t> validationErrors{ 0 };
		std::atomic<std::uint64_t> validationWarnings{ 0 };

		bool breakOnError	= false;
		bool breakOnWarning = false;

		validation_message_callback onMessage = nullptr;
		void * messageUserData				  = nullptr;

		vulkan_instance()										 = default;
		vulkan_instance(const vulkan_instance &)				 = delete;
		vulkan_instance & operator=(const vulkan_instance &)	 = delete;
		vulkan_instance(vulkan_instance &&) AZO_NOEXCEPT			 = delete;
		vulkan_instance & operator=(vulkan_instance &&) AZO_NOEXCEPT = delete;

		~vulkan_instance()
		{
			if (instance)
			{
				if (debugMessenger)
				{
					instance.destroyDebugUtilsMessengerEXT(debugMessenger, nullptr, dispatch);
				}

				instance.destroy(nullptr, dispatch);
			}
		}
	};

	AZO_RHI_API void report_instance_message(
		const vulkan_instance * instance, validation_message_severity severity, const char * source, const char * message) AZO_NOEXCEPT;

	struct buffer_slot final
	{
		VkBuffer buffer			 = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		VkDeviceSize size		 = 0;
		bool coherent			 = false;
		bool hostVisible		 = false;

		void * mapped = nullptr;
		bounded_count mapCount;

		VkDeviceMemory placedMemory = VK_NULL_HANDLE;
		VkDeviceSize placedOffset	= 0;
		heap_handle placedHeap{};

		bool sparse = false;

		flags<external_handle_type> exportableHandleTypes;

		slot_lifetime lifetime = slot_lifetime::eOwned;

		buffer_desc desc{};
	};

	struct texture_slot final
	{
		VkImage image			 = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		vk::Format format;
		vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
		std::uint32_t mipLevels			= 1;
		std::uint32_t arrayLayers		= 1;
		std::uint32_t width				= 1;
		std::uint32_t height			= 1;
		std::uint32_t depth				= 1;
		rhi::format rhiFormat			= format::eUndefined;
		flags<texture_usage> usage;
		bool mutableFormat = false;

		bool sparse = false;

		flags<external_handle_type> exportableHandleTypes;

		slot_lifetime lifetime = slot_lifetime::eOwned;

		texture_desc desc{};
	};

	struct texture_view_slot final
	{
		vk::ImageView view;
		vk::Format format				= vk::Format::eUndefined;
		vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
		slot_lifetime lifetime			= slot_lifetime::eOwned;
	};

	struct pipeline_layout_slot final
	{
		vk::PipelineLayout layout;
		azo::vector<descriptor_set_layout_handle> sets;
	};

	struct graphics_pipeline_slot final
	{
		vk::Pipeline pipeline;
	};

	struct timeline_slot final
	{
		vk::Semaphore semaphore;

		flags<external_handle_type> exportableHandleTypes;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct query_pool_slot final
	{
		vk::QueryPool pool;
		std::uint32_t queryCount = 0;
	};

	struct sampler_slot final
	{
		vk::Sampler sampler;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct compute_pipeline_slot final
	{
		vk::Pipeline pipeline;
	};

	struct pipeline_cache_slot final
	{
		vk::PipelineCache cache;
		azo::vector<std::uint8_t> data;
	};

	struct binary_semaphore_slot final
	{
		vk::Semaphore semaphore;

		flags<external_handle_type> exportableHandleTypes;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct descriptor_set_layout_slot final
	{
		vk::DescriptorSetLayout layout;

		azo::vector<descriptor_binding> bindings;
	};

	struct vulkan_descriptor_arena;

	struct descriptor_set_slot final
	{
		vk::DescriptorSet set;

		const vulkan_descriptor_arena * arena = nullptr;

		descriptor_set_layout_handle layout{};
	};

	struct heap_slot final
	{
		vk::DeviceMemory memory;
		vk::DeviceSize size			  = 0;
		std::uint32_t memoryTypeIndex = 0;
		bool hostVisible			  = false;
		bool coherent				  = false;

		void * mapped = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct render_pass_attachment_key final
	{
		vk::Format format				= vk::Format::eUndefined;
		vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
		vk::AttachmentLoadOp loadOp		= vk::AttachmentLoadOp::eDontCare;
		vk::AttachmentStoreOp storeOp	= vk::AttachmentStoreOp::eDontCare;
		vk::ImageLayout layout			= vk::ImageLayout::eUndefined;

		bool operator==(const render_pass_attachment_key &) const AZO_NOEXCEPT = default;
	};

	struct render_pass_key final
	{
		// NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): Enum members have explicit initializers.
		azo::array<render_pass_attachment_key, 8> colors{};
		std::uint32_t colorCount = 0;
		bool hasDepth			 = false;
		render_pass_attachment_key depth{};

		bool operator==(const render_pass_key &) const AZO_NOEXCEPT = default;
	};

	struct render_pass_key_hash final
	{
		[[nodiscard]] std::size_t operator()(const render_pass_key & key) const AZO_NOEXCEPT
		{
			hash::fnv1a64 hash;
			const auto fold = [&hash](std::size_t value) AZO_NOEXCEPT
			{
				hash.mix(value);
			};

			const auto foldAttachment = [&fold](const render_pass_attachment_key & a) AZO_NOEXCEPT
			{
				fold(static_cast<std::size_t>(std::to_underlying(a.format)));
				fold(static_cast<std::size_t>(std::to_underlying(a.samples)));
				fold(static_cast<std::size_t>(std::to_underlying(a.loadOp)));
				fold(static_cast<std::size_t>(std::to_underlying(a.storeOp)));
				fold(static_cast<std::size_t>(std::to_underlying(a.layout)));
			};

			for (std::uint32_t i = 0; i < key.colorCount; ++i)
			{
				// The key builder clamps colorCount to this array.
				// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
				foldAttachment(key.colors[i]);
				// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
			}

			fold(key.colorCount);
			if (key.hasDepth)
			{
				foldAttachment(key.depth);
			}

			return static_cast<std::size_t>(hash.value());
		}
	};

	struct vulkan_device;

	struct vulkan_swapchain final
	{
		const backend_object * object = nullptr;
		vulkan_device * owner		  = nullptr;
		vk::SurfaceKHR surface;
		swapchain_bundle bundle;

		azo::vector<vk::Semaphore> semaphores;
		std::uint32_t acquireBase	= 0;
		std::uint32_t acquireCount	= 0;
		std::uint32_t acquireCursor = 0;

		std::uint32_t id = 0;

		azo::vector<texture_handle> backBufferTextures;
		azo::vector<texture_view_handle> backBufferViews;

		azo::vector<vk::Format> desiredFormats;
		azo::vector<vk::PresentModeKHR> desiredPresentModes;
		std::uint32_t desiredImageCount = 0;
	};

	inline constexpr std::uint32_t NoSubmitTimeline = 0xffffffffu;

	// One timeline semaphore per real queue. Every submit on it signals an increasing value.
	struct submit_timeline final
	{
		vk::Semaphore semaphore;
		queue_type type		= queue_type::eGraphics;
		std::uint32_t index = 0;

		// Two rhi::queue objects can name one real queue. A caller may serialize per object only.
		std::atomic<std::uint64_t> counter{ 0 };

		// Drain only submitted values. A failed submit can reserve a value nothing will signal.
		std::atomic<std::uint64_t> submitted{ 0 };
	};

	struct vulkan_queue final
	{
		const backend_object * object = nullptr;
		vulkan_device * owner		  = nullptr;
		vk::Queue queue;
		queue_type type			  = queue_type::eGraphics;
		std::uint32_t familyIndex = 0;

		// Indexes the device-owned counter. Several vulkan_queue wrappers can share a native queue.
		std::uint32_t submitTimeline = NoSubmitTimeline;
	};

	struct vulkan_command_list;

	// Replaced by begin. Kept until its earlier submission completes.
	struct retired_command_buffer final
	{
		vk::CommandBuffer buffer;
		std::uint32_t submitTimeline = NoSubmitTimeline;
		std::uint64_t submitValue	 = 0;
		azo::vector<timeline_point> callerSignals;
	};

	struct vulkan_command_pool final
	{
		const backend_object * object = nullptr;
		vulkan_device * owner		  = nullptr;
		vk::CommandPool pool;
		std::uint32_t family = 0;

		// vkBeginCommandBuffer resets a used buffer in place only if the pool has eResetCommandBuffer.
		// https://docs.vulkan.org/spec/latest/chapters/cmdbuffers.html#VUID-vkBeginCommandBuffer-commandBuffer-00050
		bool resetsIndividualLists = false;

		azo::vector<vk::Framebuffer> framebuffers;

		azo::vector<vulkan_command_list *> lists;
		std::size_t handedOut = 0;

		azo::vector<retired_command_buffer> retired;

		azo::flat_hash_map<render_pass_key, vk::RenderPass, render_pass_key_hash> renderPasses;
	};

	struct vulkan_command_list final
	{
		const backend_object * object = nullptr;
		vulkan_device * owner		  = nullptr;
		vulkan_command_pool * pool	  = nullptr;
		vk::CommandBuffer buffer;
		std::uint32_t family = 0;

		list_lifecycle lifecycle = list_lifecycle::eFresh;
		bool rendering			 = false;
		pass_timestamp_scope passScope{};

		// No atomics: one thread owns each list and callers synchronize transfers.
		std::uint32_t submitTimeline = NoSubmitTimeline;
		std::uint64_t submitValue	 = 0;
		// A caller who waited on one of these may reuse the list before submitValue is reached.
		azo::vector<timeline_point> callerSignals;

		vk::QueryPool pendingEndTimestamp;
		std::uint32_t pendingEndTimestampQuery = 0;
	};

	struct vulkan_descriptor_arena final
	{
		const backend_object * object = nullptr;
		vulkan_device * owner		  = nullptr;
		vk::DescriptorPool pool;
	};

	using detail_rhi::GpuBufferPool;
	using detail_rhi::GpuHeapPool;
	using detail_rhi::GpuTexturePool;

	inline void profile_vma_allocation(
		[[maybe_unused]] VmaAllocator allocator, [[maybe_unused]] VmaAllocation allocation, [[maybe_unused]] c_string pool) AZO_NOEXCEPT
	{
#ifdef AZOTH_RHI_ENABLE_PROFILING
		if (allocation == nullptr || get_profiler() == nullptr)
		{
			return;
		}

		VmaAllocationInfo info{};
		vmaGetAllocationInfo(allocator, allocation, &info);
		AZO_RHI_PROFILE_ALLOC_S(allocation, info.size, pool, AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH);
#endif
	}

	inline void profile_vma_release([[maybe_unused]] VmaAllocation allocation, [[maybe_unused]] c_string pool) AZO_NOEXCEPT
	{
		if (allocation != nullptr)
		{
			AZO_RHI_PROFILE_FREE(allocation, pool);
		}
	}

	inline void profile_device_memory([[maybe_unused]] vk::DeviceMemory memory, [[maybe_unused]] vk::DeviceSize size) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ALLOC_S(static_cast<void *>(static_cast<VkDeviceMemory>(memory)), size, GpuHeapPool, AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH);
	}

	inline void profile_device_memory_release([[maybe_unused]] vk::DeviceMemory memory) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_FREE(static_cast<void *>(static_cast<VkDeviceMemory>(memory)), GpuHeapPool);
	}

	struct pending_free final
	{
		retire_point safeAfter{};
		VkBuffer buffer			 = VK_NULL_HANDLE;
		VkImage image			 = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		vk::ImageView view;
		vk::PipelineLayout pipelineLayout;
		vk::Pipeline pipeline;
		vk::Semaphore semaphore;
		vk::QueryPool queryPool;
		vk::Sampler sampler;
		vk::PipelineCache pipelineCache;
		vk::Semaphore binarySemaphore;
		vk::DescriptorSetLayout descriptorSetLayout;
		vk::DeviceMemory deviceMemory;
	};

	inline void free_pending(
		vk::Device device, const vk::detail::DispatchLoaderDynamic & dispatch, VmaAllocator allocator, const pending_free & pending) AZO_NOEXCEPT
	{
		if (pending.view)
		{
			device.destroyImageView(pending.view, nullptr, dispatch);
		}

		if (pending.image != VK_NULL_HANDLE)
		{
			profile_vma_release(pending.allocation, GpuTexturePool);
			vmaDestroyImage(allocator, pending.image, pending.allocation);
		}
		else if (pending.buffer != VK_NULL_HANDLE)
		{
			profile_vma_release(pending.allocation, GpuBufferPool);
			vmaDestroyBuffer(allocator, pending.buffer, pending.allocation);
		}

		if (pending.pipeline)
		{
			device.destroyPipeline(pending.pipeline, nullptr, dispatch);
		}

		if (pending.pipelineLayout)
		{
			device.destroyPipelineLayout(pending.pipelineLayout, nullptr, dispatch);
		}

		if (pending.semaphore)
		{
			device.destroySemaphore(pending.semaphore, nullptr, dispatch);
		}

		if (pending.queryPool)
		{
			device.destroyQueryPool(pending.queryPool, nullptr, dispatch);
		}

		if (pending.sampler)
		{
			device.destroySampler(pending.sampler, nullptr, dispatch);
		}

		if (pending.pipelineCache)
		{
			device.destroyPipelineCache(pending.pipelineCache, nullptr, dispatch);
		}

		if (pending.binarySemaphore)
		{
			device.destroySemaphore(pending.binarySemaphore, nullptr, dispatch);
		}

		if (pending.descriptorSetLayout)
		{
			device.destroyDescriptorSetLayout(pending.descriptorSetLayout, nullptr, dispatch);
		}

		if (pending.deviceMemory)
		{
			profile_device_memory_release(pending.deviceMemory);
			device.freeMemory(pending.deviceMemory, nullptr, dispatch);
		}
	}

	struct vulkan_device final
	{
		const backend_object * object = nullptr;
		vk::Instance instance;
		vk::PhysicalDevice phys;
		vk::Device device;

		vk::detail::DispatchLoaderDynamic dispatch;

		azo::vector<vk::Queue> graphicsQueues;
		std::uint32_t graphicsFamily = 0;
		azo::vector<vk::Queue> computeQueues;
		std::uint32_t computeFamily = 0;
		azo::vector<vk::Queue> copyQueues;
		std::uint32_t copyFamily = 0;

		bool graphicsFamilyBindsSparse = false;

		[[nodiscard]] const azo::vector<vk::Queue> & queues_for_type(queue_type type) const AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return computeQueues;
			case queue_type::eCopy:		return copyQueues;
			case queue_type::eGraphics: break;
			}

			return graphicsQueues;
		}

		[[nodiscard]] std::uint32_t family_for_type(queue_type type) const AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return computeFamily;
			case queue_type::eCopy:		return copyFamily;
			case queue_type::eGraphics: break;
			}

			return graphicsFamily;
		}

		VmaAllocator allocator	   = nullptr;
		validation_mode validation = validation_mode::eReleaseLight;
		bool debugUtils			   = false;
		bool debugNames			   = true;
		bool debugLabels		   = true;

		vulkan_instance * instanceWrapper = nullptr;

		std::uint32_t apiVersionMajor = 1;
		std::uint32_t apiVersionMinor = 3;
		bool coreVk13				  = true;

		bool dynamicRendering = true;

		bool unifiedImageLayouts = false;

		bool externalMemoryFd		= false;
		bool externalMemoryWin32	= false;
		bool externalSemaphoreFd	= false;
		bool externalSemaphoreWin32 = false;

		[[nodiscard]] bool shares_externally() const AZO_NOEXCEPT
		{
			return (externalMemoryFd || externalMemoryWin32) && (externalSemaphoreFd || externalSemaphoreWin32);
		}

		std::uint32_t deviceTag = 0;
		azo::vector<std::pair<sampler_ycbcr_conversion_desc, vk::SamplerYcbcrConversion>> ycbcrConversions;

		device_caps caps{};
		adapter_info adapter{};
		azo::string adapterName;
		azo::string driverInfo;
		azo::string driverVersionStr;

		std::unique_ptr<vulkan_instance> ownedInstance;

		vk::SurfaceKHR ownedSurface;

		slot_map<buffer_tag, buffer_slot> bufferSlots;

		slot_map<texture_tag, texture_slot> textureSlots;

		slot_map<texture_view_tag, texture_view_slot> textureViewSlots;

		slot_map<pipeline_layout_tag, pipeline_layout_slot> pipelineLayoutSlots;

		slot_map<graphics_pipeline_tag, graphics_pipeline_slot> graphicsPipelineSlots;

		azo::flat_hash_map<render_pass_key, vk::RenderPass, render_pass_key_hash> renderPasses;

		slot_map<timeline_tag, timeline_slot> timelineSlots;

		slot_map<query_pool_tag, query_pool_slot> queryPoolSlots;

		slot_map<sampler_tag, sampler_slot> samplerSlots;

		slot_map<compute_pipeline_tag, compute_pipeline_slot> computePipelineSlots;

		slot_map<pipeline_cache_tag, pipeline_cache_slot> pipelineCacheSlots;

		slot_map<binary_semaphore_tag, binary_semaphore_slot> binarySemaphoreSlots;

		slot_map<descriptor_set_layout_tag, descriptor_set_layout_slot> descriptorSetLayoutSlots;

		azo::vector<std::unique_ptr<vulkan_descriptor_arena>> descriptorArenas;

		slot_map<descriptor_set_tag, descriptor_set_slot> descriptorSetSlots;

		slot_map<heap_tag, heap_slot> heapSlots;

		azo::vector<std::unique_ptr<vulkan_swapchain>> swapchains;
		std::uint32_t nextSwapchainId = 0;

		azo::vector<std::unique_ptr<vulkan_queue>> queues;

		// Fixed at device creation. submit may hold entries while get_queue runs.
		azo::vector<std::unique_ptr<submit_timeline>> submitTimelines;

		azo::vector<std::unique_ptr<vulkan_command_pool>> commandPools;
		azo::vector<std::unique_ptr<vulkan_command_list>> commandLists;

		azo::array<azo::vector<pending_free>, ResourceTypeCount> garbage;
		std::atomic<std::uint64_t> pendingRetire{ 0 };

		vulkan_device()										 = default;
		vulkan_device(const vulkan_device &)				 = delete;
		vulkan_device & operator=(const vulkan_device &)	 = delete;
		vulkan_device(vulkan_device &&) AZO_NOEXCEPT			 = delete;
		vulkan_device & operator=(vulkan_device &&) AZO_NOEXCEPT = delete;

		void destroy_pending_garbage() const
		{
			for (const azo::vector<pending_free> & queue : garbage)
			{
				for (const pending_free & pending : queue)
				{
					free_pending(device, dispatch, allocator, pending);
				}
			}
		}

		void destroy_submit_timelines() const
		{
			for (const std::unique_ptr<submit_timeline> & tracked : submitTimelines)
			{
				if (tracked->semaphore)
				{
					device.destroySemaphore(tracked->semaphore, nullptr, dispatch);
				}
			}
		}

		// vkDestroyCommandPool also frees the buffers parked on the pool.
		// https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyCommandPool.html
		void destroy_command_pools() const
		{
			for (const std::unique_ptr<vulkan_command_pool> & cmdPool : commandPools)
			{
				for (const vk::Framebuffer framebuffer : cmdPool->framebuffers)
				{
					if (framebuffer)
					{
						device.destroyFramebuffer(framebuffer, nullptr, dispatch);
					}
				}

				for (const auto & [key, pass] : cmdPool->renderPasses)
				{
					if (pass)
					{
						device.destroyRenderPass(pass, nullptr, dispatch);
					}
				}

				if (cmdPool->pool)
				{
					device.destroyCommandPool(cmdPool->pool, nullptr, dispatch);
				}
			}
		}

		void destroy_swapchains() const
		{
			for (const std::unique_ptr<vulkan_swapchain> & sc : swapchains)
			{
				for (vk::Semaphore sem : sc->semaphores)
				{
					if (sem)
					{
						device.destroySemaphore(sem, nullptr, dispatch);
					}
				}

				destroy_swapchain(device, dispatch, allocator, sc->bundle);
			}
		}

		void destroy_owned_surface() const
		{
			if (ownedSurface)
			{
				instance.destroySurfaceKHR(ownedSurface, nullptr, dispatch);
			}
		}

		void destroy_texture_views()
		{
			textureViewSlots.for_each_live(
				[this](const texture_view_slot & slot)
				{
					if (slot.lifetime == slot_lifetime::eOwned && slot.view)
					{
						device.destroyImageView(slot.view, nullptr, dispatch);
					}
				});
		}

		void destroy_textures()
		{
			textureSlots.for_each_live(
				[this](const texture_slot & slot)
				{
					if (slot.lifetime != slot_lifetime::eOwned)
					{
						return;
					}

					if (slot.image != VK_NULL_HANDLE)
					{
						profile_vma_release(slot.allocation, GpuTexturePool);
						vmaDestroyImage(allocator, slot.image, slot.allocation);
					}
				});
		}

		void destroy_buffers()
		{
			bufferSlots.for_each_live(
				[this](const buffer_slot & slot)
				{
					if (slot.buffer != VK_NULL_HANDLE && slot.lifetime == slot_lifetime::eOwned)
					{
						profile_vma_release(slot.allocation, GpuBufferPool);
						vmaDestroyBuffer(allocator, slot.buffer, slot.allocation);
					}
				});
		}

		void destroy_graphics_pipelines()
		{
			graphicsPipelineSlots.for_each_live(
				[this](const graphics_pipeline_slot & slot)
				{
					if (slot.pipeline)
					{
						device.destroyPipeline(slot.pipeline, nullptr, dispatch);
					}
				});
		}

		void destroy_render_passes()
		{
			for (const auto & [key, pass] : renderPasses)
			{
				if (pass)
				{
					device.destroyRenderPass(pass, nullptr, dispatch);
				}
			}
		}

		void destroy_pipeline_layouts()
		{
			pipelineLayoutSlots.for_each_live(
				[this](const pipeline_layout_slot & slot)
				{
					if (slot.layout)
					{
						device.destroyPipelineLayout(slot.layout, nullptr, dispatch);
					}
				});
		}

		void destroy_timelines()
		{
			timelineSlots.for_each_live(
				[this](const timeline_slot & slot)
				{
					if (slot.semaphore && slot.lifetime == slot_lifetime::eOwned)
					{
						device.destroySemaphore(slot.semaphore, nullptr, dispatch);
					}
				});
		}

		void destroy_query_pools()
		{
			queryPoolSlots.for_each_live(
				[this](const query_pool_slot & slot)
				{
					if (slot.pool)
					{
						device.destroyQueryPool(slot.pool, nullptr, dispatch);
					}
				});
		}

		void destroy_samplers()
		{
			samplerSlots.for_each_live(
				[this](const sampler_slot & slot)
				{
					if (slot.sampler && slot.lifetime == slot_lifetime::eOwned)
					{
						device.destroySampler(slot.sampler, nullptr, dispatch);
					}
				});
		}

		void destroy_ycbcr_conversions()
		{
			for (const auto & [desc, conversion] : ycbcrConversions)
			{
				if (conversion)
				{
					device.destroySamplerYcbcrConversion(conversion, nullptr, dispatch);
				}
			}

			ycbcrConversions.clear();
		}

		void destroy_compute_pipelines()
		{
			computePipelineSlots.for_each_live(
				[this](const compute_pipeline_slot & slot)
				{
					if (slot.pipeline)
					{
						device.destroyPipeline(slot.pipeline, nullptr, dispatch);
					}
				});
		}

		void destroy_pipeline_caches()
		{
			pipelineCacheSlots.for_each_live(
				[this](const pipeline_cache_slot & slot)
				{
					if (slot.cache)
					{
						device.destroyPipelineCache(slot.cache, nullptr, dispatch);
					}
				});
		}

		void destroy_binary_semaphores()
		{
			binarySemaphoreSlots.for_each_live(
				[this](const binary_semaphore_slot & slot)
				{
					if (slot.semaphore && slot.lifetime == slot_lifetime::eOwned)
					{
						device.destroySemaphore(slot.semaphore, nullptr, dispatch);
					}
				});
		}

		void destroy_descriptor_arenas()
		{
			for (const std::unique_ptr<vulkan_descriptor_arena> & arena : descriptorArenas)
			{
				if (arena->pool)
				{
					device.destroyDescriptorPool(arena->pool, nullptr, dispatch);
				}
			}
		}

		void destroy_descriptor_set_layouts()
		{
			descriptorSetLayoutSlots.for_each_live(
				[this](const descriptor_set_layout_slot & slot)
				{
					if (slot.layout)
					{
						device.destroyDescriptorSetLayout(slot.layout, nullptr, dispatch);
					}
				});
		}

		void destroy_heaps()
		{
			heapSlots.for_each_live(
				[this](const heap_slot & slot)
				{
					if (slot.memory)
					{
						profile_device_memory_release(slot.memory);
						device.freeMemory(slot.memory, nullptr, dispatch);
					}
				});
		}

		void destroy_allocator() const
		{
			if (allocator != nullptr)
			{
				vmaDestroyAllocator(allocator);
			}
		}

		void destroy_logical_device() const
		{
			if (device)
			{
				device.destroy(nullptr, dispatch);
			}
		}

		// A single wait covers all submitted queue timelines.
		static constexpr std::uint64_t TeardownDrainNanoseconds = 2'000'000'000ULL;

		// Set after a full drain so the destructor does not repeat it.
		bool submitTimelinesDrained = false;

		[[nodiscard]] bool drain_submit_timelines()
		{
			if (submitTimelinesDrained)
			{
				return true;
			}

			azo::vector<vk::Semaphore> semaphores;
			azo::vector<std::uint64_t> values;
			if (!detail_rhi::try_reserve(semaphores, submitTimelines.size()) || !detail_rhi::try_reserve(values, submitTimelines.size()))
			{
				return false;
			}

			for (const std::unique_ptr<submit_timeline> & tracked : submitTimelines)
			{
				const std::uint64_t reached = tracked->submitted.load(std::memory_order_acquire);
				if (!tracked->semaphore || reached == 0)
				{
					continue;
				}

				if (!detail_rhi::try_push_back(semaphores, tracked->semaphore) || !detail_rhi::try_push_back(values, reached))
				{
					return false;
				}
			}

			if (semaphores.empty())
			{
				submitTimelinesDrained = true;
				return true;
			}

			// Wait only on submitted values. vkDeviceWaitIdle can hang on unsignaled queue waits.
			const vk::SemaphoreWaitInfo waitInfo({}, semaphores, values);
			submitTimelinesDrained = device.waitSemaphores(waitInfo, TeardownDrainNanoseconds, dispatch) == vk::Result::eSuccess;

			return submitTimelinesDrained;
		}

		void report_teardown_stall() const
		{
			report_instance_message(instanceWrapper,
				validation_message_severity::eError,
				"vulkan teardown",
				"device destroyed while submitted work was still executing and did not drain in time, so its objects were leaked rather than destroyed");
		}

		~vulkan_device()
		{
			// Destruction outside vulkan_destroy_device (partial construction included) also drains.
			if (device && !drain_submit_timelines())
			{
				// Undrained work may still use these objects so leak them.
				report_teardown_stall();
				return;
			}

			destroy_pending_garbage();
			destroy_command_pools();
			destroy_submit_timelines();
			destroy_swapchains();
			destroy_owned_surface();
			destroy_texture_views();
			destroy_textures();
			destroy_buffers();
			destroy_graphics_pipelines();
			destroy_render_passes();
			destroy_pipeline_layouts();
			destroy_timelines();
			destroy_query_pools();
			destroy_samplers();
			destroy_ycbcr_conversions();
			destroy_compute_pipelines();
			destroy_pipeline_caches();
			destroy_binary_semaphores();
			destroy_descriptor_arenas();
			destroy_descriptor_set_layouts();
			destroy_heaps();
			destroy_allocator();
			destroy_logical_device();
		}
	};

	constexpr std::uint32_t DeviceBinarySemaphoreBit = 0x80000000u;
	constexpr std::uint32_t SwapchainIdShift		 = 23u;
	constexpr std::uint32_t SwapchainSlotMask		 = (1u << SwapchainIdShift) - 1u;
	constexpr std::uint32_t SwapchainIdMask			 = 0x7Fu;

	struct vulkan_backend_owner final
	{
		std::optional<vk::detail::DynamicLoader> loader;

		vk::detail::DispatchLoaderDynamic dispatch;

		azo::vector<std::unique_ptr<vulkan_instance>> instances;
		azo::vector<std::unique_ptr<vulkan_device>> devices;
	};

	[[nodiscard]] constexpr std::uint32_t encode_wsi_semaphore(std::uint32_t swapchainId, std::uint32_t slot) AZO_NOEXCEPT
	{
		return ((swapchainId & SwapchainIdMask) << SwapchainIdShift) | (slot & SwapchainSlotMask);
	}

	[[nodiscard]] buffer_slot * resolve_buffer(vulkan_device * device, buffer_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] bool bound_buffer_range(VkDeviceSize bufferSize, std::uint64_t offset, std::uint64_t & size) AZO_NOEXCEPT;
	[[nodiscard]] vk::PipelineLayout resolve_pipeline_layout(vulkan_device * device, pipeline_layout_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Image resolve_texture(const vulkan_device * device, texture_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] const texture_view_slot * resolve_texture_view_slot(const vulkan_device * device, texture_view_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageView resolve_texture_view(const vulkan_device * device, texture_view_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Pipeline resolve_graphics_pipeline(vulkan_device * device, graphics_pipeline_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Semaphore resolve_timeline(vulkan_device * device, timeline_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Semaphore resolve_binary_semaphore(vulkan_device * device, binary_semaphore_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vulkan_backend_owner & backend_owner();
	[[nodiscard]] bool ensure_dispatcher_initialized(vulkan_backend_owner & owner);
	std::pair<std::uint32_t, std::uint32_t> resolve_api_version(api_version requested) AZO_NOEXCEPT;
	std::uint32_t pack_vk_api_version(std::uint32_t major, std::uint32_t minor) AZO_NOEXCEPT;
	VKAPI_ATTR VkBool32 VKAPI_CALL debug_messenger_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
		[[maybe_unused]] vk::DebugUtilsMessageTypeFlagsEXT types, const vk::DebugUtilsMessengerCallbackDataEXT * data, void * userData) AZO_NOEXCEPT;
	[[nodiscard]] std::unique_ptr<vulkan_instance> build_instance(const instance_desc & desc, rhi::error * error);
	[[nodiscard]] vulkan_instance * make_owned_instance(const instance_desc & desc, rhi::error * error);
	[[nodiscard]] vulkan_device * make_owned_device(vulkan_instance * instance, const device_desc & desc, rhi::error * error);
	void vulkan_destroy_device(void * impl) AZO_NOEXCEPT;
	void vulkan_destroy_instance(void * impl) AZO_NOEXCEPT;
	bool succeed(rhi::error * error) AZO_NOEXCEPT;
	bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT;
	AZO_RHI_API bool fail_native(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT;
	AZO_RHI_API bool fail_allocation(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT;

	[[nodiscard]] inline bool list_takes(const vulkan_command_list * list, const record_scope scope, rhi::error * error) AZO_NOEXCEPT
	{
		const char * refusal = record_refusal_for(list->lifecycle, list->rendering, scope);

		return refusal == nullptr || fail(error, error_code::eInvalidState, refusal);
	}

	graphics_api_id vulkan_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	std::string_view vulkan_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	const device_caps & vulkan_device_caps(void * impl) AZO_NOEXCEPT;
	const adapter_info & vulkan_device_adapter_info(void * impl) AZO_NOEXCEPT;
	validation_message_counts vulkan_device_validation_message_counts(void * impl) AZO_NOEXCEPT;
	format_support vulkan_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT;
	bool vulkan_get_texture_info(void * impl, texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_buffer_info(void * impl, buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT;
	void name_vulkan_object(const vulkan_device * device, vk::ObjectType type, std::uint64_t handle, c_string name) AZO_NOEXCEPT;
	AZO_RHI_API buffer_handle vulkan_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	mapped_memory vulkan_map(void * impl, buffer_handle handle, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_unmap(void * impl, buffer_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_flush_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_invalidate_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	texture_handle vulkan_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool find_memory_type_for_heap(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, heap_type type,
		std::uint32_t & outIndex, bool & outHostVisible, bool & outCoherent) AZO_NOEXCEPT;
	[[nodiscard]] heap_slot * resolve_heap(vulkan_device * device, heap_handle handle) AZO_NOEXCEPT;
	AZO_RHI_API heap_handle vulkan_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle vulkan_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle vulkan_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	texture_view_handle vulkan_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	pipeline_layout_handle vulkan_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] vk::RenderPass get_or_create_render_pass(vulkan_device * device,
		azo::flat_hash_map<render_pass_key, vk::RenderPass, render_pass_key_hash> & cache, const render_pass_key & key, vk::Result & outResult);
	[[nodiscard]] render_pass_key make_pipeline_render_pass_key(const graphics_pipeline_desc & desc) AZO_NOEXCEPT;
	[[nodiscard]] vk::PipelineCache resolve_pipeline_cache(vulkan_device * device, pipeline_cache_handle handle) AZO_NOEXCEPT;
	graphics_pipeline_handle vulkan_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle vulkan_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] vk::QueryType map_query_type(query_type type) AZO_NOEXCEPT;
	[[nodiscard]] vk::QueryPipelineStatisticFlags map_pipeline_statistics(flags<pipeline_statistic> stats) AZO_NOEXCEPT;
	query_pool_handle vulkan_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] query_pool_slot * resolve_query_pool(vulkan_device * device, query_pool_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Filter map_filter(filter filter) AZO_NOEXCEPT;
	[[nodiscard]] vk::SamplerMipmapMode map_mipmap_mode(mipmap_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] vk::SamplerAddressMode map_address_mode(address_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] vk::BorderColor map_border_color(border_color color) AZO_NOEXCEPT;
	sampler_handle vulkan_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	compute_pipeline_handle vulkan_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] vk::Pipeline resolve_compute_pipeline(const vulkan_device * device, compute_pipeline_handle handle) AZO_NOEXCEPT;
	pipeline_cache_handle vulkan_create_pipeline_cache(void * impl, const pipeline_cache_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_pipeline_cache_data(void * impl, pipeline_cache_handle cache, pipeline_cache_data * out, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle vulkan_create_binary_semaphore(void * impl, const binary_semaphore_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_set_residency_priority(void * impl, std::span<const residency_priority_desc> priorities, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_command_pool_allocate(void * impl, [[maybe_unused]] c_string debugName, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool recording_thread_mismatch(const vulkan_command_list * list) AZO_NOEXCEPT;
	bool vulkan_command_list_begin(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_command_list_end(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_reset_query_pool(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_begin_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_end_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] std::array<float, 4> unpack_label_color(std::uint32_t color) AZO_NOEXCEPT;
	bool vulkan_cmd_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_begin_native_mutation(void * impl, graphics_api_id api, const native_mutation_desc & /*unused*/, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_end_native_mutation(void * impl, const native_mutation_desc & /*unused*/, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_queue_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_queue_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_begin_render_pass_scope(vulkan_command_list * list, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_push_constants(void * impl, pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
		const void * data, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_draw_indexed_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageSubresourceLayers map_subresource_layers(const texture_subresource & sub) AZO_NOEXCEPT;
	bool vulkan_cmd_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool format_supports_blit(const vulkan_device * device, vk::Format format, bool asSource, bool linearFilter) AZO_NOEXCEPT;
	bool vulkan_cmd_blit(
		void * impl, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] vk::BufferUsageFlags map_buffer_usage(flags<buffer_usage> usage) AZO_NOEXCEPT;

	[[nodiscard]] bool vulkan_refuse_ray_tracing_usage(flags<buffer_usage> usage, bool supportsRayTracing, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] VmaMemoryUsage map_memory_usage(memory_usage memory, VmaAllocationCreateFlags & outFlags) AZO_NOEXCEPT;
	[[nodiscard]] VmaMemoryUsage map_buffer_memory_usage(memory_usage memory, VmaAllocationCreateFlags & outFlags) AZO_NOEXCEPT;
	[[nodiscard]] vk::Format map_format(rhi::format format) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageUsageFlags map_texture_usage(flags<texture_usage> usage) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageType map_image_type(texture_type type) AZO_NOEXCEPT;
	[[nodiscard]] vk::SampleCountFlagBits map_sample_count(sample_count samples) AZO_NOEXCEPT;
	[[nodiscard]] vk::PresentModeKHR map_present_mode(present_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] present_mode map_vk_present_mode(vk::PresentModeKHR mode) AZO_NOEXCEPT;
	[[nodiscard]] rhi::format map_vk_format(vk::Format format) AZO_NOEXCEPT;
	[[nodiscard]] bool adapter_supports_feature(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, device_feature feature) AZO_NOEXCEPT;
	[[nodiscard]] const char * vulkan_adapter_refusal(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT;

	struct portability_subset_features final
	{
		VkStructureType sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR;
		void * pNext		  = nullptr;
		VkBool32 constantAlphaColorBlendFactors{};
		VkBool32 events{};
		VkBool32 imageViewFormatReinterpretation{};
		VkBool32 imageViewFormatSwizzle{};
		VkBool32 imageView2DOn3DImage{};
		VkBool32 multisampleArrayImage{};
		VkBool32 mutableComparisonSamplers{};
		VkBool32 pointPolygons{};
		VkBool32 samplerMipLodBias{};
		VkBool32 separateStencilMaskRef{};
		VkBool32 shaderSampleRateInterpolationFunctions{};
		VkBool32 tessellationIsolines{};
		VkBool32 tessellationPointMode{};
		VkBool32 triangleFans{};
		VkBool32 vertexAttributeAccessBeyondStride{};
	};

	[[nodiscard]] bool query_portability_subset_features(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, portability_subset_features & out) AZO_NOEXCEPT;

	[[nodiscard]] bool adapter_supports_view_swizzle(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT;
	[[nodiscard]] bool adapter_supports_sampler_lod_bias(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT;
	[[nodiscard]] bool adapter_supports_multi_planar_formats(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT;

	[[nodiscard]] vk::SamplerYcbcrConversion acquire_ycbcr_conversion(
		vulkan_device * device, const sampler_ycbcr_conversion_desc & desc, vk::Result & outResult) AZO_NOEXCEPT;
	[[nodiscard]] vk::ComponentMapping map_component_mapping(component_mapping mapping) AZO_NOEXCEPT;
	[[nodiscard]] bool adapter_supports_all_features(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, std::span<const device_feature> features) AZO_NOEXCEPT;
	void enable_feature_bit(vk::PhysicalDeviceFeatures & features, vk::PhysicalDeviceVulkan11Features & features11, device_feature feature) AZO_NOEXCEPT;
	[[nodiscard]] const char * required_feature_message(device_feature feature) AZO_NOEXCEPT;
	[[nodiscard]] vk::ShaderStageFlags map_shader_stages(flags<shader_stage> stages) AZO_NOEXCEPT;
	[[nodiscard]] vk::ShaderStageFlagBits map_shader_stage_bit(shader_stage stage) AZO_NOEXCEPT;
	[[nodiscard]] vk::PrimitiveTopology map_topology(primitive_topology topology) AZO_NOEXCEPT;
	[[nodiscard]] vk::PolygonMode map_fill_mode(fill_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] vk::CullModeFlags map_cull_mode(cull_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] vk::FrontFace map_front_face(front_face face) AZO_NOEXCEPT;
	[[nodiscard]] vk::CompareOp map_compare_op(compare_op op) AZO_NOEXCEPT;
	[[nodiscard]] vk::StencilOp map_stencil_op(stencil_op op) AZO_NOEXCEPT;
	[[nodiscard]] vk::StencilOpState map_stencil_face(const stencil_face_desc & face) AZO_NOEXCEPT;
	[[nodiscard]] vk::BlendFactor map_blend_factor(blend_factor factor) AZO_NOEXCEPT;
	[[nodiscard]] vk::BlendOp map_blend_op(blend_op op) AZO_NOEXCEPT;
	[[nodiscard]] vk::ColorComponentFlags map_color_write_mask(flags<color_write> mask) AZO_NOEXCEPT;
	[[nodiscard]] azo::vector<vk::DynamicState> map_dynamic_states(flags<dynamic_state> states);
	[[nodiscard]] bool has_stencil_aspect(rhi::format format) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageViewType map_image_view_type(texture_view_type type) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageAspectFlags map_aspect(flags<texture_aspect> aspects) AZO_NOEXCEPT;
	[[nodiscard]] vk::AttachmentLoadOp map_load_op(load_op op) AZO_NOEXCEPT;
	[[nodiscard]] vk::AttachmentStoreOp map_store_op(store_op op) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageSubresourceRange map_subresource_range(const texture_subresource_range & range) AZO_NOEXCEPT;
	[[nodiscard]] vk::ImageAspectFlags aspect_for_view_format(vk::Format format) AZO_NOEXCEPT;
	[[nodiscard]] adapter_type map_adapter_type(vk::PhysicalDeviceType type) AZO_NOEXCEPT;
	[[nodiscard]] driver_id map_driver_id(vk::DriverId id) AZO_NOEXCEPT;
	void fill_adapter_identity(adapter_info & adapter, const vk::PhysicalDeviceIDProperties & id) AZO_NOEXCEPT;
	[[nodiscard]] vk::DescriptorType map_descriptor_type(descriptor_type type) AZO_NOEXCEPT;
	[[nodiscard]] vk::DescriptorSetLayout resolve_descriptor_set_layout(const vulkan_device * device, descriptor_set_layout_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::Sampler resolve_sampler(const vulkan_device * device, sampler_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] vk::DescriptorSet resolve_descriptor_set(const vulkan_device * device, descriptor_set_handle handle) AZO_NOEXCEPT;
	descriptor_set_layout_handle vulkan_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	descriptor_set_handle vulkan_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_arena_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;
	bool vulkan_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_cmd_bind_descriptor_set(void * impl, pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT;
	bool retire_native(vulkan_device * device, resource_type type, const destroy_desc & desc, const pending_free & pending, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_collect_garbage_timeline(void * impl, resource_type type, timeline_handle timeline, std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_destroy(void * impl, resource_type type, raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	graphics_api_id vulkan_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	bool vulkan_enumerate_adapters(void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_query_external_handle_support(
		void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] external_handle_support vulkan_external_support_of(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch,
		const external_handle_support_desc & desc, vk::BufferUsageFlags bufferUsage) AZO_NOEXCEPT;
	[[nodiscard]] bool vulkan_refuse_unexportable(const vulkan_device * device, flags<external_handle_type> declared, external_object_kind kind,
		rhi::format format, vk::BufferUsageFlags bufferUsage, const char * what, rhi::error * error) AZO_NOEXCEPT;

	inline constexpr vk::BufferUsageFlags ExternalQueryBufferUsage = vk::BufferUsageFlagBits::eTransferSrc | vk::BufferUsageFlagBits::eTransferDst;

	[[nodiscard]] std::optional<vk::ExternalMemoryHandleTypeFlagBits> map_memory_handle_type(external_handle_type type) AZO_NOEXCEPT;
	[[nodiscard]] std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> map_semaphore_handle_type(external_handle_type type) AZO_NOEXCEPT;
	[[nodiscard]] vk::ExternalMemoryHandleTypeFlags map_memory_handle_types(flags<external_handle_type> types) AZO_NOEXCEPT;
	[[nodiscard]] vk::ExternalSemaphoreHandleTypeFlags map_semaphore_handle_types(flags<external_handle_type> types) AZO_NOEXCEPT;

	bool vulkan_export_buffer(void * impl, buffer_handle buffer, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_export_heap(void * impl, heap_handle heap, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_export_texture(void * impl, texture_handle texture, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_export_timeline(void * impl, timeline_handle timeline, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_export_binary_semaphore(
		void * impl, binary_semaphore_handle semaphore, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle vulkan_import_buffer(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	heap_handle vulkan_import_heap(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle vulkan_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle vulkan_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle vulkan_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_close_exported_handle(void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT;
	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT;

	buffer_handle vulkan_adopt_buffer(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle vulkan_adopt_texture(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_buffer(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_texture(void * impl, graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	texture_view_handle vulkan_adopt_texture_view(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	sampler_handle vulkan_adopt_sampler(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_texture_view(void * impl, graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_sampler(void * impl, graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle vulkan_adopt_timeline(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle vulkan_adopt_binary_semaphore(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_timeline(void * impl, graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_get_native_binary_semaphore(
		void * impl, graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	const adoption_api & adoption_block() AZO_NOEXCEPT;

	[[nodiscard]] bool vulkan_image_create_info(const texture_desc & desc, vk::ImageCreateInfo & out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] texture_handle vulkan_finish_texture(
		vulkan_device * device, const texture_desc & desc, VkImage image, VmaAllocation allocation, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_create_instance(const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT;
	void * vulkan_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT;
	queue_type vulkan_queue_type(void * impl) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] std::uint32_t acquire_submit_timeline(vulkan_device * device, queue_type type, std::uint32_t index) AZO_NOEXCEPT;
	[[nodiscard]] bool build_submit_timelines(vulkan_device * device, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool caller_signal_reached(vulkan_device * device, std::span<const timeline_point> callerSignals) AZO_NOEXCEPT;
	[[nodiscard]] bool submission_still_running(
		vulkan_device * device, std::uint32_t submitTimeline, std::uint64_t submitValue, std::span<const timeline_point> callerSignals) AZO_NOEXCEPT;
	[[nodiscard]] bool list_still_running(const vulkan_command_list * list) AZO_NOEXCEPT;
	void sweep_retired_command_buffers(vulkan_command_pool * pool) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_wait(
		void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	AZO_RHI_API bool vulkan_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT;
	std::uint32_t queue_family_for_type(const vulkan_device * device, queue_type type) AZO_NOEXCEPT;
	[[nodiscard]] bool rebuild_swapchain_semaphores(vulkan_swapchain * swapchain);
	[[nodiscard]] bool register_swapchain_back_buffers(vulkan_swapchain * swapchain);
	void * vulkan_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT;
	bool vulkan_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] swapchain_status map_swapchain_status(vk::Result result) AZO_NOEXCEPT;
	AZO_RHI_API acquire_result vulkan_acquire(void * impl, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	AZO_RHI_API present_result vulkan_present(
		void * impl, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, void * queueImpl, rhi::error * error) AZO_NOEXCEPT;
	rhi::format vulkan_swapchain_format(void * impl) AZO_NOEXCEPT;
	present_mode vulkan_swapchain_get_present_mode(void * impl) AZO_NOEXCEPT;
	bool vulkan_swapchain_supports_readback(void * impl) AZO_NOEXCEPT;
	std::uint32_t vulkan_swapchain_image_count(void * impl) AZO_NOEXCEPT;
	std::uint32_t vulkan_swapchain_width(void * impl) AZO_NOEXCEPT;
	std::uint32_t vulkan_swapchain_height(void * impl) AZO_NOEXCEPT;
	texture_handle vulkan_swapchain_back_buffer(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	texture_view_handle vulkan_swapchain_back_buffer_view(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	binary_semaphore_handle vulkan_swapchain_present_semaphore(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	const core_device_api & core_device_block() AZO_NOEXCEPT;
	const present_api & present_block() AZO_NOEXCEPT;
	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT;
	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT;
	const query_api & query_block() AZO_NOEXCEPT;
	const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT;
	const residency_api & residency_block() AZO_NOEXCEPT;
	const instance_api & instance_block() AZO_NOEXCEPT;
	const external_capability_api & external_capability_block() AZO_NOEXCEPT;
	const swapchain_api & swapchain_block() AZO_NOEXCEPT;
	const queue_api & queue_block() AZO_NOEXCEPT;
	const sparse_api & sparse_block() AZO_NOEXCEPT;
	const command_pool_api & command_pool_block() AZO_NOEXCEPT;
	const render_command_api & render_command_block() AZO_NOEXCEPT;
	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT;
	const query_command_api & query_command_block() AZO_NOEXCEPT;
	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT;
	const indirect_api & indirect_block() AZO_NOEXCEPT;
	const indirect_count_api & indirect_count_block() AZO_NOEXCEPT;
	const native_escape_api & native_escape_block() AZO_NOEXCEPT;

	template <typename... Args>
	[[nodiscard]] rhi::error * last_error(Args &&... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 0);
		auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

		return std::get<sizeof...(Args) - 1>(tuple);
	}

	template <typename T>
	[[nodiscard]] bool store(T * out, T value, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "backend output pointer is null");
		}

		*out = std::move(value);

		return succeed(error);
	}

	template <typename T>
	[[nodiscard]] T return_value(T value, rhi::error * error) AZO_NOEXCEPT
	{
		succeed(error);

		return value;
	}

	template <typename T>
	[[nodiscard]] T fail_value(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
	{
		fail(error, code, message);

		return {};
	}

	template <typename T>
	[[nodiscard]] T fail_native_value(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT
	{
		fail_native(error, message, result);

		return {};
	}

	template <typename T>
	[[nodiscard]] T fail_allocation_value(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT
	{
		fail_allocation(error, message, result);

		return {};
	}

	template <typename T, typename... Args>
	T vulkan_unimplemented_value([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		return fail_value<T>(last_error(args...), error_code::eUnsupportedFeature, "Vulkan RHI backend: operation not implemented yet");
	}

	template <typename... Args>
	bool vulkan_unimplemented([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 0);
		auto tuple = std::forward_as_tuple(args...);
		if constexpr (sizeof...(Args) > 1)
		{
			auto && value = std::get<sizeof...(Args) - 2>(tuple);
			using Value	  = std::remove_reference_t<decltype(value)>; // NOLINT(readability-identifier-naming): value names the argument.
			if constexpr (std::is_pointer_v<Value> && !std::is_void_v<std::remove_pointer_t<Value>> && !std::is_const_v<std::remove_pointer_t<Value>>)
			{
				if (value != nullptr)
				{
					*value = {};
				}
			}
		}

		return fail(last_error(args...), error_code::eUnsupportedFeature, "Vulkan RHI backend: operation not implemented yet");
	}

} // namespace azo::rhi::vulkan

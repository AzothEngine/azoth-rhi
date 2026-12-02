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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/blocks/command_list.hpp"
#include "azoth/rhi/backend/blocks/command_pool.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/instance.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/blocks/swapchain.hpp"

#include "__backends/vulkan/internal.hpp"

namespace azo::rhi::vulkan
{
	const core_device_api & core_device_block() AZO_NOEXCEPT
	{
		static const core_device_api block
		{
			.getGraphicsApiId			= &vulkan_device_api_id,
			.getGraphicsApiName			= &vulkan_device_api_name,
			.createBuffer				= &vulkan_create_buffer,
			.createTexture				= &vulkan_create_texture,
			.createTextureView			= &vulkan_create_texture_view,
			.createSampler				= &vulkan_create_sampler,
			.createDescriptorSetLayout	= &vulkan_create_descriptor_set_layout,
			.createPipelineLayout		= &vulkan_create_pipeline_layout,
			.createGraphicsPipeline		= &vulkan_create_graphics_pipeline,
			.createComputePipeline		= &vulkan_create_compute_pipeline,
			.createTimeline				= &vulkan_create_timeline,
			.createBinarySemaphore		= &vulkan_create_binary_semaphore,
			.createDescriptorArena		= &vulkan_create_descriptor_arena,
			.createCommandPool			= &vulkan_create_command_pool,
			.getQueue					= &vulkan_get_queue,
			.map						= &vulkan_map,
			.unmap						= &vulkan_unmap,
			.flushMappedRange			= &vulkan_flush_mapped_range,
			.invalidateMappedRange		= &vulkan_invalidate_mapped_range,
			.updateDescriptorsBuffer	= &vulkan_update_descriptors_buffer,
			.updateDescriptorsTexture	= &vulkan_update_descriptors_texture,
			.updateDescriptorsSampler	= &vulkan_update_descriptors_sampler,
			.getCaps					= &vulkan_device_caps,
			.getFormatSupport			= &vulkan_device_format_support,
			.getAdapterInfo				= &vulkan_device_adapter_info,
			.getValidationMessageCounts = &vulkan_device_validation_message_counts,
			.destroy					= &vulkan_destroy,
			.collectGarbage				= &vulkan_collect_garbage,
			.collectGarbageTimeline		= &vulkan_collect_garbage_timeline,
			.destroyDevice				= &vulkan_destroy_device,
		};

		return block;
	}

	const present_api & present_block() AZO_NOEXCEPT
	{
		static const present_api block
		{
			.createSwapchain = &vulkan_create_swapchain,
		};

		return block;
	}

	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT
	{
		static const placed_memory_api block
		{
			.createHeap			  = &vulkan_create_heap,
			.createPlacedBuffer	  = &vulkan_create_placed_buffer,
			.createPlacedTexture  = &vulkan_create_placed_texture,
			.getTextureMemoryInfo = &vulkan_get_texture_memory_info,
			.getBufferMemoryInfo  = &vulkan_get_buffer_memory_info,
		};

		return block;
	}

	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT
	{
		static const resource_introspection_api block
		{
			.getTextureInfo = &vulkan_get_texture_info,
			.getBufferInfo	= &vulkan_get_buffer_info,
		};

		return block;
	}

	const query_api & query_block() AZO_NOEXCEPT
	{
		static const query_api block
		{
			.createQueryPool	= &vulkan_create_query_pool,
			.calibrateTimestamp = &vulkan_calibrate_timestamp,
		};

		return block;
	}

	const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT
	{
		static const pipeline_cache_api block
		{
			.createPipelineCache  = &vulkan_create_pipeline_cache,
			.getPipelineCacheData = &vulkan_get_pipeline_cache_data,
		};

		return block;
	}

	const residency_api & residency_block() AZO_NOEXCEPT
	{
		static const residency_api block
		{
			.queryMemoryBudget	  = &vulkan_query_memory_budget,
			.setResidencyPriority = &vulkan_set_residency_priority,
		};

		return block;
	}

	const instance_api & instance_block() AZO_NOEXCEPT
	{
		static const instance_api block
		{
			.getGraphicsApiId  = &vulkan_instance_api_id,
			.enumerateAdapters = &vulkan_enumerate_adapters,
			.createDevice	   = &vulkan_instance_create_device,
			.destroyInstance   = &vulkan_destroy_instance,
		};

		return block;
	}

	const external_capability_api & external_capability_block() AZO_NOEXCEPT
	{
		static const external_capability_api block
		{
			.queryExternalHandleSupport = &vulkan_query_external_handle_support,
		};

		return block;
	}

	const swapchain_api & swapchain_block() AZO_NOEXCEPT
	{
		static const swapchain_api block
		{
			.acquireNextImage			 = &vulkan_acquire,
			.present					 = &vulkan_present,
			.getBackBuffer				 = &vulkan_swapchain_back_buffer,
			.getBackBufferView			 = &vulkan_swapchain_back_buffer_view,
			.getPerImagePresentSemaphore = &vulkan_swapchain_present_semaphore,
			.getFormat					 = &vulkan_swapchain_format,
			.getPresentMode				 = &vulkan_swapchain_get_present_mode,
			.getImageCount				 = &vulkan_swapchain_image_count,
			.getWidth					 = &vulkan_swapchain_width,
			.getHeight					 = &vulkan_swapchain_height,
			.resize						 = &vulkan_swapchain_resize,
			.setPresentMode				 = &vulkan_swapchain_set_present_mode,
			.supportsReadback			 = &vulkan_swapchain_supports_readback,
		};

		return block;
	}

	const queue_api & queue_block() AZO_NOEXCEPT
	{
		static const queue_api block
		{
			.getType		   = &vulkan_queue_type,
			.submit			   = &vulkan_queue_submit,
			.waitIdle		   = &vulkan_queue_wait_idle,
			.getCompletedValue = &vulkan_queue_get_completed_value,
			.wait			   = &vulkan_queue_wait,
			.signal			   = &vulkan_queue_signal,
			.beginDebugLabel   = &vulkan_queue_begin_debug_label,
			.endDebugLabel	   = &vulkan_queue_end_debug_label,
		};

		return block;
	}

	const sparse_api & sparse_block() AZO_NOEXCEPT
	{
		static const sparse_api block
		{
			.bindSparse = &vulkan_queue_bind_sparse,
		};

		return block;
	}

	const command_pool_api & command_pool_block() AZO_NOEXCEPT
	{
		static const command_pool_api block
		{
			.allocate = &vulkan_command_pool_allocate,
			.reset	  = &vulkan_command_pool_reset,
		};

		return block;
	}

	const render_command_api & render_command_block() AZO_NOEXCEPT
	{
		static const render_command_api block
		{
			.begin				 = &vulkan_command_list_begin,
			.end				 = &vulkan_command_list_end,
			.barriers			 = &vulkan_cmd_barriers,
			.beginRendering		 = &vulkan_cmd_begin_rendering,
			.endRendering		 = &vulkan_cmd_end_rendering,
			.setGraphicsPipeline = &vulkan_cmd_set_graphics_pipeline,
			.setComputePipeline	 = &vulkan_cmd_set_compute_pipeline,
			.bindDescriptorSet	 = &vulkan_cmd_bind_descriptor_set,
			.pushConstants		 = &vulkan_cmd_push_constants,
			.setViewport		 = &vulkan_cmd_set_viewport,
			.setScissor			 = &vulkan_cmd_set_scissor,
			.setBlendConstants	 = &vulkan_cmd_set_blend_constants,
			.setStencilReference = &vulkan_cmd_set_stencil_reference,
			.setDepthBias		 = &vulkan_cmd_set_depth_bias,
			.setVertexBuffer	 = &vulkan_cmd_set_vertex_buffer,
			.setIndexBuffer		 = &vulkan_cmd_set_index_buffer,
			.draw				 = &vulkan_cmd_draw,
			.drawIndexed		 = &vulkan_cmd_draw_indexed,
			.dispatch			 = &vulkan_cmd_dispatch,
			.copyBuffer			 = &vulkan_cmd_copy_buffer,
			.copyBufferToTexture = &vulkan_cmd_copy_buffer_to_texture,
			.copyTextureToBuffer = &vulkan_cmd_copy_texture_to_buffer,
			.copyTexture		 = &vulkan_cmd_copy_texture,
			.clearBuffer		 = &vulkan_cmd_clear_buffer,
			.clearTexture		 = &vulkan_cmd_clear_texture,
			.resolveTexture		 = &vulkan_cmd_resolve_texture,
			.blit				 = &vulkan_cmd_blit,
			.generateMips		 = &vulkan_cmd_generate_mips,
			.beginDebugLabel	 = &vulkan_cmd_begin_debug_label,
			.endDebugLabel		 = &vulkan_cmd_end_debug_label,
		};

		return block;
	}

	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT
	{
		static const aliasing_command_api block
		{
			.aliasBarriers = &vulkan_cmd_alias_barriers,
		};

		return block;
	}

	const query_command_api & query_command_block() AZO_NOEXCEPT
	{
		static const query_command_api block
		{
			.resetQueryPool	  = &vulkan_cmd_reset_query_pool,
			.writeTimestamp	  = &vulkan_cmd_write_timestamp,
			.beginQuery		  = &vulkan_cmd_begin_query,
			.endQuery		  = &vulkan_cmd_end_query,
			.resolveQueryData = &vulkan_cmd_resolve_query_data,
		};

		return block;
	}

	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT
	{
		static const pass_timestamp_api block
		{
			.setPassTimestamps = &vulkan_cmd_set_pass_timestamps,
		};

		return block;
	}

	const indirect_api & indirect_block() AZO_NOEXCEPT
	{
		static const indirect_api block
		{
			.drawIndirect		 = &vulkan_cmd_draw_indirect,
			.drawIndexedIndirect = &vulkan_cmd_draw_indexed_indirect,
			.dispatchIndirect	 = &vulkan_cmd_dispatch_indirect,
		};

		return block;
	}

	const indirect_count_api & indirect_count_block() AZO_NOEXCEPT
	{
		static const indirect_count_api block
		{
			.drawIndirectCount		  = &vulkan_cmd_draw_indirect_count,
			.drawIndexedIndirectCount = &vulkan_cmd_draw_indexed_indirect_count,
		};

		return block;
	}

	const native_escape_api & native_escape_block() AZO_NOEXCEPT
	{
		static const native_escape_api block
		{
			.beginNativeMutation = &vulkan_cmd_begin_native_mutation,
			.endNativeMutation	 = &vulkan_cmd_end_native_mutation,
		};

		return block;
	}

} // namespace azo::rhi::vulkan

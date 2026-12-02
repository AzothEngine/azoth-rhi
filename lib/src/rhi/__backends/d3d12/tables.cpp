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

#ifdef _WIN32

	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	const core_device_api & core_device_block() AZO_NOEXCEPT
	{
		static const core_device_api block
		{
			.getGraphicsApiId			= &d3d12_device_api_id,
			.getGraphicsApiName			= &d3d12_device_api_name,
			.createBuffer				= &d3d12_create_buffer,
			.createTexture				= &d3d12_create_texture,
			.createTextureView			= &d3d12_create_texture_view,
			.createSampler				= &d3d12_create_sampler,
			.createDescriptorSetLayout	= &d3d12_create_descriptor_set_layout,
			.createPipelineLayout		= &d3d12_create_pipeline_layout,
			.createGraphicsPipeline		= &d3d12_create_graphics_pipeline,
			.createComputePipeline		= &d3d12_create_compute_pipeline,
			.createTimeline				= &d3d12_create_timeline,
			.createBinarySemaphore		= &d3d12_create_binary_semaphore,
			.createDescriptorArena		= &d3d12_create_descriptor_arena,
			.createCommandPool			= &d3d12_create_command_pool,
			.getQueue					= &d3d12_get_queue,
			.map						= &d3d12_map,
			.unmap						= &d3d12_unmap,
			.flushMappedRange			= &d3d12_flush_mapped_range,
			.invalidateMappedRange		= &d3d12_invalidate_mapped_range,
			.updateDescriptorsBuffer	= &d3d12_update_descriptors_buffer,
			.updateDescriptorsTexture	= &d3d12_update_descriptors_texture,
			.updateDescriptorsSampler	= &d3d12_update_descriptors_sampler,
			.getCaps					= &d3d12_device_caps,
			.getFormatSupport			= &d3d12_device_format_support,
			.getAdapterInfo				= &d3d12_device_adapter_info,
			.getValidationMessageCounts = &d3d12_device_validation_message_counts,
			.destroy					= &d3d12_destroy,
			.collectGarbage				= &d3d12_collect_garbage,
			.collectGarbageTimeline		= &d3d12_collect_garbage_timeline,
			.destroyDevice				= &d3d12_destroy_device,
		};

		return block;
	}

	const present_api & present_block() AZO_NOEXCEPT
	{
		static const present_api block
		{
			.createSwapchain = &d3d12_create_swapchain,
		};

		return block;
	}

	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT
	{
		static const placed_memory_api block
		{
			.createHeap			  = &d3d12_create_heap,
			.createPlacedBuffer	  = &d3d12_create_placed_buffer,
			.createPlacedTexture  = &d3d12_create_placed_texture,
			.getTextureMemoryInfo = &d3d12_get_texture_memory_info,
			.getBufferMemoryInfo  = &d3d12_get_buffer_memory_info,
		};

		return block;
	}

	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT
	{
		static const resource_introspection_api block
		{
			.getTextureInfo = &d3d12_get_texture_info,
			.getBufferInfo	= &d3d12_get_buffer_info,
		};

		return block;
	}

	const query_api & query_block() AZO_NOEXCEPT
	{
		static const query_api block
		{
			.createQueryPool	= &d3d12_create_query_pool,
			.calibrateTimestamp = &d3d12_calibrate_timestamp,
		};

		return block;
	}

	const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT
	{
		static const pipeline_cache_api block
		{
			.createPipelineCache  = &d3d12_create_pipeline_cache,
			.getPipelineCacheData = &d3d12_get_pipeline_cache_data,
		};

		return block;
	}

	const residency_api & residency_block() AZO_NOEXCEPT
	{
		static const residency_api block
		{
			.queryMemoryBudget	  = &d3d12_query_memory_budget,
			.setResidencyPriority = &d3d12_set_residency_priority,
		};

		return block;
	}

	const adoption_api & adoption_block() AZO_NOEXCEPT
	{
		static const adoption_api block
		{
			.adoptBuffer			  = &d3d12_adopt_buffer,
			.adoptTexture			  = &d3d12_adopt_texture,
			.getNativeBuffer		  = &d3d12_get_native_buffer,
			.getNativeTexture		  = &d3d12_get_native_texture,
			.adoptTextureView		  = &d3d12_adopt_texture_view,
			.adoptSampler			  = &d3d12_adopt_sampler,
			.getNativeTextureView	  = &d3d12_get_native_texture_view,
			.getNativeSampler		  = &d3d12_get_native_sampler,
			.adoptTimeline			  = &d3d12_adopt_timeline,
			.adoptBinarySemaphore	  = &d3d12_adopt_binary_semaphore,
			.getNativeTimeline		  = &d3d12_get_native_timeline,
			.getNativeBinarySemaphore = &d3d12_get_native_binary_semaphore,
		};

		return block;
	}

	const instance_api & instance_block() AZO_NOEXCEPT
	{
		static const instance_api block
		{
			.getGraphicsApiId  = &d3d12_instance_api_id,
			.enumerateAdapters = &d3d12_enumerate_adapters,
			.createDevice	   = &d3d12_instance_create_device,
			.destroyInstance   = &d3d12_destroy_instance,
		};

		return block;
	}

	const external_capability_api & external_capability_block() AZO_NOEXCEPT
	{
		static const external_capability_api block
		{
			.queryExternalHandleSupport = &d3d12_query_external_handle_support,
		};

		return block;
	}

	const queue_api & queue_block() AZO_NOEXCEPT
	{
		static const queue_api block
		{
			.getType		   = &d3d12_queue_type,
			.submit			   = &d3d12_queue_submit,
			.waitIdle		   = &d3d12_queue_wait_idle,
			.getCompletedValue = &d3d12_queue_get_completed_value,
			.wait			   = &d3d12_queue_wait,
			.signal			   = &d3d12_queue_signal,
			.beginDebugLabel   = &d3d12_queue_begin_debug_label,
			.endDebugLabel	   = &d3d12_queue_end_debug_label,
		};

		return block;
	}

	const sparse_api & sparse_block() AZO_NOEXCEPT
	{
		static const sparse_api block
		{
			.bindSparse = &d3d12_queue_bind_sparse,
		};

		return block;
	}

	const command_pool_api & command_pool_block() AZO_NOEXCEPT
	{
		static const command_pool_api block
		{
			.allocate = &d3d12_command_pool_allocate,
			.reset	  = &d3d12_command_pool_reset,
		};

		return block;
	}

	const render_command_api & render_command_block() AZO_NOEXCEPT
	{
		static const render_command_api block
		{
			.begin				 = &d3d12_command_list_begin,
			.end				 = &d3d12_command_list_end,
			.barriers			 = &d3d12_cmd_barriers,
			.beginRendering		 = &d3d12_cmd_begin_rendering,
			.endRendering		 = &d3d12_cmd_end_rendering,
			.setGraphicsPipeline = &d3d12_cmd_set_graphics_pipeline,
			.setComputePipeline	 = &d3d12_cmd_set_compute_pipeline,
			.bindDescriptorSet	 = &d3d12_cmd_bind_descriptor_set,
			.pushConstants		 = &d3d12_cmd_push_constants,
			.setViewport		 = &d3d12_cmd_set_viewport,
			.setScissor			 = &d3d12_cmd_set_scissor,
			.setBlendConstants	 = &d3d12_cmd_set_blend_constants,
			.setStencilReference = &d3d12_cmd_set_stencil_reference,
			.setDepthBias		 = &d3d12_cmd_set_depth_bias,
			.setVertexBuffer	 = &d3d12_cmd_set_vertex_buffer,
			.setIndexBuffer		 = &d3d12_cmd_set_index_buffer,
			.draw				 = &d3d12_cmd_draw,
			.drawIndexed		 = &d3d12_cmd_draw_indexed,
			.dispatch			 = &d3d12_cmd_dispatch,
			.copyBuffer			 = &d3d12_cmd_copy_buffer,
			.copyBufferToTexture = &d3d12_cmd_copy_buffer_to_texture,
			.copyTextureToBuffer = &d3d12_cmd_copy_texture_to_buffer,
			.copyTexture		 = &d3d12_cmd_copy_texture,
			.clearBuffer		 = &d3d12_cmd_clear_buffer,
			.clearTexture		 = &d3d12_cmd_clear_texture,
			.resolveTexture		 = &d3d12_cmd_resolve_texture,
			.blit				 = &d3d12_cmd_blit,
			.generateMips		 = &d3d12_cmd_generate_mips,
			.beginDebugLabel	 = &d3d12_cmd_begin_debug_label,
			.endDebugLabel		 = &d3d12_cmd_end_debug_label,
		};

		return block;
	}

	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT
	{
		static const aliasing_command_api block
		{
			.aliasBarriers = &d3d12_cmd_alias_barriers,
		};

		return block;
	}

	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT
	{
		static const pass_timestamp_api block
		{
			.setPassTimestamps = &d3d12_cmd_set_pass_timestamps,
		};

		return block;
	}

	const query_command_api & query_command_block() AZO_NOEXCEPT
	{
		static const query_command_api block
		{
			.resetQueryPool	  = &d3d12_cmd_reset_query_pool,
			.writeTimestamp	  = &d3d12_cmd_write_timestamp,
			.beginQuery		  = &d3d12_cmd_begin_query,
			.endQuery		  = &d3d12_cmd_end_query,
			.resolveQueryData = &d3d12_cmd_resolve_query_data,
		};

		return block;
	}

	const indirect_api & indirect_block() AZO_NOEXCEPT
	{
		static const indirect_api block
		{
			.drawIndirect		 = &d3d12_cmd_draw_indirect,
			.drawIndexedIndirect = &d3d12_cmd_draw_indexed_indirect,
			.dispatchIndirect	 = &d3d12_cmd_dispatch_indirect,
		};

		return block;
	}

	const indirect_count_api & indirect_count_block() AZO_NOEXCEPT
	{
		static const indirect_count_api block
		{
			.drawIndirectCount		  = &d3d12_cmd_draw_indirect_count,
			.drawIndexedIndirectCount = &d3d12_cmd_draw_indexed_indirect_count,
		};

		return block;
	}

	const native_escape_api & native_escape_block() AZO_NOEXCEPT
	{
		static const native_escape_api block
		{
			.beginNativeMutation = &d3d12_cmd_begin_native_mutation,
			.endNativeMutation	 = &d3d12_cmd_end_native_mutation,
		};

		return block;
	}

	const swapchain_api & swapchain_block() AZO_NOEXCEPT
	{
		static const swapchain_api block
		{
			.acquireNextImage			 = &d3d12_swapchain_acquire,
			.present					 = &d3d12_swapchain_present,
			.getBackBuffer				 = &d3d12_swapchain_get_back_buffer,
			.getBackBufferView			 = &d3d12_swapchain_get_back_buffer_view,
			.getPerImagePresentSemaphore = &d3d12_swapchain_get_present_semaphore,
			.getFormat					 = &d3d12_swapchain_get_format,
			.getPresentMode				 = &d3d12_swapchain_get_present_mode,
			.getImageCount				 = &d3d12_swapchain_get_image_count,
			.getWidth					 = &d3d12_swapchain_get_width,
			.getHeight					 = &d3d12_swapchain_get_height,
			.resize						 = &d3d12_swapchain_resize,
			.setPresentMode				 = &d3d12_swapchain_set_present_mode,
			.supportsReadback			 = &d3d12_swapchain_supports_readback,
		};

		return block;
	}

	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT
	{
		static const descriptor_arena_api block
		{
			.allocate = &d3d12_descriptor_arena_allocate,
			.reset	  = &d3d12_descriptor_arena_reset,
		};

		return block;
	}

} // namespace azo::rhi::d3d12

#endif

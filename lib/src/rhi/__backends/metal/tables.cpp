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
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/instance.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"

#include "__backends/metal/internal.hpp"

namespace azo::rhi::metal
{
	const core_device_api & core_device_block() AZO_NOEXCEPT
	{
		static const core_device_api block
		{
			.getGraphicsApiId			= &metal_device_api_id,
			.getGraphicsApiName			= &metal_device_api_name,
			.createBuffer				= &metal_create_buffer,
			.createTexture				= &metal_create_texture,
			.createTextureView			= &metal_create_texture_view,
			.createSampler				= &metal_create_sampler,
			.createDescriptorSetLayout	= &metal_create_descriptor_set_layout,
			.createPipelineLayout		= &metal_create_pipeline_layout,
			.createGraphicsPipeline		= &metal_create_graphics_pipeline,
			.createComputePipeline		= &metal_create_compute_pipeline,
			.createTimeline				= &metal_create_timeline,
			.createBinarySemaphore		= &metal_create_binary_semaphore,
			.createDescriptorArena		= &metal_create_descriptor_arena,
			.createCommandPool			= &metal_create_command_pool,
			.getQueue					= &metal_get_queue,
			.map						= &metal_map,
			.unmap						= &metal_unmap,
			.flushMappedRange			= &noop_void,
			.invalidateMappedRange		= &noop_void,
			.updateDescriptorsBuffer	= &metal_update_descriptors_buffer,
			.updateDescriptorsTexture	= &metal_update_descriptors_texture,
			.updateDescriptorsSampler	= &metal_update_descriptors_sampler,
			.getCaps					= &metal_device_caps,
			.getFormatSupport			= &metal_device_format_support,
			.getAdapterInfo				= &metal_device_adapter_info,
			.getValidationMessageCounts = &metal_device_validation_message_counts,
			.destroy					= &metal_destroy,
			.collectGarbage				= &metal_collect_garbage,
			.collectGarbageTimeline		= &metal_collect_garbage_timeline,
			.destroyDevice				= &metal_destroy_device,
		};

		return block;
	}

	const present_api & present_block() AZO_NOEXCEPT
	{
		static const present_api block
		{
			.createSwapchain = &metal_create_swapchain,
		};

		return block;
	}

	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT
	{
		static const placed_memory_api block
		{
			.createHeap			  = &metal_create_heap,
			.createPlacedBuffer	  = &metal_create_placed_buffer,
			.createPlacedTexture  = &metal_create_placed_texture,
			.getTextureMemoryInfo = &metal_get_texture_memory_info,
			.getBufferMemoryInfo  = &metal_get_buffer_memory_info,
		};

		return block;
	}

	const ray_tracing_api & ray_tracing_block() AZO_NOEXCEPT
	{
		static const ray_tracing_api block
		{
			.createRayTracingPipeline				= &metal_create_ray_tracing_pipeline,
			.createAccelerationStructure			= &metal_create_acceleration_structure,
			.updateDescriptorsAccelerationStructure = &metal_unimplemented,
		};

		return block;
	}

	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT
	{
		static const resource_introspection_api block
		{
			.getTextureInfo = &metal_get_texture_info,
			.getBufferInfo	= &metal_get_buffer_info,
		};

		return block;
	}

	const query_api & query_block() AZO_NOEXCEPT
	{
		static const query_api block
		{
			.createQueryPool	= &metal_create_query_pool,
			.calibrateTimestamp = &metal_calibrate_timestamp,
		};

		return block;
	}

	const residency_api & residency_block() AZO_NOEXCEPT
	{
		static const residency_api block
		{
			.queryMemoryBudget	  = &metal_query_memory_budget,
			.setResidencyPriority = &noop_void,
		};

		return block;
	}

	const deferred_release_api & deferred_release_block() AZO_NOEXCEPT
	{
		static const deferred_release_api block
		{
			.hasPendingReleases = &metal_has_pending_releases,
			.releaseCompleted	= &metal_release_completed,
		};

		return block;
	}

	const adoption_api & adoption_block() AZO_NOEXCEPT
	{
		static const adoption_api block
		{
			.adoptBuffer			  = &metal_adopt_buffer,
			.adoptTexture			  = &metal_adopt_texture,
			.getNativeBuffer		  = &metal_get_native_buffer,
			.getNativeTexture		  = &metal_get_native_texture,
			.adoptTextureView		  = &metal_adopt_texture_view,
			.adoptSampler			  = &metal_adopt_sampler,
			.getNativeTextureView	  = &metal_get_native_texture_view,
			.getNativeSampler		  = &metal_get_native_sampler,
			.adoptTimeline			  = &metal_adopt_timeline,
			.adoptBinarySemaphore	  = &metal_adopt_binary_semaphore,
			.getNativeTimeline		  = &metal_get_native_timeline,
			.getNativeBinarySemaphore = &metal_get_native_binary_semaphore,
		};

		return block;
	}

	const instance_api & instance_block() AZO_NOEXCEPT
	{
		static const instance_api block
		{
			.getGraphicsApiId  = &metal_instance_api_id,
			.enumerateAdapters = &metal_enumerate_adapters,
			.createDevice	   = &metal_instance_create_device,
			.destroyInstance   = &metal_destroy_instance,
		};

		return block;
	}

	const external_capability_api & external_capability_block() AZO_NOEXCEPT
	{
		static const external_capability_api block
		{
			.queryExternalHandleSupport = &metal_query_external_handle_support,
		};

		return block;
	}

	const queue_api & queue_block() AZO_NOEXCEPT
	{
		static const queue_api block
		{
			.getType		   = &metal_queue_type_of,
			.submit			   = &metal_queue_submit,
			.waitIdle		   = &metal_queue_wait_idle,
			.getCompletedValue = &metal_queue_get_completed_value,
			.wait			   = &metal_queue_wait,
			.signal			   = &metal_queue_signal,
			.beginDebugLabel   = &metal_queue_begin_debug_label,
			.endDebugLabel	   = &metal_queue_end_debug_label,
		};

		return block;
	}

	const command_pool_api & command_pool_block() AZO_NOEXCEPT
	{
		static const command_pool_api block
		{
			.allocate = &metal_command_pool_allocate,
			.reset	  = &metal_command_pool_reset,
		};

		return block;
	}

	const render_command_api & render_command_block() AZO_NOEXCEPT
	{
		static const render_command_api block
		{
			.begin				 = &metal_cmd_begin,
			.end				 = &metal_cmd_end,
			.barriers			 = &metal_cmd_barriers,
			.beginRendering		 = &metal_begin_rendering,
			.endRendering		 = &metal_end_rendering,
			.setGraphicsPipeline = &metal_set_graphics_pipeline,
			.setComputePipeline	 = &metal_set_compute_pipeline,
			.bindDescriptorSet	 = &metal_bind_descriptor_set,
			.pushConstants		 = &metal_push_constants,
			.setViewport		 = &metal_set_viewport,
			.setScissor			 = &metal_set_scissor,
			.setBlendConstants	 = &metal_set_blend_constants,
			.setStencilReference = &metal_set_stencil_reference,
			.setDepthBias		 = &metal_set_depth_bias,
			.setVertexBuffer	 = &metal_set_vertex_buffer,
			.setIndexBuffer		 = &metal_set_index_buffer,
			.draw				 = &metal_draw,
			.drawIndexed		 = &metal_draw_indexed,
			.dispatch			 = &metal_dispatch,
			.copyBuffer			 = &metal_copy_buffer,
			.copyBufferToTexture = &metal_copy_buffer_to_texture,
			.copyTextureToBuffer = &metal_copy_texture_to_buffer,
			.copyTexture		 = &metal_copy_texture,
			.clearBuffer		 = &metal_clear_buffer,
			.clearTexture		 = &metal_clear_texture,
			.resolveTexture		 = &metal_resolve_texture,
			.blit				 = &metal_blit,
			.generateMips		 = &metal_generate_mips,
			.beginDebugLabel	 = &metal_cmd_begin_debug_label,
			.endDebugLabel		 = &metal_cmd_end_debug_label,
		};

		return block;
	}

	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT
	{
		static const pass_timestamp_api block
		{
			.setPassTimestamps = &metal_cmd_set_pass_timestamps,
		};

		return block;
	}

	const profile_zone_api & profile_zone_block() AZO_NOEXCEPT
	{
		static const profile_zone_api block
		{
			.pushProfileZone = &metal_cmd_push_profile_zone,
			.popProfileZone	 = &metal_cmd_pop_profile_zone,
		};

		return block;
	}

	const query_command_api & query_command_block() AZO_NOEXCEPT
	{
		static const query_command_api block
		{
			.resetQueryPool	  = &metal_cmd_reset_query_pool,
			.writeTimestamp	  = &metal_cmd_write_timestamp,
			.beginQuery		  = &metal_cmd_begin_query,
			.endQuery		  = &metal_cmd_end_query,
			.resolveQueryData = &metal_cmd_resolve_query_data,
		};

		return block;
	}

	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT
	{
		static const aliasing_command_api block
		{
			.aliasBarriers = &metal_cmd_alias_barriers,
		};

		return block;
	}

	const indirect_api & indirect_block() AZO_NOEXCEPT
	{
		static const indirect_api block
		{
			.drawIndirect		 = &metal_draw_indirect,
			.drawIndexedIndirect = &metal_draw_indexed_indirect,
			.dispatchIndirect	 = &metal_dispatch_indirect,
		};

		return block;
	}

	const native_escape_api & native_escape_block() AZO_NOEXCEPT
	{
		static const native_escape_api block
		{
			.beginNativeMutation = &metal_begin_native_mutation,
			.endNativeMutation	 = &metal_end_native_mutation,
		};

		return block;
	}

	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT
	{
		static const descriptor_arena_api block
		{
			.allocate = &metal_arena_allocate,
			.reset	  = &metal_arena_reset,
		};

		return block;
	}

} // namespace azo::rhi::metal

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
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/native/native_access.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{

	/**
	 * \brief Capability and adapter references remain valid for the device lifetime.
	 */
	struct core_device_api final
	{
		interface_header header
		{
			.byteSize = sizeof(core_device_api),
			.version  = 1,
		};

		graphics_api_id (*getGraphicsApiId)(void * impl) AZO_NOEXCEPT	 = nullptr;
		std::string_view (*getGraphicsApiName)(void * impl) AZO_NOEXCEPT = nullptr;

		buffer_handle (*createBuffer)(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_handle (*createTexture)(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_view_handle (*createTextureView)(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		sampler_handle (*createSampler)(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		descriptor_set_layout_handle (*createDescriptorSetLayout)(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		pipeline_layout_handle (*createPipelineLayout)(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		graphics_pipeline_handle (*createGraphicsPipeline)(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		compute_pipeline_handle (*createComputePipeline)(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		timeline_handle (*createTimeline)(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		binary_semaphore_handle (*createBinarySemaphore)(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		void * (*createDescriptorArena)(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		void * (*createCommandPool)(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Returns the queue at a zero based index within its type. Returns nullptr if unavailable.
		 */
		void * (*getQueue)(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Maps a byte range for host access. The data pointer is null on failure.
		 */
		mapped_memory (*map)(void * impl, buffer_handle buffer, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*unmap)(void * impl, buffer_handle buffer, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Flushes host writes. Offset and size are in bytes and offset is from the buffer start.
		 */
		bool (*flushMappedRange)(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Invalidates host caches. Offset and size are in bytes and offset is from the buffer start.
		 */
		bool (*invalidateMappedRange)(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*updateDescriptorsBuffer)(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*updateDescriptorsTexture)(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*updateDescriptorsSampler)(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT = nullptr;

		const device_caps & (*getCaps)(void * impl) AZO_NOEXCEPT = nullptr;

		format_support (*getFormatSupport)(void * impl, rhi::format format) AZO_NOEXCEPT = nullptr;

		const adapter_info & (*getAdapterInfo)(void * impl) AZO_NOEXCEPT = nullptr;

		validation_message_counts (*getValidationMessageCounts)(void * impl) AZO_NOEXCEPT = nullptr;

		bool (*destroy)(void * impl, resource_type type, raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Releases pending resources once the caller has made them safe.
		 */
		bool (*collectGarbage)(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Releases resources of the given type retired on timeline at or before completedValue.
		 */
		bool (*collectGarbageTimeline)(
			void * impl, resource_type type, timeline_handle timeline, std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT = nullptr;

		void (*destroyDevice)(void * impl) AZO_NOEXCEPT = nullptr;
	};

	struct present_api final
	{
		interface_header header
		{
			.byteSize = sizeof(present_api),
			.version  = 1,
		};

		void * (*createSwapchain)(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Placed resource offsets and queried memory sizes and alignments are in bytes.
	 */
	struct placed_memory_api final
	{
		interface_header header
		{
			.byteSize = sizeof(placed_memory_api),
			.version  = 1,
		};

		heap_handle (*createHeap)(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		buffer_handle (*createPlacedBuffer)(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_handle (*createPlacedTexture)(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getTextureMemoryInfo)(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getBufferMemoryInfo)(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct ray_tracing_api final
	{
		interface_header header
		{
			.byteSize = sizeof(ray_tracing_api),
			.version  = 1,
		};

		ray_tracing_pipeline_handle (*createRayTracingPipeline)(void * impl, const ray_tracing_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		acceleration_structure_handle (*createAccelerationStructure)(
			void * impl, const acceleration_structure_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*updateDescriptorsAccelerationStructure)(
			void * impl, std::span<const descriptor_write_acceleration_structure> writes, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct query_api final
	{
		interface_header header
		{
			.byteSize = sizeof(query_api),
			.version  = 1,
		};

		query_pool_handle (*createQueryPool)(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Successful samples may be uncalibrated. GPU time is in ticks and CPU time in nanoseconds.
		 */
		bool (*calibrateTimestamp)(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct pipeline_cache_api final
	{
		interface_header header
		{
			.byteSize = sizeof(pipeline_cache_api),
			.version  = 1,
		};

		pipeline_cache_handle (*createPipelineCache)(void * impl, const pipeline_cache_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Returned cache bytes are borrowed until the next retrieval or cache destruction.
		 */
		bool (*getPipelineCacheData)(void * impl, pipeline_cache_handle cache, pipeline_cache_data * out, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct residency_api final
	{
		interface_header header
		{
			.byteSize = sizeof(residency_api),
			.version  = 1,
		};

		bool (*queryMemoryBudget)(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setResidencyPriority)(void * impl, std::span<const residency_priority_desc> priorities, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct deferred_release_api final
	{
		interface_header header
		{
			.byteSize = sizeof(deferred_release_api),
			.version  = 1,
		};

		/**
		 * \brief Called from submit with no guard held. Must not block.
		 */
		bool (*hasPendingReleases)(void * impl) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Releases what finished work was holding for one type. The caller holds that type's guard.
		 */
		void (*releaseCompleted)(void * impl, resource_type type) AZO_NOEXCEPT = nullptr;
	};

	struct resource_introspection_api final
	{
		interface_header header
		{
			.byteSize = sizeof(resource_introspection_api),
			.version  = 1,
		};

		bool (*getTextureInfo)(void * impl, texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getBufferInfo)(void * impl, buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Native structs must match the resource and API (such as native_buffer for buffers), and getters write borrowed handles to the output.
	 */
	struct adoption_api final
	{
		interface_header header
		{
			.byteSize = sizeof(adoption_api),
			.version  = 1,
		};

		buffer_handle (*adoptBuffer)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
		texture_handle (*adoptTexture)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeBuffer)(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeTexture)(void * impl, graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_view_handle (*adoptTextureView)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
		sampler_handle (*adoptSampler)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeTextureView)(void * impl, graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeSampler)(void * impl, graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		timeline_handle (*adoptTimeline)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
		binary_semaphore_handle (*adoptBinarySemaphore)(
			void * impl, graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeTimeline)(void * impl, graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getNativeBinarySemaphore)(
			void * impl, graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief The caller still owns imported handles. Exported handles are released through closeExportedHandle.
	 */
	struct external_sharing_api final
	{
		interface_header header
		{
			.byteSize = sizeof(external_sharing_api),
			.version  = 1,
		};

		bool (*exportBuffer)(void * impl, buffer_handle buffer, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*exportHeap)(void * impl, heap_handle heap, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*exportTexture)(void * impl, texture_handle texture, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*exportTimeline)(void * impl, timeline_handle timeline, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*exportBinarySemaphore)(
			void * impl, binary_semaphore_handle semaphore, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		buffer_handle (*importBuffer)(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		heap_handle (*importHeap)(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_handle (*importTexture)(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		timeline_handle (*importTimeline)(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		binary_semaphore_handle (*importBinarySemaphore)(
			void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Releases an exported handle but does not clear its value. Returns whether its type was accepted.
		 */
		bool (*closeExportedHandle)(void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

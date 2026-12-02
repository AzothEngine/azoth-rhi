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
#include "azoth/rhi/backend/__detail/resource_tables.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/object_pool.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/native/metal_native.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/flat_hash_map.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/variant.hpp"
#include "azoth/core/stl/vector.hpp"

#include "__backends/metal_common/conversions.hpp"
#include "__backends/metal_common/retire.hpp"
#include "host/tracy_metal.hpp"

#include <Foundation/Foundation.hpp> // IWYU pragma: keep
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/Metal.hpp> // IWYU pragma: keep
#include <Metal/MTLAllocation.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLBlitCommandEncoder.hpp>
#include <Metal/MTLCommandEncoder.hpp>
#include <Metal/MTLComputeCommandEncoder.hpp>
#include <Metal/MTLComputePipeline.hpp>
#include <Metal/MTLCounters.hpp>
#include <Metal/MTLDepthStencil.hpp>
#include <Metal/MTLFence.hpp>
#include <Metal/MTLHeap.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPipeline.hpp>
#include <Metal/MTLResidencySet.hpp>
#include <Metal/MTLTypes.hpp>
#include <QuartzCore/CAMetalDrawable.hpp>
#include <QuartzCore/CAMetalLayer.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace azo::rhi::metal
{
	using namespace azo::rhi::metal_common;

	struct metal_device;
	struct metal_object;

	struct metal_bound_set final
	{
		std::uint32_t index = 0;
		descriptor_set_handle set{};
		azo::vector<dynamic_descriptor_offset> dynamicOffsets;
		std::uint64_t order = 0;
	};

	struct metal_compute_state final
	{
		compute_pipeline_handle pipeline{};
		azo::vector<metal_bound_set> sets;
		azo::vector<std::byte> pushConstants;
		std::uint64_t pushConstantsOrder = 0;
		std::uint64_t nextOrder			 = 1;

		void reset() AZO_NOEXCEPT
		{
			pipeline = {};
			sets.clear();
			pushConstants.clear();
			pushConstantsOrder = 0;
			nextOrder		   = 1;
		}
	};

	struct metal_pass_timestamps final
	{
		NS::SharedPtr<MTL::CounterSampleBuffer> buffer;
		pass_timestamp_scope scope{};
	};

	struct metal_cmd_list final
	{
		NS::SharedPtr<MTL::CommandBuffer> commandBuffer;
		list_lifecycle lifecycle = list_lifecycle::eFresh;

		bool holdsListSlot = false;

		azo::vector<NS::SharedPtr<MTL::Buffer>> keepAlive;

		NS::SharedPtr<MTL::RenderCommandEncoder> renderEncoder;
		NS::SharedPtr<MTL::ComputeCommandEncoder> computeEncoder;
		MTL::PrimitiveType boundPrimitive = MTL::PrimitiveTypeTriangle;
		MTL::Buffer * boundIndexBuffer	  = nullptr;
		std::uint64_t boundIndexOffset	  = 0;
		MTL::IndexType boundIndexType	  = MTL::IndexTypeUInt32;
		MTL::Size boundThreadGroup{ 1, 1, 1 };
		metal_compute_state compute;
		metal_pass_timestamps passScope;
		detail_rhi::profile_zone_stack profileZones;

		NS::SharedPtr<MTL::Fence> aliasFence;
		bool aliasWaitPending = false;

		NS::SharedPtr<MTL::CounterSampleBuffer> pendingEndTimestamp;
		std::uint32_t pendingEndQuery = 0;

		NS::SharedPtr<MTL::Fence> timestampFence;

		std::uint64_t encoderEpoch = 0;
		azo::vector<std::uint64_t> debugLabelScopes;

		azo::string debugName;

		void end_encoders() AZO_NOEXCEPT;

		metal_cmd_list() = default;
		~metal_cmd_list();

		metal_cmd_list(const metal_cmd_list &)			   = delete;
		metal_cmd_list & operator=(const metal_cmd_list &) = delete;
		metal_cmd_list(metal_cmd_list &&)				   = delete;
		metal_cmd_list & operator=(metal_cmd_list &&)	   = delete;
	};

	struct metal_query_pool final
	{
		NS::SharedPtr<MTL::CounterSampleBuffer> sampleBuffer;

		query_type type			 = query_type::eTimestamp;
		std::uint32_t queryCount = 0;
	};

	struct metal_timeline final
	{
		NS::SharedPtr<MTL::SharedEvent> event;
		flags<external_handle_type> exportableHandleTypes;
	};

	struct metal_binary_semaphore final
	{
		NS::SharedPtr<MTL::SharedEvent> event;
		std::uint64_t value = 0;
		flags<external_handle_type> exportableHandleTypes;
	};

	struct metal_graphics_pipeline final
	{
		NS::SharedPtr<MTL::RenderPipelineState> state;
		NS::SharedPtr<MTL::DepthStencilState> depthStencil;
		MTL::PrimitiveType primitive = MTL::PrimitiveTypeTriangle;
		MTL::CullMode cull			 = MTL::CullModeBack;
		MTL::Winding winding		 = MTL::WindingCounterClockwise;
		MTL::TriangleFillMode fill	 = MTL::TriangleFillModeFill;
		bool depthBiasEnable		 = false;
		float depthBiasConstant		 = 0.0f;
		float depthBiasSlope		 = 0.0f;
		float depthBiasClamp		 = 0.0f;
	};

	struct metal_compute_pipeline final
	{
		NS::SharedPtr<MTL::ComputePipelineState> state;
		MTL::Size threadsPerThreadgroup{ 1, 1, 1 };
	};

	struct metal_descriptor final
	{
		descriptor_type type		= descriptor_type::eUniformBuffer;
		MTL::Buffer * buffer		= nullptr;
		std::uint64_t offset		= 0;
		MTL::Texture * texture		= nullptr;
		MTL::SamplerState * sampler = nullptr;
	};

	struct metal_descriptor_set final
	{
		azo::flat_hash_map<std::uint64_t, metal_descriptor> bindings;

		const metal_object * arena = nullptr;
		std::uint64_t epoch		   = 0;

		descriptor_set_layout_handle layout{};

		NS::SharedPtr<MTL::Buffer> argumentBuffer;
		admission admitted{};
	};

	struct metal_cmd_pool final
	{
		azo::vector<metal_object *> lists;
		std::size_t handedOut = 0;
	};

	struct metal_object final
	{
		const backend_object * object = nullptr;
		metal_device * owner		  = nullptr;
		queue_type queueType		  = queue_type::eGraphics;

		metal_cmd_list * list = nullptr;

		metal_cmd_pool * pool = nullptr;

		std::atomic<std::uint64_t> arenaEpoch{ 0 };
	};

	struct metal_instance final
	{
		const backend_object * object = nullptr;
	};

	struct metal_texture_slot final
	{
		NS::SharedPtr<MTL::Texture> texture;
		admission admitted{};
		rhi::format format = format::eUndefined;

		flags<texture_usage> usage;

		bool mutableFormat = false;

		bool shared = false;

		slot_lifetime lifetime = slot_lifetime::eOwned;

		texture_desc desc{};

		AZO_RHI_PROFILE_ALLOCATION(NS::SharedPtr<MTL::Texture>, memory);
	};

	struct metal_texture_view_slot final
	{
		NS::SharedPtr<MTL::Texture> texture;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct metal_buffer_slot final
	{
		NS::SharedPtr<MTL::Buffer> buffer;
		admission admitted{};

		bounded_count mapCount;

		buffer_desc desc{};

		AZO_RHI_PROFILE_ALLOCATION(NS::SharedPtr<MTL::Buffer>, memory);
	};

	struct metal_heap_slot final
	{
		NS::SharedPtr<MTL::Heap> heap;
		admission admitted{};

		AZO_RHI_PROFILE_ALLOCATION(NS::SharedPtr<MTL::Heap>, memory);
	};

	struct metal_slot_tag final
	{
	};

	struct metal_descriptor_set_layout final
	{
		azo::vector<descriptor_binding> bindings;
	};

	struct metal_pipeline_layout final
	{
		azo::vector<descriptor_set_layout_handle> sets;

		bool hasPushConstants = false;
	};

	struct metal_swapchain final
	{
		const backend_object * object = nullptr;
		metal_device * owner		  = nullptr;
		CA::MetalLayer * layer		  = nullptr;
		rhi::format format			  = format::eBGRA8Srgb;
		present_mode presentMode	  = present_mode::eFifo;
		std::uint32_t width			  = 1;
		std::uint32_t height		  = 1;
		std::uint32_t imageCount	  = 0;
		std::uint32_t frameCursor	  = 0;

		NS::SharedPtr<CA::MetalDrawable> currentDrawable;
		texture_handle backBuffer{};
		texture_view_handle backBufferView{};
		binary_semaphore_handle imageAvailable{};
		azo::vector<binary_semaphore_handle> presentSemaphores;
	};

	struct metal_device final
	{
		const backend_object * object = nullptr;
		NS::SharedPtr<MTL::Device> device;

		azo::vector<NS::SharedPtr<MTL::CommandQueue>> graphicsQueues;
		azo::vector<NS::SharedPtr<MTL::CommandQueue>> computeQueues;
		azo::vector<NS::SharedPtr<MTL::CommandQueue>> copyQueues;

		[[nodiscard]] const azo::vector<NS::SharedPtr<MTL::CommandQueue>> & queues_for_type(queue_type type) const AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return computeQueues;
			case queue_type::eCopy:		return copyQueues;
			case queue_type::eGraphics: break;
			}

			return graphicsQueues;
		}

		[[nodiscard]] MTL::CommandQueue * command_queue_for(queue_type type) const AZO_NOEXCEPT
		{
			const azo::vector<NS::SharedPtr<MTL::CommandQueue>> & pool = queues_for_type(type);

			return pool.empty() ? nullptr : pool.front().get();
		}

		// submit and wait_idle need separate command buffers for each wait and signal.
		static constexpr std::uint32_t CommandBufferHeadroom = 8;

		// Clamp before adding headroom to avoid overflow.
		[[nodiscard]] static std::uint32_t command_buffers_per_queue(std::uint32_t openListBound) AZO_NOEXCEPT
		{
			constexpr std::uint32_t ceiling = std::numeric_limits<std::uint32_t>::max() - CommandBufferHeadroom;

			return (openListBound > ceiling ? ceiling : openListBound) + CommandBufferHeadroom;
		}

		open_list_budget openLists;

		std::atomic<std::uint32_t> nextHandleIndex{ 0 };
		std::atomic<std::uint64_t> pendingRetire{ 0 };
		validation_mode validation = validation_mode::eReleaseLight;

		bool debugLabels = true;

		bool allowDeviceLocalMapping = false;

		metal_instance * instanceWrapper = nullptr;

		std::uint32_t deviceTag = 0;

		device_caps caps{};
		adapter_info adapter{};

		azo::string adapterName;

		azo::string driverVersion;
		azo::string driverInfo;

		detail_rhi::typed_object_pool<metal_object> objects{ 64, 0, "rhi.metal.objects" };

		slot_map<buffer_tag, metal_buffer_slot> buffers;
		slot_map<texture_tag, metal_texture_slot> textures;
		slot_map<texture_view_tag, metal_texture_view_slot> textureViews;
		slot_map<sampler_tag, NS::SharedPtr<MTL::SamplerState>> samplers;
		slot_map<heap_tag, metal_heap_slot> heaps;
		slot_map<timeline_tag, metal_timeline> timelines;
		slot_map<binary_semaphore_tag, metal_binary_semaphore> binarySemaphores;
		slot_map<graphics_pipeline_tag, metal_graphics_pipeline> graphicsPipelines;
		slot_map<compute_pipeline_tag, metal_compute_pipeline> computePipelines;
		slot_map<descriptor_set_tag, metal_descriptor_set> descriptorSets;
		slot_map<query_pool_tag, metal_query_pool> queryPools;

		NS::SharedPtr<MTL::CounterSet> timestampCounterSet;

		bool samplesAtStageBoundary	   = false;
		bool samplesAtDrawBoundary	   = false;
		bool samplesAtDispatchBoundary = false;
		bool samplesAtBlitBoundary	   = false;

		slot_map<descriptor_set_layout_tag, metal_descriptor_set_layout> descriptorSetLayouts;
		slot_map<pipeline_layout_tag, metal_pipeline_layout> pipelineLayouts;

		detail_rhi::resource_tables<metal_slot_tag, azo::monostate> tracked;

		azo::vector<std::unique_ptr<metal_cmd_list>> cmdLists;
		azo::vector<std::unique_ptr<metal_cmd_pool>> cmdPools;

		static constexpr azo::array ResidentTypes{ resource_type::eBuffer, resource_type::eTexture, resource_type::eHeap, resource_type::eDescriptorSet };

		azo::array<NS::SharedPtr<MTL::ResidencySet>, ResidentTypes.size()> residencySets;

		retire_clock retireClock;
		azo::array<residency_ledger, ResourceTypeCount> ledgers;

		[[nodiscard]] residency_ledger & ledger_for(const resource_type type) AZO_NOEXCEPT
		{
			return detail_rhi::at(ledgers, static_cast<std::size_t>(std::to_underlying(type)));
		}

		azo::vector<std::unique_ptr<metal_swapchain>> swapchains;

		~metal_device()
		{
			objects.reset();
		}

		metal_device()								   = default;
		metal_device(const metal_device &)			   = delete;
		metal_device & operator=(const metal_device &) = delete;
		metal_device(metal_device &&)				   = delete;
		metal_device & operator=(metal_device &&)	   = delete;
	};

	struct metal_backend_owner final
	{
		azo::vector<std::unique_ptr<metal_instance>> instances;
		azo::vector<std::unique_ptr<metal_device>> devices;
	};

	[[nodiscard]] void * alloc_object(metal_device * device, const backend_object * published, queue_type queueType = queue_type::eGraphics);

	[[nodiscard]] bool metal_refuse_unexportable(
		flags<external_handle_type> declared, flags<external_handle_type> allowed, const char * what, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] metal_backend_owner & backend_owner();
	graphics_api_id metal_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	std::string_view metal_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	const device_caps & metal_device_caps(void * impl) AZO_NOEXCEPT;
	const adapter_info & metal_device_adapter_info(void * impl) AZO_NOEXCEPT;
	validation_message_counts metal_device_validation_message_counts(void * impl) AZO_NOEXCEPT;
	format_support metal_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT;
	bool metal_get_texture_info(void * impl, texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_buffer_info(void * impl, buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle metal_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle metal_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_view_handle metal_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	sampler_handle metal_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] MTL::Heap * resolve_heap(metal_device * device, heap_handle handle) AZO_NOEXCEPT;
	heap_handle metal_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle metal_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle metal_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle metal_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] MTL::Buffer * resolve_buffer(metal_device * device, buffer_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] MTL::Texture * resolve_texture(metal_device * device, texture_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] rhi::format resolve_texture_format(metal_device * device, texture_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] MTL::CommandBuffer * cmd_buffer_of(metal_object * object) AZO_NOEXCEPT;

	[[nodiscard]] inline bool list_takes(const metal_cmd_list * list, const record_scope scope, rhi::error * error) AZO_NOEXCEPT
	{
		const char * refusal =
			list == nullptr ? RecordIntoClosedList : record_refusal_for(list->lifecycle, list->renderEncoder.get() != nullptr, scope);

		return refusal == nullptr || fail(error, error_code::eInvalidState, refusal);
	}

	void end_active_encoders(metal_object * object) AZO_NOEXCEPT;
	void release_cmd_buffer(metal_device * device, metal_cmd_list * rec, queue_type queueType) AZO_NOEXCEPT;
	[[nodiscard]] MTL::BlitCommandEncoder * new_blit_encoder(metal_cmd_list * rec) AZO_NOEXCEPT;
	[[nodiscard]] MTL::BlitCommandEncoder * begin_blit(metal_object * object, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool pass_sample_indices(metal_cmd_list * rec, NS::UInteger & start, NS::UInteger & end) AZO_NOEXCEPT;
	void consume_alias_wait(metal_cmd_list * rec, MTL::RenderCommandEncoder * encoder) AZO_NOEXCEPT;
	void consume_alias_wait(metal_cmd_list * rec, MTL::ComputeCommandEncoder * encoder) AZO_NOEXCEPT;
	void consume_alias_wait(metal_cmd_list * rec, MTL::BlitCommandEncoder * encoder) AZO_NOEXCEPT;
	[[nodiscard]] metal_cmd_list * new_cmd_list(metal_device * device);
	binary_semaphore_handle metal_create_binary_semaphore(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_begin(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_end(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool metal_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT;
	bool metal_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT;
	bool metal_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool metal_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool metal_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool metal_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool metal_blit(void * impl, [[maybe_unused]] texture_handle dst, [[maybe_unused]] texture_handle src,
		[[maybe_unused]] std::span<const texture_blit> regions, [[maybe_unused]] filter filter, rhi::error * error) AZO_NOEXCEPT;
	bool metal_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT;
	bool metal_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] MTL::Texture * resolve_texture_view(metal_device * device, texture_view_handle handle) AZO_NOEXCEPT;
	pipeline_layout_handle metal_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	graphics_pipeline_handle metal_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	compute_pipeline_handle metal_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	bool metal_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT;
	bool metal_push_constants(void * impl, [[maybe_unused]] pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
		const void * data, rhi::error * error) AZO_NOEXCEPT;
	bool metal_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT;
	bool metal_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT;
	bool metal_draw_indirect(void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool metal_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	inline constexpr std::uint64_t DebugScopeCommandBuffer = 0;
	inline constexpr std::uint64_t DebugScopeClosed		   = std::numeric_limits<std::uint64_t>::max();

	void pop_encoder_debug_groups(metal_cmd_list * rec, MTL::CommandEncoder * encoder) AZO_NOEXCEPT;

	[[nodiscard]] bool ensure_compute_encoder(metal_object * object, rhi::error * error) AZO_NOEXCEPT;
	void apply_descriptor_set(MTL::RenderCommandEncoder * render, MTL::ComputeCommandEncoder * compute, const metal_descriptor_set * tracked,
		std::uint32_t setIndex, std::span<const dynamic_descriptor_offset> dynamicOffsets) AZO_NOEXCEPT;
	[[nodiscard]] bool record_compute_push_constants(metal_cmd_list * list, const void * data, std::uint32_t size) AZO_NOEXCEPT;
	bool metal_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool metal_bind_descriptor_set(void * impl, [[maybe_unused]] pipeline_layout_handle layout, [[maybe_unused]] std::uint32_t setIndex,
		descriptor_set_handle set, std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT;
	bool metal_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT;
	bool metal_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT;
	bool metal_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT;
	bool metal_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT;
	bool metal_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	void * metal_create_descriptor_arena(void * impl, [[maybe_unused]] const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * metal_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * metal_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT;
	mapped_memory metal_map(void * impl, buffer_handle buffer, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_unmap(void * impl, buffer_handle buffer, rhi::error * error) AZO_NOEXCEPT;
	bool metal_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] metal_query_pool * resolve_query_pool(metal_device * device, query_pool_handle handle) AZO_NOEXCEPT;
	query_pool_handle metal_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_reset_query_pool(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT;
	void metal_cmd_push_profile_zone(void * impl, void * context, const void * location) AZO_NOEXCEPT;
	void metal_cmd_pop_profile_zone(void * impl) AZO_NOEXCEPT;
	bool metal_cmd_begin_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_end_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool metal_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT;
	bool metal_destroy(void * impl, resource_type type, raw_handle handle, [[maybe_unused]] const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT;
	bool metal_collect_garbage_timeline(
		void * impl, resource_type type, [[maybe_unused]] timeline_handle timeline, [[maybe_unused]] std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle metal_adopt_buffer(
		void * impl, graphics_api_id api, const void * nativeImport, [[maybe_unused]] const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle metal_adopt_texture([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
		[[maybe_unused]] const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_buffer(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_texture([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] texture_handle texture,
		[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	acceleration_structure_handle metal_create_acceleration_structure(
		[[maybe_unused]] void * impl, [[maybe_unused]] const acceleration_structure_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	ray_tracing_pipeline_handle metal_create_ray_tracing_pipeline(
		[[maybe_unused]] void * impl, [[maybe_unused]] const ray_tracing_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_begin_native_mutation(void * impl, graphics_api_id api, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_end_native_mutation(void * impl, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	descriptor_set_handle metal_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_arena_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	const core_device_api & core_device_block() AZO_NOEXCEPT;
	const present_api & present_block() AZO_NOEXCEPT;
	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT;
	const ray_tracing_api & ray_tracing_block() AZO_NOEXCEPT;
	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT;
	const query_api & query_block() AZO_NOEXCEPT;
	const residency_api & residency_block() AZO_NOEXCEPT;
	const deferred_release_api & deferred_release_block() AZO_NOEXCEPT;
	texture_view_handle metal_adopt_texture_view(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	sampler_handle metal_adopt_sampler(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_texture_view(void * impl, graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_sampler(void * impl, graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle metal_adopt_timeline(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle metal_adopt_binary_semaphore(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_timeline(void * impl, graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool metal_get_native_binary_semaphore(
		void * impl, graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	const adoption_api & adoption_block() AZO_NOEXCEPT;
	const instance_api & instance_block() AZO_NOEXCEPT;
	const external_capability_api & external_capability_block() AZO_NOEXCEPT;
	const queue_api & queue_block() AZO_NOEXCEPT;
	const command_pool_api & command_pool_block() AZO_NOEXCEPT;
	const render_command_api & render_command_block() AZO_NOEXCEPT;
	const query_command_api & query_command_block() AZO_NOEXCEPT;
	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT;
	const profile_zone_api & profile_zone_block() AZO_NOEXCEPT;
	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT;
	const indirect_api & indirect_block() AZO_NOEXCEPT;
	const native_escape_api & native_escape_block() AZO_NOEXCEPT;
	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;
	acquire_result metal_swapchain_acquire(void * impl, [[maybe_unused]] std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	present_result metal_swapchain_present(void * impl, [[maybe_unused]] std::uint32_t imageIndex, binary_semaphore_handle renderFinished,
		[[maybe_unused]] void * queueImpl, rhi::error * error) AZO_NOEXCEPT;
	texture_handle metal_swapchain_back_buffer(void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT;
	texture_view_handle metal_swapchain_back_buffer_view(void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT;
	binary_semaphore_handle metal_swapchain_present_semaphore(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	rhi::format metal_swapchain_format(void * impl) AZO_NOEXCEPT;
	bool metal_swapchain_supports_readback([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	std::uint32_t metal_swapchain_image_count(void * impl) AZO_NOEXCEPT;
	std::uint32_t metal_swapchain_width(void * impl) AZO_NOEXCEPT;
	std::uint32_t metal_swapchain_height(void * impl) AZO_NOEXCEPT;
	bool metal_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT;
	bool metal_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT;
	const swapchain_api & swapchain_block() AZO_NOEXCEPT;
	void * metal_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	queue_type metal_queue_type_of(void * impl) AZO_NOEXCEPT;
	bool metal_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void metal_drain_retired(metal_device * device, resource_type type) AZO_NOEXCEPT;
	bool metal_has_pending_releases(void * impl) AZO_NOEXCEPT;
	void metal_release_completed(void * impl, resource_type type) AZO_NOEXCEPT;
	bool metal_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool metal_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT;
	bool metal_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	bool metal_queue_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool metal_queue_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT;
	void * metal_command_pool_allocate(void * impl, [[maybe_unused]] c_string debugName, rhi::error * error) AZO_NOEXCEPT;
	bool metal_command_pool_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	graphics_api_id metal_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	bool metal_enumerate_adapters([[maybe_unused]] void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_query_external_handle_support(
		void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT;

	bool metal_export_buffer(void * impl, buffer_handle buffer, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_export_heap(void * impl, heap_handle heap, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_export_texture(void * impl, texture_handle texture, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_export_timeline(void * impl, timeline_handle timeline, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool metal_export_binary_semaphore(
		void * impl, binary_semaphore_handle semaphore, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle metal_import_buffer(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	heap_handle metal_import_heap(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle metal_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle metal_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle metal_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool metal_close_exported_handle(void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT;
	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT;
	void populate_caps(metal_device * device);
	[[nodiscard]] metal_device * make_owned_device(metal_instance * instance, const device_desc & desc, rhi::error & refusal);
	[[nodiscard]] metal_instance * make_owned_instance();
	void metal_destroy_device(void * impl) AZO_NOEXCEPT;
	void metal_destroy_instance(void * impl) AZO_NOEXCEPT;
	void * metal_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * metal_create_instance([[maybe_unused]] const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT;

	template <typename HandleT>
	[[nodiscard]] HandleT mint_handle(metal_device * device)
	{
		return device->tracked.store<HandleT>(azo::monostate{});
	}

	[[nodiscard]] inline bool resolves(metal_device * device, buffer_handle handle) AZO_NOEXCEPT
	{
		return device->buffers.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		return device->textures.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, texture_view_handle handle) AZO_NOEXCEPT
	{
		return device->textureViews.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, sampler_handle handle) AZO_NOEXCEPT
	{
		return device->samplers.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, heap_handle handle) AZO_NOEXCEPT
	{
		return device->heaps.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, timeline_handle handle) AZO_NOEXCEPT
	{
		return device->timelines.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, binary_semaphore_handle handle) AZO_NOEXCEPT
	{
		return device->binarySemaphores.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, graphics_pipeline_handle handle) AZO_NOEXCEPT
	{
		return device->graphicsPipelines.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, compute_pipeline_handle handle) AZO_NOEXCEPT
	{
		return device->computePipelines.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, descriptor_set_handle handle) AZO_NOEXCEPT
	{
		return device->descriptorSets.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, descriptor_set_layout_handle handle) AZO_NOEXCEPT
	{
		return device->descriptorSetLayouts.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	[[nodiscard]] inline bool resolves(metal_device * device, pipeline_layout_handle handle) AZO_NOEXCEPT
	{
		return device->pipelineLayouts.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	template <typename HandleT>
	[[nodiscard]] bool resolves(metal_device * device, HandleT handle) AZO_NOEXCEPT
	{
		return device->tracked.resolve(handle, HandleAlreadyChecked) != nullptr;
	}

	template <typename... Args>
	bool metal_unimplemented([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		return fail(last_error(args...), error_code::eUnsupportedFeature, "Metal 3 RHI backend: operation not implemented yet");
	}

	template <typename HandleT, typename... Args>
	HandleT metal_unimplemented_handle([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		return fail_value<HandleT>(last_error(args...), error_code::eUnsupportedFeature, "Metal 3 RHI backend: operation not implemented yet");
	}

	template <typename HandleT, typename... Args>
	HandleT metal_create_handle(void * impl, Args... args) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.create");

		rhi::error * error	 = last_error(args...);
		const HandleT handle = mint_handle<HandleT>(static_cast<metal_device *>(impl));
		if (!handle.is_valid())
		{
			return fail_value<HandleT>(error, error_code::eOutOfHostMemory, "Metal backend handle allocation failed");
		}

		return return_value(handle, error);
	}

	inline descriptor_set_layout_handle metal_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createDescriptorSetLayout");

		for (const descriptor_binding & binding : desc.bindings)
		{
			if (!binding.immutableSamplers.empty())
			{
				return fail_value<descriptor_set_layout_handle>(
					error, error_code::eUnsupportedFeature, "Metal does not bake samplers into a descriptor set layout, so write the sampler into the set");
			}
		}

		metal_descriptor_set_layout slot;
		slot.bindings.assign(desc.bindings.begin(), desc.bindings.end());

		auto * device							  = static_cast<metal_device *>(impl);
		const descriptor_set_layout_handle handle = device->descriptorSetLayouts.store(std::move(slot));
		if (!handle.is_valid())
		{
			return fail_value<descriptor_set_layout_handle>(error, error_code::eOutOfHostMemory, "Metal descriptor set layout handle tracking failed");
		}

		return return_value(handle, error);
	}

} // namespace azo::rhi::metal

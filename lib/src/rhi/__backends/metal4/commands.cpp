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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/bits.hpp"
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSRange.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTL4CommandEncoder.hpp>
#include <Metal/MTL4ComputeCommandEncoder.hpp>
#include <Metal/MTL4RenderCommandEncoder.hpp>
#include <Metal/MTL4RenderPass.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCommandEncoder.hpp>
#include <Metal/MTLGPUAddress.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLResource.hpp>
#include <Metal/MTLTexture.hpp>
#include <Metal/MTLTypes.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace azo::rhi::metal4
{
	namespace
	{
		constexpr MTL::Stages stages_for(const flags<stage> stages) AZO_NOEXCEPT
		{
			if (stages.contains(stage::eAllCommands) || stages.contains(stage::eAllGraphics))
			{
				return MTL::StageAll;
			}

			NS::UInteger out = 0;

			if (stages.contains(stage::eVertexWork) || stages.contains(stage::eIndirectFetch))
			{
				out |= MTL::StageVertex;
			}

			if (stages.contains(stage::eCompute) || stages.contains(stage::eIndirectFetch))
			{
				out |= MTL::StageDispatch;
			}

			if (stages.contains(stage::eFragmentShading) || stages.contains(stage::eDepthStencil) || stages.contains(stage::eColorOutput))
			{
				out |= MTL::StageFragment;
			}

			if (stages.contains(stage::eCopy))
			{
				out |= MTL::StageBlit;
			}

			if (stages.contains(stage::eCopy) || stages.contains(stage::eResolve))
			{
				out |= MTL::StageFragment;
			}

			if (stages.contains(stage::eAccelBuild))
			{
				out |= MTL::StageAccelerationStructure;
			}

			if (stages.contains(stage::eRayTracing))
			{
				out |= MTL::StageVertex | MTL::StageFragment | MTL::StageDispatch;
			}

			return out != 0 ? static_cast<MTL::Stages>(out) : MTL::StageAll;
		}

		[[nodiscard]] constexpr flags<stage> stages_of(const resource_state & state) AZO_NOEXCEPT
		{
			if (!state.stages.empty())
			{
				return state.stages;
			}

			flags<stage> out{};

			if (state.use.contains(resource_use::eIndirectArgs))
			{
				out |= stage::eIndirectFetch;
			}

			if (state.use.contains(resource_use::eVertexBuffer) || state.use.contains(resource_use::eIndexBuffer))
			{
				out |= stage::eVertexWork;
			}

			if (state.use.contains(resource_use::eUniformRead) || state.use.contains(resource_use::eSampledRead) ||
				state.use.contains(resource_use::eStorageRead) || state.use.contains(resource_use::eStorageWrite))
			{
				out |= stage::eAllCommands;
			}

			if (state.use.contains(resource_use::eColorTarget))
			{
				out |= stage::eColorOutput;
			}

			if (state.use.contains(resource_use::eDepthStencilTarget) || state.use.contains(resource_use::eDepthStencilRead))
			{
				out |= stage::eDepthStencil;
			}

			if (state.use.contains(resource_use::eCopySrc) || state.use.contains(resource_use::eCopyDst))
			{
				out |= stage::eCopy;
			}

			if (state.use.contains(resource_use::eResolveSrc) || state.use.contains(resource_use::eResolveDst))
			{
				out |= stage::eResolve;
			}

			if (state.use.contains(resource_use::eHostRead) || state.use.contains(resource_use::eHostWrite))
			{
				out |= stage::eHost;
			}

			if (state.use.contains(resource_use::eAccelBuildInput) || state.use.contains(resource_use::eAccelWrite) ||
				state.use.contains(resource_use::eAccelBuildScratch))
			{
				out |= stage::eAccelBuild;
			}

			if (state.use.contains(resource_use::eAccelRead))
			{
				out |= flags<stage>(stage::eAccelBuild) | stage::eRayTracing;
			}

			return out;
		}

		static_assert(stages_for(stage::eIndirectFetch) == static_cast<MTL::Stages>(MTL::StageVertex | MTL::StageDispatch),
			"indirect arguments are fetched on the vertex and dispatch stages");

		static_assert(stages_for(stages_of(resource_state{ .use = resource_use::eAccelRead })) ==
						  static_cast<MTL::Stages>(MTL::StageAccelerationStructure | MTL::StageVertex | MTL::StageFragment | MTL::StageDispatch),
			"an acceleration structure is read by tracing shaders as well as by a refit");

		static_assert((static_cast<NS::UInteger>(stages_for(stage::eRayTracing)) & MTL::StageAccelerationStructure) == 0,
			"Apple's acceleration structure stage covers builds and not tracing shaders");

		static_assert(stages_for(flags<stage>{}) == MTL::StageAll,
			"an empty mask widens to everything, since flush_pending reads a zero consumer as nothing pending");

		static_assert(stages_for(stages_of(resource_state{ .use = resource_use::eAccelBuildScratch })) == MTL::StageAccelerationStructure,
			"a build scratch names only the acceleration structure stage");

		constexpr MTL::Stages RenderEncoderStages	= static_cast<MTL::Stages>(MTL::StageVertex | MTL::StageFragment);
		constexpr MTL::Stages RenderWaitableStages	= MTL::StageVertex;
		constexpr MTL::Stages ComputeEncoderStages	= static_cast<MTL::Stages>(MTL::StageDispatch | MTL::StageBlit | MTL::StageAccelerationStructure);
		constexpr MTL::Stages ComputeWaitableStages = ComputeEncoderStages;

		[[nodiscard]] constexpr MTL::Stages intersect(const MTL::Stages stages, const MTL::Stages mask) AZO_NOEXCEPT
		{
			return static_cast<MTL::Stages>(static_cast<NS::UInteger>(stages) & static_cast<NS::UInteger>(mask));
		}

		template <typename EncoderT>
		void record_barrier(EncoderT * encoder, const MTL::Stages waitable, const MTL::Stages runnable, const MTL::Stages producer, const MTL::Stages consumer,
			const MTL4::VisibilityOptions visibility) AZO_NOEXCEPT
		{
			encoder->barrierAfterStages(producer, consumer, visibility);

			const MTL::Stages after	 = intersect(producer, waitable);
			const MTL::Stages before = intersect(consumer, runnable);
			if (static_cast<NS::UInteger>(after) != 0 && static_cast<NS::UInteger>(before) != 0)
			{
				encoder->barrierAfterEncoderStages(after, before, visibility);
			}
		}

		template <typename EncoderT>
		void flush_pending(cmd_list * list, EncoderT * encoder) AZO_NOEXCEPT
		{
			if (list == nullptr || encoder == nullptr || static_cast<NS::UInteger>(list->pendingConsumer) == 0)
			{
				return;
			}

			encoder->barrierAfterQueueStages(list->pendingProducer, list->pendingConsumer, list->pendingVisibility);
			list->pendingProducer	= static_cast<MTL::Stages>(0);
			list->pendingConsumer	= static_cast<MTL::Stages>(0);
			list->pendingVisibility = MTL4::VisibilityOptionNone;
		}

		void place_barrier(cmd_list * list, const MTL::Stages producer, const MTL::Stages consumer, const MTL4::VisibilityOptions visibility) AZO_NOEXCEPT
		{
			if (list->renderEncoder.get() != nullptr)
			{
				record_barrier(list->renderEncoder.get(), RenderWaitableStages, RenderEncoderStages, producer, consumer, visibility);
			}
			else if (list->computeEncoder.get() != nullptr)
			{
				record_barrier(list->computeEncoder.get(), ComputeWaitableStages, ComputeEncoderStages, producer, consumer, visibility);
			}
			else
			{
				list->pendingProducer = static_cast<MTL::Stages>(static_cast<NS::UInteger>(list->pendingProducer) | static_cast<NS::UInteger>(producer));
				list->pendingConsumer = static_cast<MTL::Stages>(static_cast<NS::UInteger>(list->pendingConsumer) | static_cast<NS::UInteger>(consumer));
				list->pendingVisibility =
					static_cast<MTL4::VisibilityOptions>(static_cast<NS::UInteger>(list->pendingVisibility) | static_cast<NS::UInteger>(visibility));
			}
		}
	} // namespace

	void flush_pending_barrier(cmd_list * list, MTL4::RenderCommandEncoder * encoder) AZO_NOEXCEPT
	{
		flush_pending(list, encoder);
	}

	void flush_pending_barrier(cmd_list * list, MTL4::ComputeCommandEncoder * encoder) AZO_NOEXCEPT
	{
		flush_pending(list, encoder);
	}

	void pop_encoder_debug_groups(cmd_list * list, MTL4::CommandEncoder * encoder) AZO_NOEXCEPT
	{
		if (encoder == nullptr)
		{
			return;
		}

		for (std::size_t index = list->debugLabelScopes.size(); index-- > 0;)
		{
			if (azo::rhi::detail_rhi::at(list->debugLabelScopes, index) != list->encoderEpoch)
			{
				break;
			}

			encoder->popDebugGroup();
			azo::rhi::detail_rhi::at(list->debugLabelScopes, index) = DebugScopeClosed;
		}
	}

	void end_active_encoders(cmd_list * list) AZO_NOEXCEPT
	{
		if (list->renderEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(list, list->renderEncoder.get());
			if (list->wroteEncoderTimestamps && list->timestampFence.get() != nullptr)
			{
				list->renderEncoder->updateFence(list->timestampFence.get(), RenderEncoderStages);
			}

			list->renderEncoder->endEncoding();
			list->renderEncoder.reset();
		}

		if (list->computeEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(list, list->computeEncoder.get());
			if (list->wroteEncoderTimestamps && list->timestampFence.get() != nullptr)
			{
				list->computeEncoder->updateFence(list->timestampFence.get(), ComputeEncoderStages);
			}

			list->computeEncoder->endEncoding();
			list->computeEncoder.reset();
		}

		list->encoderZone.end();
	}

	cmd_list::~cmd_list()
	{
		end_active_encoders(this);
	}

	void begin_encoder_zone(cmd_list * list) AZO_NOEXCEPT
	{
		detail_rhi::tracy_metal4_begin(list->profileZones.context, list->commandBuffer.get(), list->profileZones.top(), list->encoderZone);
	}

	void metal4_cmd_push_profile_zone(void * impl, void * context, const void * location) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (list == nullptr || list->lifecycle != list_lifecycle::eRecording)
		{
			return;
		}

		detail_rhi::push_profile_zone(list->profileZones,
			list->renderEncoder.get() != nullptr,
			context,
			location,
			&detail_rhi::tracy_metal4_retain,
			&detail_rhi::tracy_metal4_release,
			[list]() AZO_NOEXCEPT
			{
				end_active_encoders(list);
			});
	}

	void metal4_cmd_pop_profile_zone(void * impl) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (list == nullptr || list->lifecycle != list_lifecycle::eRecording)
		{
			return;
		}

		detail_rhi::pop_profile_zone(list->profileZones,
			list->renderEncoder.get() != nullptr,
			[list]() AZO_NOEXCEPT
			{
				end_active_encoders(list);
			});
	}

	MTL4::ComputeCommandEncoder * begin_compute(metal4_object * object, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = recording_list_of(object);
		if (list == nullptr)
		{
			return fail_value<MTL4::ComputeCommandEncoder *>(error, error_code::eInvalidState, "command recorded on a list that is not open for recording");
		}

		if (list->renderEncoder.get() == nullptr && list->passScope.open && !list->passScope.sampled)
		{
			list->passScope.sampled = true;
			if (list->passScope.writes.beginQuery != InvalidIndex)
			{
				write_pass_timestamp(list, list->passScope.writes.beginQuery);
			}
		}

		if (list->computeEncoder.get() != nullptr)
		{
			return list->computeEncoder.get();
		}

		if (list->renderEncoder.get() != nullptr)
		{
			return fail_value<MTL4::ComputeCommandEncoder *>(
				error, error_code::eInvalidState, "a transfer or compute command cannot be recorded inside a rendering scope, so record it between passes");
		}

		begin_encoder_zone(list);
		MTL4::ComputeCommandEncoder * encoder = list->commandBuffer->computeCommandEncoder();
		if (encoder == nullptr)
		{
			list->encoderZone.end();
			return fail_value<MTL4::ComputeCommandEncoder *>(error, error_code::eNativeApiError, "Metal 4 compute command encoder creation failed");
		}

		encoder->setArgumentTable(list->argumentTable.get());
		if (list->boundComputePipeline.is_valid())
		{
			const auto * bound = object->owner->computePipelines.resolve(list->boundComputePipeline, true);
			if (bound == nullptr || bound->state.get() == nullptr)
			{
				list->boundComputePipeline = {};
			}
			else
			{
				encoder->setComputePipelineState(bound->state.get());
			}
		}

		list->computeEncoder = NS::RetainPtr(encoder);
		++list->encoderEpoch;
		flush_pending_barrier(list, encoder);

		return encoder;
	}

	void write_pass_timestamp(cmd_list * list, const std::uint32_t query) AZO_NOEXCEPT
	{
		// Stamps written inside one compute encoder read as one instant. A pass stamp goes on the command buffer.
		end_active_encoders(list);
		list->commandBuffer->writeTimestampIntoHeap(list->passHeap.get(), query);
	}

	MTL::GPUAddress write_push_constants(metal4_device * device, cmd_list * list, const void * data, const std::uint32_t size) AZO_NOEXCEPT
	{
		constexpr std::uint64_t alignment = 256;
		constexpr std::uint64_t blockSize = std::uint64_t{ 64 } * 1024;

		const std::uint64_t aligned = align_up(static_cast<std::uint64_t>(size), alignment);

		const bool blockIsFull = list->pushConstantBlocks.empty() || list->pushConstantOffset + aligned > blockSize;
		if (blockIsFull)
		{
			if (aligned > blockSize)
			{
				return 0;
			}

			const std::size_t next = list->pushConstantBlocks.empty() ? 0 : list->pushConstantBlock + 1;
			if (next < list->pushConstantBlocks.size())
			{
				list->pushConstantBlock = next;
			}
			else
			{
				MTL::Buffer * block = device->device->newBuffer(blockSize, MTL::ResourceStorageModeShared);
				if (block == nullptr)
				{
					return 0;
				}

				NS::SharedPtr<MTL::Buffer> owned = NS::TransferPtr(block);
				if (!detail_rhi::try_push_back(list->pushConstantBlocks, owned))
				{
					return 0;
				}

				note_list_allocation(list, owned.get());
				list->pushConstantBlock = list->pushConstantBlocks.size() - 1;
			}

			list->pushConstantOffset = 0;
		}

		MTL::Buffer * block = azo::rhi::detail_rhi::at(list->pushConstantBlocks, list->pushConstantBlock).get();

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic): a mapped buffer is a flat run of bytes.
		std::memcpy(static_cast<std::uint8_t *>(block->contents()) + list->pushConstantOffset, data, size);

		const MTL::GPUAddress address = block->gpuAddress() + list->pushConstantOffset;
		list->pushConstantOffset += aligned;

		return address;
	}

	bool metal4_cmd_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.commandListBegin");
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (list == nullptr || list->commandBuffer.get() == nullptr || list->allocator.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "command list has no command buffer");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		if (list->lifecycle == list_lifecycle::eRecording)
		{
			end_active_encoders(list);
			list->commandBuffer->endCommandBuffer();
		}

		list->allocator->reset();
		list->commandBuffer->beginCommandBuffer(list->allocator.get());

		if (list->residency.get() != nullptr)
		{
			list->commandBuffer->useResidencySet(list->residency.get());
		}

		if (!list->debugName.empty())
		{
			list->commandBuffer->setLabel(NS::String::string(list->debugName.c_str(), NS::UTF8StringEncoding));
		}

		list->keepAlive.clear();
		list->wroteEncoderTimestamps = false;
		list->debugLabelScopes.clear();
		list->pendingProducer	= static_cast<MTL::Stages>(0);
		list->pendingConsumer	= static_cast<MTL::Stages>(0);
		list->pendingVisibility = MTL4::VisibilityOptionNone;

		list->pushConstantBlock	 = 0;
		list->pushConstantOffset = 0;

		list->boundIndexBuffer = 0;
		list->boundPrimitive   = MTL::PrimitiveTypeTriangle;
		list->boundThreadGroup	   = MTL::Size{ 1, 1, 1 };
		list->boundComputePipeline = {};
		list->passScope			   = {};
		list->profileZones.reset();
		list->passHeap.reset();

		if (list->residency.get() != nullptr)
		{
			list->residency->removeAllAllocations();
			for (const NS::SharedPtr<MTL::Buffer> & block : list->pushConstantBlocks)
			{
				list->residency->addAllocation(block.get());
			}

			list->residency->commit();
			list->residency->requestResidency();
		}

		list->lifecycle = list_lifecycle::eRecording;

		return succeed(error);
	}

	bool metal4_cmd_end(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.commandListEnd");
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (list == nullptr || list->commandBuffer.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "command list has no command buffer");
		}

		end_active_encoders(list);
		if (list->passScope.open && list->passScope.sampled && list->passScope.writes.endQuery != InvalidIndex)
		{
			write_pass_timestamp(list, list->passScope.writes.endQuery);
		}

		list->passScope = {};
		list->profileZones.reset();
		list->commandBuffer->endCommandBuffer();

		list->lifecycle = list_lifecycle::eEnded;

		return succeed(error);
	}

	bool metal4_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.barriers");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);

		for (const buffer_barrier & barrier : barriers.buffers)
		{
			const auto * tracked = device->buffers.resolve(barrier.buffer, true);
			if (tracked == nullptr || tracked->buffer.get() == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "buffer barrier with an invalid buffer handle");
			}
		}

		for (const texture_barrier & barrier : barriers.textures)
		{
			const auto * tracked = device->textures.resolve(barrier.texture, true);
			if (tracked == nullptr || tracked->texture.get() == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "texture barrier with an invalid texture handle");
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		flags<stage> before;
		flags<stage> after;

		for (const buffer_barrier & barrier : barriers.buffers)
		{
			const std::uint64_t length			   = resolve_buffer(device, barrier.buffer)->length();
			const detail_rhi::work_verdict verdict = detail_rhi::judge_buffer_range(barrier.offset, barrier.size, length);
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BufferRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			before |= stages_of(barrier.before);
			after |= stages_of(barrier.after);
		}

		for (const texture_barrier & barrier : barriers.textures)
		{
			const MTL::Texture * texture		   = resolve_texture(device, barrier.texture);
			const auto mips						   = static_cast<std::uint32_t>(texture->mipmapLevelCount());
			const detail_rhi::work_verdict verdict = detail_rhi::judge_subresource_range(barrier.range, mips, texture_slices(texture));
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::SubresourceRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			before |= stages_of(barrier.before);
			after |= stages_of(barrier.after);
		}

		for (const memory_barrier & barrier : barriers.memory)
		{
			before |= stages_of(barrier.before);
			after |= stages_of(barrier.after);
		}

		if (before.empty() && after.empty())
		{
			return succeed(error);
		}

		place_barrier(list, stages_for(before), stages_for(after), MTL4::VisibilityOptionDevice);

		return succeed(error);
	}

	bool metal4_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.aliasBarriers");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		for (const alias_barrier & barrier : barriers)
		{
			if ((barrier.beforeBuffer.is_valid() && device->buffers.resolve(barrier.beforeBuffer, true) == nullptr) ||
				(barrier.afterBuffer.is_valid() && device->buffers.resolve(barrier.afterBuffer, true) == nullptr) ||
				(barrier.beforeTexture.is_valid() && device->textures.resolve(barrier.beforeTexture, true) == nullptr) ||
				(barrier.afterTexture.is_valid() && device->textures.resolve(barrier.afterTexture, true) == nullptr))
			{
				return fail(error, error_code::eInvalidHandle, "aliasBarriers with an invalid resource handle");
			}
		}

		cmd_list * list = list_of(object);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (barriers.empty())
		{
			return succeed(error);
		}

		constexpr auto visibility = static_cast<MTL4::VisibilityOptions>(MTL4::VisibilityOptionDevice | MTL4::VisibilityOptionResourceAlias);
		place_barrier(list, MTL::StageAll, MTL::StageAll, visibility);

		return succeed(error);
	}

	bool metal4_cmd_begin_debug_label(void * impl, c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (!object->owner->debugLabels)
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		NS::String * label							  = NS::String::string(name != nullptr ? name : "", NS::UTF8StringEncoding);

		MTL4::CommandEncoder * scope = nullptr;
		if (list->renderEncoder.get() != nullptr)
		{
			scope = list->renderEncoder.get();
		}
		else if (list->computeEncoder.get() != nullptr)
		{
			scope = list->computeEncoder.get();
		}

		if (scope != nullptr)
		{
			scope->pushDebugGroup(label);
		}
		else
		{
			list->commandBuffer->pushDebugGroup(label);
		}

		if (!detail_rhi::try_push_back(list->debugLabelScopes, scope != nullptr ? list->encoderEpoch : DebugScopeCommandBuffer))
		{
			return fail(error, error_code::eOutOfHostMemory, "debug label tracking failed");
		}

		return succeed(error);
	}

	bool metal4_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (!object->owner->debugLabels || list->debugLabelScopes.empty())
		{
			return succeed(error);
		}

		const std::uint64_t opened = list->debugLabelScopes.back();
		list->debugLabelScopes.pop_back();

		if (opened == DebugScopeClosed)
		{
			return succeed(error);
		}

		if (opened != DebugScopeCommandBuffer)
		{
			MTL4::CommandEncoder * live = list->renderEncoder.get() != nullptr ? static_cast<MTL4::CommandEncoder *>(list->renderEncoder.get())
																			   : static_cast<MTL4::CommandEncoder *>(list->computeEncoder.get());
			if (live != nullptr && opened == list->encoderEpoch)
			{
				live->popDebugGroup();
			}

			return succeed(error);
		}

		list->commandBuffer->popDebugGroup();

		return succeed(error);
	}

	bool metal4_cmd_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);

		const auto * tracked = device->computePipelines.resolve(pipeline, HandleAlreadyChecked);
		if (tracked == nullptr || tracked->state.get() == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setComputePipeline names a pipeline this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->setComputePipelineState(tracked->state.get());
		list->boundThreadGroup	   = tracked->threadsPerThreadgroup;
		list->boundComputePipeline = pipeline;

		return succeed(error);
	}

	bool metal4_cmd_dispatch(void * impl, const std::uint32_t x, const std::uint32_t y, const std::uint32_t z, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.dispatch");
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (list == nullptr || !list->boundComputePipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatch without a bound compute pipeline");
		}

		if (x == 0 || y == 0 || z == 0)
		{
			return succeed(error);
		}

		if (begin_compute(object, error) == nullptr)
		{
			return false;
		}

		if (!list->boundComputePipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatch with a compute pipeline that was destroyed after it was bound");
		}

		list->computeEncoder->setArgumentTable(list->argumentTable.get());
		list->computeEncoder->dispatchThreadgroups(MTL::Size::Make(x, y, z), list->boundThreadGroup);

		return succeed(error);
	}

	bool metal4_cmd_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.dispatchIndirect");
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * buffer   = resolve_buffer(device, args);
		if (buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "dispatchIndirect names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (list == nullptr || !list->boundComputePipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatchIndirect without a bound compute pipeline");
		}

		if (begin_compute(object, error) == nullptr)
		{
			return false;
		}

		if (!list->boundComputePipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatchIndirect with a compute pipeline that was destroyed after it was bound");
		}

		list->computeEncoder->dispatchThreadgroups(buffer->gpuAddress() + offset, list->boundThreadGroup);

		return succeed(error);
	}

	bool metal4_cmd_copy_buffer(void * impl, buffer_handle dst, const std::uint64_t dstOffset, buffer_handle src, const std::uint64_t srcOffset,
		const std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.copyBuffer");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;

		MTL::Buffer * destination = resolve_buffer(device, dst);
		MTL::Buffer * source	  = resolve_buffer(device, src);
		if (destination == nullptr || source == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBuffer names a buffer this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->copyFromBuffer(source, srcOffset, destination, dstOffset, size);

		return succeed(error);
	}

	bool metal4_cmd_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.copyBufferToTexture");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;

		MTL::Texture * texture = resolve_texture(device, dst);
		MTL::Buffer * buffer   = resolve_buffer(device, src);
		if (texture == nullptr || buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBufferToTexture names a resource this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const rhi::format format = resolve_texture_format(device, dst);
		if (!detail_rhi::has_linear_layout(format))
		{
			return fail(error, error_code::eUnsupportedFeature, "copyBufferToTexture on a combined depth-stencil format, whose aspects copy separately");
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const std::uint32_t rowTexels	 = region.bufferRowLength != 0 ? region.bufferRowLength : region.textureExtent.width;
			const std::uint32_t imageRows	 = region.bufferImageHeight != 0 ? region.bufferImageHeight : region.textureExtent.height;
			const auto bytesPerRow			 = static_cast<NS::UInteger>(detail_rhi::tight_row_pitch(format, rowTexels));
			const NS::UInteger bytesPerImage = bytesPerRow * detail_rhi::block_rows(format, imageRows);

			encoder->copyFromBuffer(buffer,
				region.bufferOffset,
				bytesPerRow,
				bytesPerImage,
				MTL::Size::Make(region.textureExtent.width, region.textureExtent.height, region.textureExtent.depth),
				texture,
				region.subresource.layer,
				region.subresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.textureOffset.x),
					static_cast<NS::UInteger>(region.textureOffset.y),
					static_cast<NS::UInteger>(region.textureOffset.z)));
		}

		return succeed(error);
	}

	bool metal4_cmd_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.copyTextureToBuffer");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;

		MTL::Buffer * buffer   = resolve_buffer(device, dst);
		MTL::Texture * texture = resolve_texture(device, src);
		if (buffer == nullptr || texture == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTextureToBuffer names a resource this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const rhi::format format = resolve_texture_format(device, src);
		if (!detail_rhi::has_linear_layout(format))
		{
			return fail(error, error_code::eUnsupportedFeature, "copyTextureToBuffer on a combined depth-stencil format, whose aspects copy separately");
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const std::uint32_t rowTexels	 = region.bufferRowLength != 0 ? region.bufferRowLength : region.textureExtent.width;
			const std::uint32_t imageRows	 = region.bufferImageHeight != 0 ? region.bufferImageHeight : region.textureExtent.height;
			const auto bytesPerRow			 = static_cast<NS::UInteger>(detail_rhi::tight_row_pitch(format, rowTexels));
			const NS::UInteger bytesPerImage = bytesPerRow * detail_rhi::block_rows(format, imageRows);

			encoder->copyFromTexture(texture,
				region.subresource.layer,
				region.subresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.textureOffset.x),
					static_cast<NS::UInteger>(region.textureOffset.y),
					static_cast<NS::UInteger>(region.textureOffset.z)),
				MTL::Size::Make(region.textureExtent.width, region.textureExtent.height, region.textureExtent.depth),
				buffer,
				region.bufferOffset,
				bytesPerRow,
				bytesPerImage);
		}

		return succeed(error);
	}

	bool metal4_cmd_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.copyTexture");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;

		MTL::Texture * destination = resolve_texture(device, dst);
		MTL::Texture * source	   = resolve_texture(device, src);
		if (destination == nullptr || source == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTexture names a texture this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			encoder->copyFromTexture(source,
				region.srcSubresource.layer,
				region.srcSubresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.srcOffset.x),
					static_cast<NS::UInteger>(region.srcOffset.y),
					static_cast<NS::UInteger>(region.srcOffset.z)),
				MTL::Size::Make(region.extent.width, region.extent.height, region.extent.depth),
				destination,
				region.dstSubresource.layer,
				region.dstSubresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.dstOffset.x),
					static_cast<NS::UInteger>(region.dstOffset.y),
					static_cast<NS::UInteger>(region.dstOffset.z)));
		}

		return succeed(error);
	}

	bool metal4_cmd_clear_buffer(
		void * impl, buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size, const std::uint32_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.clearBuffer");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * destination = resolve_buffer(device, buffer);
		if (destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearBuffer names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const detail_rhi::buffer_fill fill = detail_rhi::resolve_buffer_fill(offset, size, destination->length());
		if (fill.verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::BufferFillRule);
		}

		if (fill.verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		const std::uint64_t bytes			  = fill.bytes;
		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		const auto byte = static_cast<std::uint8_t>(value & 0xFFu);
		if (value == (static_cast<std::uint32_t>(byte) * 0x01010101u))
		{
			encoder->fillBuffer(destination, NS::Range::Make(offset, bytes), byte);
			return succeed(error);
		}

		NS::SharedPtr<MTL::Buffer> staging = NS::TransferPtr(device->device->newBuffer(bytes, MTL::ResourceStorageModeShared));
		if (staging.get() == nullptr)
		{
			return fail(error, error_code::eOutOfDeviceMemory, "Metal 4 clear staging buffer allocation failed");
		}

		auto * words				  = static_cast<std::uint32_t *>(staging->contents());
		const std::uint64_t wordCount = bytes / detail_rhi::BufferFillWord;
		for (std::uint64_t i = 0; i < wordCount; ++i)
		{
			azo::unchecked_access(words, i) = value;
		}

		note_list_allocation(list, staging.get());

		encoder->copyFromBuffer(staging.get(), 0, destination, offset, bytes);

		if (!detail_rhi::try_push_back(list->keepAlive, staging))
		{
			return fail(error, error_code::eOutOfHostMemory, "clear staging buffer tracking failed");
		}

		return succeed(error);
	}

	bool metal4_cmd_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.clearTexture");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		const metal4_texture_slot * slot = device->textures.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr || slot->texture.get() == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearTexture names a texture this device never created");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (!detail_rhi::clears_as_color(slot->format))
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearFormatRule);
		}

		MTL::Texture * tex = slot->texture.get();

		if (!slot->usage.contains(texture_usage::eColorAttachment))
		{
			return fail(error, error_code::eInvalidArgument, "clearTexture needs a texture usable as a color attachment, which is what Metal clears through");
		}

		const auto textureMips			  = static_cast<std::uint32_t>(tex->mipmapLevelCount());
		const std::uint32_t textureLayers = texture_slices(tex);
		const detail_rhi::work_verdict verdict = detail_rhi::judge_clear_ranges(ranges, textureMips, textureLayers);
		if (verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearRangeRule);
		}

		if (verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		end_active_encoders(list);
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		for (const texture_subresource_range & range : ranges)
		{
			if (detail_rhi::judge_clear_range(range, textureMips, textureLayers) == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const std::uint32_t mipCount   = range.mipCount == AllMips ? textureMips - range.baseMip : range.mipCount;
			const std::uint32_t layerCount = range.layerCount == AllLayers ? textureLayers - range.baseLayer : range.layerCount;

			for (std::uint32_t mip = range.baseMip; mip < range.baseMip + mipCount; ++mip)
			{
				for (std::uint32_t layer = range.baseLayer; layer < range.baseLayer + layerCount; ++layer)
				{
					const NS::SharedPtr<MTL4::RenderPassDescriptor> pass = NS::TransferPtr(MTL4::RenderPassDescriptor::alloc()->init());

					MTL::RenderPassColorAttachmentDescriptor * attachment = pass->colorAttachments()->object(0);
					attachment->setTexture(tex);
					attachment->setLevel(mip);
					attachment->setSlice(layer);
					attachment->setLoadAction(MTL::LoadActionClear);
					attachment->setStoreAction(MTL::StoreActionStore);
					attachment->setClearColor(MTL::ClearColor::Make(color.r, color.g, color.b, color.a));

					begin_encoder_zone(list);
					MTL4::RenderCommandEncoder * encoder = list->commandBuffer->renderCommandEncoder(pass.get());
					if (encoder == nullptr)
					{
						list->encoderZone.end();
						return fail(error, error_code::eNativeApiError, "Metal 4 clear render command encoder creation failed");
					}

					flush_pending_barrier(list, encoder);
					encoder->endEncoding();
					list->encoderZone.end();
				}
			}
		}

		return succeed(error);
	}

	bool metal4_cmd_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.generateMips");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;

		MTL::Texture * tex = resolve_texture(device, texture);
		if (tex == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "generateMips names a texture this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (tex->mipmapLevelCount() <= 1)
		{
			return succeed(error);
		}

		const metal4_texture_slot * slot = device->textures.resolve(texture, HandleAlreadyChecked);
		if (slot != nullptr && (is_compressed_format(slot->format) || is_integer_format(slot->format) || is_depth_format(slot->format)))
		{
			return fail(
				error, error_code::eUnsupportedFeature, "generateMips needs a linear-filterable, renderable format (not block-compressed, integer, or depth)");
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->generateMipmaps(tex);

		return succeed(error);
	}

	bool metal4_cmd_blit(void * impl, texture_handle /*unused*/, texture_handle /*unused*/, std::span<const texture_blit> /*unused*/, filter /*unused*/,
		rhi::error * error) AZO_NOEXCEPT
	{
		AZO_DISCARD(impl);

		return fail(error, error_code::eUnsupportedFeature, "Metal has no scaled blit, so resample through rhi::utils::resampler");
	}

	bool metal4_cmd_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.resolveTexture");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Texture * destination = resolve_texture(device, dst);
		MTL::Texture * source	   = resolve_texture(device, src);
		if (destination == nullptr || source == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveTexture names a texture this device never created");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		end_active_encoders(list);
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		for (const texture_resolve & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const bool wholeSlice = region.srcOffset.x == 0 && region.srcOffset.y == 0 && region.srcOffset.z == 0 && region.dstOffset.x == 0 &&
									region.dstOffset.y == 0 && region.dstOffset.z == 0 &&
									region.extent.width == static_cast<std::uint32_t>(source->width() >> region.srcSubresource.mip) &&
									region.extent.height == static_cast<std::uint32_t>(source->height() >> region.srcSubresource.mip);
			if (!wholeSlice)
			{
				return fail(error, error_code::eUnsupportedFeature, "Metal resolveTexture resolves a whole subresource, not a sub-rectangle");
			}

			const NS::SharedPtr<MTL4::RenderPassDescriptor> pass = NS::TransferPtr(MTL4::RenderPassDescriptor::alloc()->init());

			MTL::RenderPassColorAttachmentDescriptor * attachment = pass->colorAttachments()->object(0);
			attachment->setTexture(source);
			attachment->setLevel(region.srcSubresource.mip);
			attachment->setSlice(region.srcSubresource.layer);
			attachment->setLoadAction(MTL::LoadActionLoad);
			attachment->setStoreAction(MTL::StoreActionMultisampleResolve);
			attachment->setResolveTexture(destination);
			attachment->setResolveLevel(region.dstSubresource.mip);
			attachment->setResolveSlice(region.dstSubresource.layer);

			begin_encoder_zone(list);
			MTL4::RenderCommandEncoder * encoder = list->commandBuffer->renderCommandEncoder(pass.get());
			if (encoder == nullptr)
			{
				list->encoderZone.end();
				return fail(error, error_code::eNativeApiError, "Metal 4 resolve render command encoder creation failed");
			}

			flush_pending_barrier(list, encoder);
			encoder->endEncoding();
			list->encoderZone.end();
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal4

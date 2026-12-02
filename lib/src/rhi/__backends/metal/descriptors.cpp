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

#include "azoth/rhi/resources/descriptors.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/rhi/backend/blocks/command_pool.hpp"
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/native_slot.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLCommandEncoder.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLResource.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::metal
{
	namespace
	{
		void replay_compute_state(metal_device * device, metal_cmd_list * list) AZO_NOEXCEPT;
	} // namespace

	bool ensure_compute_encoder(metal_object * object, rhi::error * error) AZO_NOEXCEPT
	{
		if (object->list == nullptr || object->list->commandBuffer.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "command list has no command buffer");
		}

		if (object->list->renderEncoder.get() != nullptr)
		{
			return fail(error, error_code::eInvalidState, "a compute command cannot be recorded inside a rendering scope, so record it between passes");
		}

		if (object->list->computeEncoder.get() == nullptr)
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			NS::UInteger start = MTL::CounterDontSample;
			NS::UInteger end   = MTL::CounterDontSample;
			if (pass_sample_indices(object->list, start, end))
			{
				const NS::SharedPtr<MTL::ComputePassDescriptor> pass		  = NS::TransferPtr(MTL::ComputePassDescriptor::alloc()->init());
				MTL::ComputePassSampleBufferAttachmentDescriptor * attachment = pass->sampleBufferAttachments()->object(0);
				attachment->setSampleBuffer(object->list->passScope.buffer.get());
				attachment->setStartOfEncoderSampleIndex(start);
				attachment->setEndOfEncoderSampleIndex(end);
				object->list->computeEncoder = NS::RetainPtr(object->list->commandBuffer->computeCommandEncoder(pass.get()));
			}
			else if (const void * location = object->list->profileZones.top(); location != nullptr)
			{
				const NS::SharedPtr<MTL::ComputePassDescriptor> pass = NS::TransferPtr(MTL::ComputePassDescriptor::alloc()->init());
				detail_rhi::tracy_metal_zone zone;
				detail_rhi::tracy_metal_begin_compute(object->list->profileZones.context, pass.get(), location, zone);
				object->list->computeEncoder = NS::RetainPtr(object->list->commandBuffer->computeCommandEncoder(pass.get()));
				zone.end();
			}
			else
			{
				object->list->computeEncoder = NS::RetainPtr(object->list->commandBuffer->computeCommandEncoder());
			}

			++object->list->encoderEpoch;
			consume_alias_wait(object->list, object->list->computeEncoder.get());
			replay_compute_state(object->owner, object->list);
		}

		return succeed(error);
	}

	bool metal_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		const auto * tracked  = device->computePipelines.resolve(pipeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setComputePipeline names a pipeline this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (!ensure_compute_encoder(object, error))
		{
			return false;
		}

		object->list->computeEncoder->setComputePipelineState(tracked->state.get());
		object->list->boundThreadGroup = tracked->threadsPerThreadgroup;
		object->list->compute.pipeline = pipeline;

		return succeed(error);
	}

	namespace
	{
		[[nodiscard]] constexpr std::uint32_t members_for(const descriptor_binding & entry) AZO_NOEXCEPT
		{
			return (entry.type == descriptor_type::eCombinedImageSampler ? 2u : 1u) * std::max(entry.count, 1u);
		}

		[[nodiscard]] constexpr std::uint64_t descriptor_key(const std::uint32_t binding, const std::uint32_t arrayIndex) AZO_NOEXCEPT
		{
			return (static_cast<std::uint64_t>(binding) << 32u) | arrayIndex;
		}

		[[nodiscard]] constexpr std::uint32_t binding_of(const std::uint64_t key) AZO_NOEXCEPT
		{
			return static_cast<std::uint32_t>(key >> 32u);
		}

		[[nodiscard]] bool metal_argument_member_index(
			const metal_descriptor_set_layout & layout, const std::uint32_t binding, std::uint32_t & outMember, std::uint32_t & outCount) AZO_NOEXCEPT
		{
			std::uint32_t member = 0;
			bool found			 = false;
			for (const descriptor_binding & entry : layout.bindings)
			{
				if (entry.binding == binding && !found)
				{
					outMember = member;
					found	  = true;
				}

				member += members_for(entry);
			}

			outCount = member;

			return found;
		}

		[[nodiscard]] constexpr std::uint64_t metal_argument_buffer_bytes(const std::uint32_t memberCount) AZO_NOEXCEPT
		{
			return static_cast<std::uint64_t>(memberCount) * sizeof(std::uint64_t);
		}

		void metal_write_argument_member(const metal_descriptor_set & set, const std::uint32_t member, const std::uint64_t value) AZO_NOEXCEPT
		{
			if (set.argumentBuffer.get() == nullptr)
			{
				return;
			}

			auto * words = static_cast<std::uint64_t *>(set.argumentBuffer->contents());
			if (words != nullptr && metal_argument_buffer_bytes(member + 1) <= set.argumentBuffer->length())
			{
				azo::unchecked_access(words, member) = value;
			}
		}

		void metal_encode_argument(metal_device * device, metal_descriptor_set & set, const std::uint32_t binding, const std::uint32_t element) AZO_NOEXCEPT
		{
			if (set.argumentBuffer.get() == nullptr)
			{
				return;
			}

			const auto * layout = device->descriptorSetLayouts.resolve(set.layout, HandleAlreadyChecked);
			if (layout == nullptr)
			{
				return;
			}

			std::uint32_t member = 0;
			for (const descriptor_binding & entry : layout->bindings)
			{
				const std::uint32_t stride = entry.type == descriptor_type::eCombinedImageSampler ? 2u : 1u;
				if (entry.binding == binding && element < std::max(entry.count, 1u))
				{
					const auto found = set.bindings.find(descriptor_key(entry.binding, element));
					if (found == set.bindings.end())
					{
						return;
					}

					const metal_descriptor & descriptor = found->second;
					const std::uint32_t at				= member + (element * stride);
					if (descriptor.buffer != nullptr)
					{
						metal_write_argument_member(set, at, descriptor.buffer->gpuAddress() + descriptor.offset);
					}
					else if (descriptor.texture != nullptr)
					{
						metal_write_argument_member(set, at, descriptor.texture->gpuResourceID()._impl);
					}
					else if (descriptor.sampler != nullptr)
					{
						metal_write_argument_member(set, at, descriptor.sampler->gpuResourceID()._impl);
					}

					if (entry.type == descriptor_type::eCombinedImageSampler && descriptor.sampler != nullptr)
					{
						metal_write_argument_member(set, at + 1, descriptor.sampler->gpuResourceID()._impl);
					}

					return;
				}

				member += members_for(entry);
			}
		}
	} // namespace

	void apply_descriptor_set(MTL::RenderCommandEncoder * render, MTL::ComputeCommandEncoder * compute, const metal_descriptor_set * tracked,
		const std::uint32_t setIndex, std::span<const dynamic_descriptor_offset> dynamicOffsets) AZO_NOEXCEPT
	{
		const bool graphics = render != nullptr;

		if (tracked->argumentBuffer.get() != nullptr)
		{
			if (render != nullptr)
			{
				render->setVertexBuffer(tracked->argumentBuffer.get(), 0, metal_argument_buffer_index_for_set(setIndex));
				render->setFragmentBuffer(tracked->argumentBuffer.get(), 0, metal_argument_buffer_index_for_set(setIndex));
			}
			else
			{
				compute->setBuffer(tracked->argumentBuffer.get(), 0, metal_argument_buffer_index_for_set(setIndex));
			}

			for (const auto & [key, descriptor] : tracked->bindings)
			{
				const MTL::Resource * resource = descriptor.buffer != nullptr ? static_cast<const MTL::Resource *>(descriptor.buffer)
																			  : static_cast<const MTL::Resource *>(descriptor.texture);
				if (resource == nullptr)
				{
					continue;
				}

				const bool writes = descriptor.type == descriptor_type::eTextureUAV || descriptor.type == descriptor_type::eBufferUAV ||
									descriptor.type == descriptor_type::eStorageBuffer || descriptor.type == descriptor_type::eDynamicStorageBuffer ||
									descriptor.type == descriptor_type::eTexelBufferUAV;

				const MTL::ResourceUsage usage = writes ? MTL::ResourceUsageRead | MTL::ResourceUsageWrite : MTL::ResourceUsageRead;
				if (render != nullptr)
				{
					render->useResource(resource, usage, MTL::RenderStageVertex | MTL::RenderStageFragment);
				}
				else
				{
					compute->useResource(resource, usage);
				}
			}

			return;
		}

		for (const auto & [key, descriptor] : tracked->bindings)
		{
			const std::uint32_t binding = binding_of(key);

			std::uint64_t bufferOffset = descriptor.offset;
			for (const dynamic_descriptor_offset & dynamic : dynamicOffsets)
			{
				if (dynamic.binding == binding)
				{
					bufferOffset += dynamic.offset;
				}
			}

			if (descriptor.buffer != nullptr)
			{
				if (graphics)
				{
					render->setVertexBuffer(descriptor.buffer, bufferOffset, binding);
					render->setFragmentBuffer(descriptor.buffer, bufferOffset, binding);
				}
				else
				{
					compute->setBuffer(descriptor.buffer, bufferOffset, binding);
				}
			}

			if (descriptor.texture != nullptr)
			{
				if (graphics)
				{
					render->setVertexTexture(descriptor.texture, binding);
					render->setFragmentTexture(descriptor.texture, binding);
				}
				else
				{
					compute->setTexture(descriptor.texture, binding);
				}
			}

			if (descriptor.sampler != nullptr)
			{
				if (graphics)
				{
					render->setVertexSamplerState(descriptor.sampler, binding);
					render->setFragmentSamplerState(descriptor.sampler, binding);
				}
				else
				{
					compute->setSamplerState(descriptor.sampler, binding);
				}
			}
		}
	}

	namespace
	{
		[[nodiscard]] bool record_compute_set(metal_compute_state & state, const std::uint32_t setIndex, const descriptor_set_handle set,
			const std::span<const dynamic_descriptor_offset> dynamicOffsets) AZO_NOEXCEPT
		{
			auto bound = std::ranges::find(state.sets, setIndex, &metal_bound_set::index);
			if (bound == state.sets.end())
			{
				if (!detail_rhi::try_push_back(state.sets, metal_bound_set{ .index = setIndex }))
				{
					return false;
				}

				bound = state.sets.end() - 1;
			}

			bound->dynamicOffsets.clear();
			if (!detail_rhi::try_reserve(bound->dynamicOffsets, dynamicOffsets.size()))
			{
				bound->set = {};

				return false;
			}

			for (const dynamic_descriptor_offset & dynamic : dynamicOffsets)
			{
				bound->dynamicOffsets.push_back(dynamic);
			}

			bound->set	 = set;
			bound->order = state.nextOrder++;

			return true;
		}

		void replay_compute_state(metal_device * device, metal_cmd_list * list) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.metal.replayComputeState");
			metal_compute_state & state			 = list->compute;
			MTL::ComputeCommandEncoder * compute = list->computeEncoder.get();

			if (state.pipeline.is_valid())
			{
				const auto * pipeline = device->computePipelines.resolve(state.pipeline, true);
				if (pipeline == nullptr || pipeline->state.get() == nullptr)
				{
					state.pipeline = {};
				}
				else
				{
					compute->setComputePipelineState(pipeline->state.get());
				}
			}

			std::ranges::sort(state.sets, {}, &metal_bound_set::order);

			bool pushed = state.pushConstants.empty();
			for (const metal_bound_set & bound : state.sets)
			{
				if (!pushed && state.pushConstantsOrder < bound.order)
				{
					compute->setBytes(state.pushConstants.data(), state.pushConstants.size(), MetalPushConstantIndex);
					pushed = true;
				}

				if (const auto * tracked = device->descriptorSets.resolve(bound.set, true); tracked != nullptr)
				{
					apply_descriptor_set(nullptr, compute, tracked, bound.index, bound.dynamicOffsets);
				}
			}

			if (!pushed)
			{
				compute->setBytes(state.pushConstants.data(), state.pushConstants.size(), MetalPushConstantIndex);
			}
		}
	} // namespace

	bool record_compute_push_constants(metal_cmd_list * list, const void * data, const std::uint32_t size) AZO_NOEXCEPT
	{
		metal_compute_state & state = list->compute;

		state.pushConstants.clear();
		if (!detail_rhi::try_reserve(state.pushConstants, size))
		{
			return false;
		}

		state.pushConstants.resize(size);
		std::memcpy(state.pushConstants.data(), data, size);
		state.pushConstantsOrder = state.nextOrder++;

		return true;
	}

	bool metal_bind_descriptor_set(void * impl, [[maybe_unused]] pipeline_layout_handle layout, const std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.bindDescriptorSet");

		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;

		const auto * tracked = device->descriptorSets.resolve(set, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "bindDescriptorSet names a set this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		const bool graphics = object->list != nullptr && object->list->renderEncoder.get() != nullptr;
		if (!graphics && !ensure_compute_encoder(object, error))
		{
			return false;
		}

		MTL::RenderCommandEncoder * render	 = graphics ? object->list->renderEncoder.get() : nullptr;
		MTL::ComputeCommandEncoder * compute = graphics ? nullptr : object->list->computeEncoder.get();
		if (render == nullptr && compute == nullptr)
		{
			return fail(error, error_code::eInvalidState, "bindDescriptorSet outside a render or compute scope");
		}

		if (!graphics && !record_compute_set(object->list->compute, setIndex, set, dynamicOffsets))
		{
			return fail(error, error_code::eOutOfHostMemory, "the compute set binding could not be recorded");
		}

		apply_descriptor_set(render, compute, tracked, setIndex, dynamicOffsets);

		return succeed(error);
	}

	bool metal_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.updateDescriptorsBuffer");

		auto * device = static_cast<metal_device *>(impl);
		for (const descriptor_write_buffer & write : writes)
		{
			auto * set = device->descriptorSets.resolve(write.set, HandleAlreadyChecked);
			if (set == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a set this device never created");
			}

			MTL::Buffer * buffer = resolve_buffer(device, write.buffer);
			if (buffer == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a buffer this device never created");
			}

			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = metal_descriptor{
				.type	= write.type,
				.buffer = buffer,
				.offset = write.offset,
			};
			metal_encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	bool metal_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.updateDescriptorsTexture");

		auto * device = static_cast<metal_device *>(impl);
		for (const descriptor_write_texture & write : writes)
		{
			auto * set = device->descriptorSets.resolve(write.set, HandleAlreadyChecked);
			if (set == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a set this device never created");
			}

			metal_descriptor descriptor{ .type = write.type };
			descriptor.texture = resolve_texture_view(device, write.view);
			if (write.sampler.is_valid())
			{
				const auto * sampler = device->samplers.resolve(write.sampler, HandleAlreadyChecked);
				descriptor.sampler	 = sampler != nullptr ? sampler->get() : nullptr;
			}

			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = descriptor;
			metal_encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	bool metal_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.updateDescriptorsSampler");

		auto * device = static_cast<metal_device *>(impl);
		for (const descriptor_write_sampler & write : writes)
		{
			auto * set = device->descriptorSets.resolve(write.set, HandleAlreadyChecked);
			if (set == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a set this device never created");
			}

			const auto * sampler										   = device->samplers.resolve(write.sampler, HandleAlreadyChecked);
			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = metal_descriptor{
				.type	 = descriptor_type::eSampler,
				.sampler = sampler != nullptr ? sampler->get() : nullptr,
			};
			metal_encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	bool metal_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.dispatch");
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (object->list == nullptr || !object->list->compute.pipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatch without a bound compute pipeline");
		}

		if (groupCountX == 0 || groupCountY == 0 || groupCountZ == 0)
		{
			return succeed(error);
		}

		if (!ensure_compute_encoder(object, error))
		{
			return false;
		}

		if (!object->list->compute.pipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatch with a compute pipeline that was destroyed after it was bound");
		}

		object->list->computeEncoder->dispatchThreadgroups(MTL::Size::Make(groupCountX, groupCountY, groupCountZ), object->list->boundThreadGroup);

		return succeed(error);
	}

	bool metal_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.dispatchIndirect");
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		MTL::Buffer * indirect = resolve_buffer(device, args);
		if (indirect == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "dispatchIndirect names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (object->list == nullptr || !object->list->compute.pipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatchIndirect without a bound compute pipeline");
		}

		if (!ensure_compute_encoder(object, error))
		{
			return false;
		}

		if (!object->list->compute.pipeline.is_valid())
		{
			return fail(error, error_code::eInvalidState, "dispatchIndirect with a compute pipeline that was destroyed after it was bound");
		}

		object->list->computeEncoder->dispatchThreadgroups(indirect, offset, object->list->boundThreadGroup);

		return succeed(error);
	}

	void * metal_create_descriptor_arena(void * impl, [[maybe_unused]] const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createDescriptorArena");

		void * arena = alloc_object(static_cast<metal_device *>(impl), publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>());
		if (arena == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal descriptor arena allocation failed");
		}

		return return_value(arena, error);
	}

	void * metal_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createCommandPool");

		auto * device = static_cast<metal_device *>(impl);

		void * pool = alloc_object(device, publishing_object<published<command_pool_api, &command_pool_block>>(), desc.queueType);
		if (pool == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool allocation failed");
		}

		std::unique_ptr<metal_cmd_pool> record{ new (std::nothrow) metal_cmd_pool() };
		if (record == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool allocation failed");
		}

		metal_cmd_pool * raw = record.get();

		if (!detail_rhi::try_push_back(device->cmdPools, std::move(record)))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool tracking failed");
		}

		static_cast<metal_object *>(pool)->pool = raw;

		return return_value(pool, error);
	}

	void * metal_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device = static_cast<metal_device *>(impl);
		if (index >= queue_count_for_type(device->caps, type))
		{
			return fail_value<void *>(error, error_code::eInvalidArgument, "queue index is out of range for the requested queue type");
		}

		void * queue = alloc_object(device, publishing_object<published<queue_api, &queue_block>>(), type);
		if (queue == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal queue allocation failed");
		}

		return return_value(queue, error);
	}

	descriptor_set_handle metal_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.descriptorArena.allocate");

		auto * arena		  = static_cast<metal_object *>(impl);
		metal_device * device = arena->owner;
		if (!resolves(device, desc.layout))
		{
			return fail_value<descriptor_set_handle>(error, error_code::eInvalidHandle, "descriptor set allocated from an invalid or stale layout handle");
		}

		NS::SharedPtr<MTL::Buffer> argumentBuffer;
		if (device->caps.bindingTier >= binding_tier::eUnbounded)
		{
			const auto * setLayout	   = device->descriptorSetLayouts.resolve(desc.layout, HandleAlreadyChecked);
			std::uint32_t memberCount  = 0;
			std::uint32_t ignoredIndex = 0;
			if (setLayout != nullptr)
			{
				AZO_DISCARD(metal_argument_member_index(*setLayout, ~0u, ignoredIndex, memberCount));
			}

			if (memberCount > 0)
			{
				MTL::Buffer * raw = device->device->newBuffer(metal_argument_buffer_bytes(memberCount), MTL::ResourceStorageModeShared);
				if (raw == nullptr)
				{
					return fail_value<descriptor_set_handle>(error, error_code::eOutOfDeviceMemory, "Metal descriptor set argument buffer allocation failed");
				}

				set_metal_label(raw, desc.debugName);
				argumentBuffer = NS::TransferPtr(raw);
				std::memset(argumentBuffer->contents(), 0, argumentBuffer->length());
			}
		}

		const MTL::Buffer * const argument = argumentBuffer.get();
		metal_descriptor_set set
		{
			.bindings		= {},
			.arena			= arena,
			.epoch			= arena->arenaEpoch.load(std::memory_order_acquire),
			.layout			= desc.layout,
			.argumentBuffer = std::move(argumentBuffer),
		};

		const descriptor_set_handle handle = device->ledger_for(resource_type::eDescriptorSet).store_admitted(device->descriptorSets, std::move(set), argument);
		if (!handle.is_valid())
		{
			return fail_value<descriptor_set_handle>(error, error_code::eOutOfHostMemory, "Metal descriptor set tracking failed");
		}

		return return_value(handle, error);
	}

	bool metal_arena_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.descriptorArena.reset");

		auto * arena		  = static_cast<metal_object *>(impl);
		metal_device * device = arena->owner;

		const std::uint64_t bumped = arena->arenaEpoch.fetch_add(1, std::memory_order_release) + 1;

		residency_ledger & ledger = device->ledger_for(resource_type::eDescriptorSet);
		const commit_stamp after  = device->retireClock.committed();
		device->descriptorSets.for_each_live(
			[&](metal_descriptor_set & set)
			{
				if (set.arena == arena && set.epoch < bumped)
				{
					device->pendingRetire.fetch_add(1, std::memory_order_relaxed);

					// A moved-from set keeps its arena and epoch. retire_if below still matches it.
					ledger.defer(set, set.admitted, safeAfter, after);
				}
			});

		device->descriptorSets.retire_if(
			[arena, bumped](const metal_descriptor_set & set)
			{
				return set.arena == arena && set.epoch < bumped;
			});

		metal_drain_retired(device, resource_type::eDescriptorSet);

		return succeed(error);
	}

} // namespace azo::rhi::metal

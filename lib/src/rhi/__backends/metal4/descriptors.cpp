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
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/native_slot.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLGPUAddress.hpp>
#include <Metal/MTLResource.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::metal4
{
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
			const metal4_descriptor_set_layout & layout, const std::uint32_t binding, std::uint32_t & outMember, std::uint32_t & outCount) AZO_NOEXCEPT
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

		void write_argument_member(const metal4_descriptor_set & set, const std::uint32_t member, const std::uint64_t value) AZO_NOEXCEPT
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

		void encode_argument(metal4_device * device, metal4_descriptor_set & set, const std::uint32_t binding, const std::uint32_t element) AZO_NOEXCEPT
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

					const metal4_descriptor & descriptor = found->second;
					const std::uint32_t at				 = member + (element * stride);
					if (descriptor.buffer != nullptr)
					{
						write_argument_member(set, at, descriptor.buffer->gpuAddress() + descriptor.offset);
					}
					else if (descriptor.texture != nullptr)
					{
						write_argument_member(set, at, descriptor.texture->gpuResourceID()._impl);
					}
					else if (descriptor.sampler != nullptr)
					{
						write_argument_member(set, at, descriptor.sampler->gpuResourceID()._impl);
					}

					if (entry.type == descriptor_type::eCombinedImageSampler && descriptor.sampler != nullptr)
					{
						write_argument_member(set, at + 1, descriptor.sampler->gpuResourceID()._impl);
					}

					return;
				}

				member += members_for(entry);
			}
		}
	} // namespace

	bool metal4_cmd_bind_descriptor_set(void * impl, pipeline_layout_handle /*unused*/, const std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.bindDescriptorSet");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		const auto * tracked   = device->descriptorSets.resolve(set, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "bindDescriptorSet names a set this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->argumentTable.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "command list has no argument table");
		}

		if (tracked->argumentBuffer.get() == nullptr)
		{
			return fail(error, error_code::eUnsupportedFeature, "this device has no argument buffers, which the Metal 4 backend binds sets through");
		}

		AZO_DISCARD(dynamicOffsets);

		list->argumentTable->setAddress(tracked->argumentBuffer->gpuAddress(), metal_argument_buffer_index_for_set(setIndex));

		return succeed(error);
	}

	bool metal4_cmd_push_constants(void * impl, pipeline_layout_handle /*unused*/, flags<shader_stage> /*unused*/, const std::uint32_t offset,
		const std::uint32_t size, const void * data, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.pushConstants");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->argumentTable.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "command list has no argument table");
		}

		if (data == nullptr || size == 0)
		{
			return succeed(error);
		}

		if (offset != 0)
		{
			return fail(error, error_code::eUnsupportedFeature, "the Metal 4 backend writes a push constant range whole, so a non-zero offset is refused");
		}

		const MTL::GPUAddress address = write_push_constants(device, list, data, size);
		if (address == 0)
		{
			return fail(error, error_code::eOutOfDeviceMemory, "push constant storage could not be allocated");
		}

		list->argumentTable->setAddress(address, MetalPushConstantIndex);

		return succeed(error);
	}

	bool metal4_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.updateDescriptorsBuffer");

		auto * device = static_cast<metal4_device *>(impl);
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

			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = metal4_descriptor{
				.type	= write.type,
				.buffer = buffer,
				.offset = write.offset,
			};
			encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	bool metal4_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.updateDescriptorsTexture");

		auto * device = static_cast<metal4_device *>(impl);
		for (const descriptor_write_texture & write : writes)
		{
			auto * set = device->descriptorSets.resolve(write.set, HandleAlreadyChecked);
			if (set == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a set this device never created");
			}

			metal4_descriptor descriptor{ .type = write.type };
			descriptor.texture = resolve_texture_view(device, write.view);
			if (write.sampler.is_valid())
			{
				const auto * sampler = device->samplers.resolve(write.sampler, HandleAlreadyChecked);
				descriptor.sampler	 = sampler != nullptr ? sampler->get() : nullptr;
			}

			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = descriptor;
			encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	bool metal4_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.updateDescriptorsSampler");

		auto * device = static_cast<metal4_device *>(impl);
		for (const descriptor_write_sampler & write : writes)
		{
			auto * set = device->descriptorSets.resolve(write.set, HandleAlreadyChecked);
			if (set == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "descriptor write names a set this device never created");
			}

			const auto * sampler										   = device->samplers.resolve(write.sampler, HandleAlreadyChecked);
			set->bindings[descriptor_key(write.binding, write.arrayIndex)] = metal4_descriptor{
				.type	 = descriptor_type::eSampler,
				.sampler = sampler != nullptr ? sampler->get() : nullptr,
			};
			encode_argument(device, *set, write.binding, write.arrayIndex);
		}

		return succeed(error);
	}

	void * metal4_create_descriptor_arena(void * impl, [[maybe_unused]] const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createDescriptorArena");

		void * arena = alloc_object(static_cast<metal4_device *>(impl), publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>());
		if (arena == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal descriptor arena allocation failed");
		}

		return return_value(arena, error);
	}

	void * metal4_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createCommandPool");

		auto * device = static_cast<metal4_device *>(impl);

		void * pool = alloc_object(device, publishing_object<published<command_pool_api, &command_pool_block>>(), desc.queueType);
		if (pool == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool allocation failed");
		}

		std::unique_ptr<cmd_pool> record{ new (std::nothrow) cmd_pool() };
		if (record == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool allocation failed");
		}

		cmd_pool * raw = record.get();

		if (!detail_rhi::try_push_back(device->cmdPools, std::move(record)))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command pool tracking failed");
		}

		static_cast<metal4_object *>(pool)->pool = raw;

		return return_value(pool, error);
	}

	void * metal4_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device = static_cast<metal4_device *>(impl);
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

	descriptor_set_handle metal4_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.descriptorArena.allocate");

		auto * arena		   = static_cast<metal4_object *>(impl);
		metal4_device * device = arena->owner;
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
		metal4_descriptor_set set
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

	bool metal4_arena_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.descriptorArena.reset");

		auto * arena		   = static_cast<metal4_object *>(impl);
		metal4_device * device = arena->owner;

		const std::uint64_t bumped = arena->arenaEpoch.fetch_add(1, std::memory_order_release) + 1;

		residency_ledger & ledger = device->ledger_for(resource_type::eDescriptorSet);
		const commit_stamp after  = device->retireClock.committed();
		device->descriptorSets.for_each_live(
			[&](metal4_descriptor_set & set)
			{
				if (set.arena == arena && set.epoch < bumped)
				{
					device->pendingRetire.fetch_add(1, std::memory_order_relaxed);
					// A moved-from set keeps its arena and epoch. retire_if below still matches it.
					ledger.defer(set, set.admitted, safeAfter, after);
				}
			});

		device->descriptorSets.retire_if(
			[arena, bumped](const metal4_descriptor_set & set)
			{
				return set.arena == arena && set.epoch < bumped;
			});

		metal4_drain_retired(device, resource_type::eDescriptorSet);

		return succeed(error);
	}

} // namespace azo::rhi::metal4

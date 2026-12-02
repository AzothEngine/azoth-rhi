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
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/small_vector.hpp"

#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/layouts.hpp"
#include "vulkan/vulkan.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::vulkan
{
	[[nodiscard]] vk::DescriptorType map_descriptor_type(descriptor_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case descriptor_type::eSampler:				  return vk::DescriptorType::eSampler;
		case descriptor_type::eCombinedImageSampler:  return vk::DescriptorType::eCombinedImageSampler;
		case descriptor_type::eTextureSRV:			  return vk::DescriptorType::eSampledImage;
		case descriptor_type::eTextureUAV:			  return vk::DescriptorType::eStorageImage;
		case descriptor_type::eBufferSRV:
		case descriptor_type::eBufferUAV:
		case descriptor_type::eStorageBuffer:		  return vk::DescriptorType::eStorageBuffer;
		case descriptor_type::eDynamicUniformBuffer:  return vk::DescriptorType::eUniformBufferDynamic;
		case descriptor_type::eDynamicStorageBuffer:  return vk::DescriptorType::eStorageBufferDynamic;
		case descriptor_type::eTexelBufferSRV:		  return vk::DescriptorType::eUniformTexelBuffer;
		case descriptor_type::eTexelBufferUAV:		  return vk::DescriptorType::eStorageTexelBuffer;
		case descriptor_type::eAccelerationStructure: return vk::DescriptorType::eAccelerationStructureKHR;
		case descriptor_type::eUniformBuffer:		  break;
		}

		return vk::DescriptorType::eUniformBuffer;
	}

	[[nodiscard]] vk::DescriptorSetLayout resolve_descriptor_set_layout(const vulkan_device * device, descriptor_set_layout_handle handle) AZO_NOEXCEPT
	{
		const descriptor_set_layout_slot * slot = device->descriptorSetLayoutSlots.resolve(handle, HandleAlreadyChecked);

		return slot != nullptr ? slot->layout : vk::DescriptorSetLayout{};
	}

	[[nodiscard]] vk::Sampler resolve_sampler(const vulkan_device * device, sampler_handle handle) AZO_NOEXCEPT
	{
		const sampler_slot * slot = device->samplerSlots.resolve(handle, HandleAlreadyChecked);

		return slot != nullptr ? slot->sampler : vk::Sampler{};
	}

	[[nodiscard]] vk::DescriptorSet resolve_descriptor_set(const vulkan_device * device, descriptor_set_handle handle) AZO_NOEXCEPT
	{
		const descriptor_set_slot * const slot = device->descriptorSetSlots.resolve(handle, true);

		return slot != nullptr ? slot->set : vk::DescriptorSet{};
	}

	descriptor_set_layout_handle vulkan_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createDescriptorSetLayout");
		auto * device = static_cast<vulkan_device *>(impl);
		azo::vector<vk::DescriptorSetLayoutBinding> bindings;
		azo::vector<vk::DescriptorBindingFlags> bindingFlags;
		if (!detail_rhi::try_reserve(bindings, desc.bindings.size()) || !detail_rhi::try_reserve(bindingFlags, desc.bindings.size()))
		{
			return fail_value<descriptor_set_layout_handle>(
				error, error_code::eOutOfHostMemory, "Vulkan descriptor set layout binding storage allocation failed");
		}

		azo::vector<vk::Sampler> immutableSamplers;
		std::size_t immutableTotal = 0;
		for (const descriptor_binding & b : desc.bindings)
		{
			immutableTotal += b.immutableSamplers.size();
		}

		if (!detail_rhi::try_reserve(immutableSamplers, immutableTotal))
		{
			return fail_value<descriptor_set_layout_handle>(error, error_code::eOutOfHostMemory, "Vulkan immutable sampler storage allocation failed");
		}

		bool anyBindingFlags = false;
		for (const descriptor_binding & b : desc.bindings)
		{
			const vk::Sampler * immutable = nullptr;
			if (!b.immutableSamplers.empty())
			{
				if (b.immutableSamplers.size() != b.count)
				{
					return fail_value<descriptor_set_layout_handle>(
						error, error_code::eInvalidArgument, "a binding's immutable sampler list must hold exactly count entries");
				}

				const std::size_t start = immutableSamplers.size();

				for (const sampler_handle sampler : b.immutableSamplers)
				{
					const sampler_slot * slot = device->samplerSlots.resolve(sampler, HandleAlreadyChecked);
					if (slot == nullptr)
					{
						return fail_value<descriptor_set_layout_handle>(
							error, error_code::eInvalidHandle, "a binding names an immutable sampler this device never created");
					}

					immutableSamplers.push_back(slot->sampler);
				}

				immutable = std::span(immutableSamplers).subspan(start, b.count).data();
			}

			bindings.emplace_back(b.binding, map_descriptor_type(b.type), b.count, map_shader_stages(b.stages), immutable);

			vk::DescriptorBindingFlags f{};
			if (b.flags.contains(descriptor_binding_flag::ePartiallyBound) || b.flags.contains(descriptor_binding_flag::eBindless))
			{
				f |= vk::DescriptorBindingFlagBits::ePartiallyBound;
			}

			if (b.flags.contains(descriptor_binding_flag::eVariableDescriptorCount))
			{
				f |= vk::DescriptorBindingFlagBits::eVariableDescriptorCount;
			}

			if (b.flags.contains(descriptor_binding_flag::eUpdateAfterBind))
			{
				f |= vk::DescriptorBindingFlagBits::eUpdateAfterBind;
			}

			bindingFlags.push_back(f);
			anyBindingFlags = anyBindingFlags || static_cast<bool>(f);
		}

		vk::DescriptorSetLayoutCreateInfo layoutInfo({}, bindings);
		vk::DescriptorSetLayoutBindingFlagsCreateInfo flagsInfo;
		if (anyBindingFlags)
		{
			flagsInfo.setBindingFlags(bindingFlags);
			layoutInfo.pNext = &flagsInfo;
			for (const vk::DescriptorBindingFlags & bf : bindingFlags)
			{
				if (bf & vk::DescriptorBindingFlagBits::eUpdateAfterBind)
				{
					layoutInfo.flags |= vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool;
					break;
				}
			}
		}

		const auto created = device->device.createDescriptorSetLayout(layoutInfo, nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native_value<descriptor_set_layout_handle>(error, "Vulkan descriptor set layout creation failed", created.result);
		}

		descriptor_set_layout_slot slot{ .layout = created.value };
		slot.bindings.assign(desc.bindings.data(), desc.bindings.data() + desc.bindings.size());
		for (descriptor_binding & kept : slot.bindings)
		{
			kept.immutableSamplers = {};
		}

		const descriptor_set_layout_handle handle = device->descriptorSetLayoutSlots.store(std::move(slot));
		if (!handle.is_valid())
		{
			device->device.destroyDescriptorSetLayout(created.value, nullptr, device->dispatch);
			return fail_value<descriptor_set_layout_handle>(error, error_code::eOutOfHostMemory, "Vulkan descriptor set layout handle tracking failed");
		}

		return return_value(handle, error);
	}

	void * vulkan_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createDescriptorArena");
		auto * device				= static_cast<vulkan_device *>(impl);
		const std::uint32_t perType = desc.maxDescriptors > 0 ? desc.maxDescriptors : 1;
		const azo::array<vk::DescriptorPoolSize, 10> poolSizes
		{
			{
				{ vk::DescriptorType::eUniformBuffer, perType },
				{ vk::DescriptorType::eStorageBuffer, perType },
				{ vk::DescriptorType::eSampledImage, perType },
				{ vk::DescriptorType::eStorageImage, perType },
				{ vk::DescriptorType::eSampler, perType },
				{ vk::DescriptorType::eCombinedImageSampler, perType },
				{ vk::DescriptorType::eUniformBufferDynamic, perType },
				{ vk::DescriptorType::eStorageBufferDynamic, perType },
				{ vk::DescriptorType::eUniformTexelBuffer, perType },
				{ vk::DescriptorType::eStorageTexelBuffer, perType },
			},
		};
		const std::uint32_t maxSets = desc.maxSets > 0 ? desc.maxSets : 1;

		vk::DescriptorPoolCreateFlags poolFlags{};
		if (device->caps.supportsUpdateAfterBind)
		{
			poolFlags |= vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind;
		}

		const auto created = device->device.createDescriptorPool(vk::DescriptorPoolCreateInfo(poolFlags, maxSets, poolSizes), nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native_value<void *>(error, "Vulkan descriptor arena creation failed", created.result);
		}

		std::unique_ptr<vulkan_descriptor_arena> arena{ new (std::nothrow) vulkan_descriptor_arena() };
		if (arena == nullptr)
		{
			device->device.destroyDescriptorPool(created.value, nullptr, device->dispatch);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan descriptor arena allocation failed");
		}

		arena->object = publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>();
		arena->owner  = device;
		arena->pool	  = created.value;

		vulkan_descriptor_arena * raw = arena.get();

		if (!detail_rhi::try_push_back(device->descriptorArenas, std::move(arena)))
		{
			device->device.destroyDescriptorPool(created.value, nullptr, device->dispatch);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan descriptor arena allocation failed");
		}

		return return_value(static_cast<void *>(raw), error);
	}

	descriptor_set_handle vulkan_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.descriptorArena.allocate");
		auto * arena						 = static_cast<vulkan_descriptor_arena *>(impl);
		vulkan_device * device				 = arena->owner;
		const vk::DescriptorSetLayout layout = resolve_descriptor_set_layout(device, desc.layout);
		if (!layout)
		{
			return fail_value<descriptor_set_handle>(error, error_code::eInvalidHandle, "descriptor set allocation with an invalid layout handle");
		}

		const vk::DescriptorSetAllocateInfo info(arena->pool, layout);
		vk::DescriptorSet set;
		const vk::Result allocated = device->device.allocateDescriptorSets(&info, &set, device->dispatch);

		if (allocated != vk::Result::eSuccess)
		{
			return fail_value<descriptor_set_handle>(error, error_code::eOutOfHostMemory, "Vulkan descriptor set allocation failed");
		}

		const descriptor_set_handle handle = device->descriptorSetSlots.store(descriptor_set_slot{
			.set	= set,
			.arena	= arena,
			.layout = desc.layout,
		});
		if (!handle.is_valid())
		{
			return fail_value<descriptor_set_handle>(error, error_code::eOutOfHostMemory, "Vulkan descriptor set handle tracking failed");
		}

		return return_value(handle, error);
	}

	bool vulkan_arena_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.descriptorArena.reset");
		auto * arena = static_cast<vulkan_descriptor_arena *>(impl);
		if (const vk::Result reset = arena->owner->device.resetDescriptorPool(arena->pool, {}, arena->owner->dispatch); reset != vk::Result::eSuccess)
		{
			return fail_native(error, "Vulkan descriptor pool reset failed", reset);
		}

		AZO_DISCARD(arena->owner->descriptorSetSlots.retire_if(
			[arena](const descriptor_set_slot & slot) AZO_NOEXCEPT
			{
				return slot.arena == arena;
			}));

		return succeed(error);
	}

	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT
	{
		static const descriptor_arena_api block
		{
			.allocate = &vulkan_arena_allocate,
			.reset	  = &vulkan_arena_reset,
		};

		return block;
	}

	bool vulkan_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.updateDescriptorsBuffer");
		auto * device = static_cast<vulkan_device *>(impl);
		azo::small_vector<vk::DescriptorBufferInfo, 8> bufferInfos;
		bufferInfos.reserve(writes.size());

		azo::small_vector<vk::WriteDescriptorSet, 8> vkWrites;
		vkWrites.reserve(writes.size());

		for (const descriptor_write_buffer & w : writes)
		{
			const vk::DescriptorSet set = resolve_descriptor_set(device, w.set);
			buffer_slot * buffer		= resolve_buffer(device, w.buffer);
			if (!set || buffer == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsBuffer with an invalid set or buffer handle");
			}

			bufferInfos.emplace_back(vk::Buffer(buffer->buffer), w.offset, w.range);
			vkWrites.emplace_back(set, w.binding, w.arrayIndex, 1, map_descriptor_type(w.type), nullptr, &bufferInfos.back());
		}

		device->device.updateDescriptorSets(vkWrites, {}, device->dispatch);

		return succeed(error);
	}

	bool vulkan_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.updateDescriptorsTexture");
		auto * device = static_cast<vulkan_device *>(impl);
		azo::small_vector<vk::DescriptorImageInfo, 8> imageInfos;
		imageInfos.reserve(writes.size());

		azo::small_vector<vk::WriteDescriptorSet, 8> vkWrites;
		vkWrites.reserve(writes.size());

		for (const descriptor_write_texture & w : writes)
		{
			const vk::DescriptorSet set = resolve_descriptor_set(device, w.set);
			const vk::ImageView view	= resolve_texture_view(device, w.view);
			if (!set || !view)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsTexture with an invalid set or view handle");
			}

			const vk::Sampler sampler = w.sampler.is_valid() ? resolve_sampler(device, w.sampler) : vk::Sampler{};
			imageInfos.emplace_back(sampler, view, layout_for_use(w.expectedUse, device->unifiedImageLayouts));
			vkWrites.emplace_back(set, w.binding, w.arrayIndex, 1, map_descriptor_type(w.type), &imageInfos.back());
		}

		device->device.updateDescriptorSets(vkWrites, {}, device->dispatch);

		return succeed(error);
	}

	bool vulkan_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.updateDescriptorsSampler");
		auto * device = static_cast<vulkan_device *>(impl);
		azo::small_vector<vk::DescriptorImageInfo, 8> imageInfos;
		imageInfos.reserve(writes.size());

		azo::small_vector<vk::WriteDescriptorSet, 8> vkWrites;
		vkWrites.reserve(writes.size());

		for (const descriptor_write_sampler & w : writes)
		{
			const vk::DescriptorSet set = resolve_descriptor_set(device, w.set);
			const vk::Sampler sampler	= resolve_sampler(device, w.sampler);
			if (!set || !sampler)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsSampler with an invalid set or sampler handle");
			}

			imageInfos.emplace_back(sampler, vk::ImageView{}, vk::ImageLayout::eUndefined);
			vkWrites.emplace_back(set, w.binding, w.arrayIndex, 1, vk::DescriptorType::eSampler, &imageInfos.back());
		}

		device->device.updateDescriptorSets(vkWrites, {}, device->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_bind_descriptor_set(void * impl, pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list						  = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device			  = list->owner;
		const vk::PipelineLayout vkLayout = resolve_pipeline_layout(device, layout);
		const vk::DescriptorSet vkSet	  = resolve_descriptor_set(device, set);
		if (!vkLayout || !vkSet)
		{
			return fail(error, error_code::eInvalidHandle, "bindDescriptorSet with an invalid layout or set handle");
		}

		const descriptor_set_slot * const slot = device->descriptorSetSlots.resolve(set, HandleAlreadyChecked);
		const descriptor_set_layout_slot * const setLayout =
			slot != nullptr ? device->descriptorSetLayoutSlots.resolve(slot->layout, HandleAlreadyChecked) : nullptr;
		if (setLayout == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "bindDescriptorSet cannot resolve the layout the set was allocated from");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		azo::small_vector<const descriptor_binding *, 4> dynamics;
		for (const descriptor_binding & entry : setLayout->bindings)
		{
			if (entry.type == descriptor_type::eDynamicUniformBuffer || entry.type == descriptor_type::eDynamicStorageBuffer)
			{
				dynamics.push_back(&entry);
			}
		}

		std::ranges::sort(dynamics,
			[](const descriptor_binding * lhs, const descriptor_binding * rhs) AZO_NOEXCEPT
			{
				return lhs->binding < rhs->binding;
			});

		azo::small_vector<std::uint32_t, 8> offsets;
		for (const descriptor_binding * dynamic : dynamics)
		{
			for (std::uint32_t element = 0; element < dynamic->count; ++element)
			{
				std::uint32_t chosen = 0;
				for (const dynamic_descriptor_offset & offset : dynamicOffsets)
				{
					if (offset.binding == dynamic->binding && offset.arrayIndex == element)
					{
						if (offset.offset > std::numeric_limits<std::uint32_t>::max())
						{
							return fail(error, error_code::eInvalidArgument, "a dynamic descriptor offset does not fit the 32 bits Vulkan binds it in");
						}

						chosen = static_cast<std::uint32_t>(offset.offset);
						break;
					}
				}

				offsets.push_back(chosen);
			}
		}

		list->buffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, vkLayout, setIndex, vkSet, offsets, device->dispatch);
		list->buffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, vkLayout, setIndex, vkSet, offsets, device->dispatch);

		return succeed(error);
	}

} // namespace azo::rhi::vulkan

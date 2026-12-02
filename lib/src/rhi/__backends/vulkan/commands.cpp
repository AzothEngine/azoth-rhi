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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/small_vector.hpp"

#include "__backends/vulkan/barrier_tables.hpp"
#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/layouts.hpp"

#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::vulkan
{
	namespace
	{
		const backend_object * command_list_object() AZO_NOEXCEPT;
	} // namespace

	void * vulkan_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createCommandPool");
		auto * device = static_cast<vulkan_device *>(impl);

		vk::CommandPoolCreateFlags flags{};
		if (desc.transient)
		{
			flags |= vk::CommandPoolCreateFlagBits::eTransient;
		}

		const bool perListReset = desc.reuse == list_reuse::ePerListReset;
		if (perListReset)
		{
			flags |= vk::CommandPoolCreateFlagBits::eResetCommandBuffer;
		}

		std::unique_ptr<vulkan_command_pool> commandPool{ new (std::nothrow) vulkan_command_pool() };
		if (commandPool == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan command pool allocation failed");
		}

		commandPool->object				   = publishing_object<published<command_pool_api, &command_pool_block>>();
		commandPool->owner				   = device;
		commandPool->family				   = queue_family_for_type(device, desc.queueType);
		commandPool->resetsIndividualLists = perListReset;

		const auto created = device->device.createCommandPool(vk::CommandPoolCreateInfo(flags, commandPool->family), nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native_value<void *>(error, "Vulkan command pool creation failed", created.result);
		}

		commandPool->pool = created.value;

		vulkan_command_pool * raw = commandPool.get();

		if (!detail_rhi::try_push_back(device->commandPools, std::move(commandPool)))
		{
			device->device.destroyCommandPool(created.value, nullptr, device->dispatch);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan command pool allocation failed");
		}

		return return_value(raw, error);
	}

	void * vulkan_command_pool_allocate(void * impl, [[maybe_unused]] c_string debugName, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.commandPool.allocate");
		auto * commandPool	   = static_cast<vulkan_command_pool *>(impl);
		vulkan_device * device = commandPool->owner;

		sweep_retired_command_buffers(commandPool);

		if (commandPool->handedOut < commandPool->lists.size())
		{
			vulkan_command_list * recycled = azo::rhi::detail_rhi::at(commandPool->lists, commandPool->handedOut);
			++commandPool->handedOut;
			return return_value(recycled, error);
		}

		const vk::CommandBufferAllocateInfo allocateInfo(commandPool->pool, vk::CommandBufferLevel::ePrimary, 1);
		vk::CommandBuffer buffer;
		const vk::Result allocated = device->device.allocateCommandBuffers(&allocateInfo, &buffer, device->dispatch);

		if (allocated != vk::Result::eSuccess)
		{
			return fail_native_value<void *>(error, "Vulkan command buffer allocation failed", allocated);
		}

		std::unique_ptr<vulkan_command_list> list{ new (std::nothrow) vulkan_command_list() };
		if (list == nullptr)
		{
			device->device.freeCommandBuffers(commandPool->pool, buffer, device->dispatch);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan command list allocation failed");
		}

		list->object = command_list_object();
		list->owner	 = device;
		list->pool	 = commandPool;
		list->buffer = buffer;
		list->family = commandPool->family;

		vulkan_command_list * raw = list.get();

		if (!detail_rhi::try_push_back(device->commandLists, std::move(list)))
		{
			device->device.freeCommandBuffers(commandPool->pool, buffer, device->dispatch);
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan command list allocation failed");
		}

		if (!detail_rhi::try_push_back(commandPool->lists, raw))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan command list allocation failed");
		}

		++commandPool->handedOut;

		return return_value(raw, error);
	}

	namespace
	{
		const void * vulkan_command_list_query_interface(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			const auto * list = static_cast<const vulkan_command_list *>(object);

			if ((id == interface_traits<query_command_api>::Id || id == interface_traits<pass_timestamp_api>::Id) &&
				!list->owner->caps.supportsTimestampQueries)
			{
				return nullptr;
			}

			if (id == interface_traits<indirect_count_api>::Id && !list->owner->caps.supportsIndirectCount)
			{
				return nullptr;
			}

			return query_published<published<render_command_api, &render_command_block>,
				published<aliasing_command_api, &aliasing_command_block>,
				published<query_command_api, &query_command_block>,
				published<pass_timestamp_api, &pass_timestamp_block>,
				published<indirect_api, &indirect_block>,
				published<indirect_count_api, &indirect_count_block>,
				published<native_escape_api, &native_escape_block>>(object, id, minVersion);
		}

		const backend_object * command_list_object() AZO_NOEXCEPT
		{
			static constexpr backend_object object{ .queryInterface = &vulkan_command_list_query_interface };

			return &object;
		}
	} // namespace

	bool vulkan_command_pool_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.commandPool.reset");
		auto * commandPool = static_cast<vulkan_command_pool *>(impl);

		const azo::array retirePoint
		{
			timeline_point{
				.timeline = safeAfter.timeline,
				.value	  = safeAfter.value,
			},
		};

		// A reached safeAfter means this pool's work is done even if the backend signal lags.
		const bool callerProvedIdle = safeAfter.value != 0 && caller_signal_reached(commandPool->owner, retirePoint);

		// The pool cannot reset while any of its buffers are pending, including retired buffers.
		// https://docs.vulkan.org/spec/latest/chapters/cmdbuffers.html#VUID-vkResetCommandPool-commandPool-00040
		for (const vulkan_command_list * list : commandPool->lists)
		{
			if (!callerProvedIdle && list_still_running(list))
			{
				return fail(error, error_code::eInvalidState, ResetOfPoolWithRunningList);
			}
		}

		for (const retired_command_buffer & entry : commandPool->retired)
		{
			if (!callerProvedIdle && submission_still_running(commandPool->owner, entry.submitTimeline, entry.submitValue, entry.callerSignals))
			{
				return fail(error, error_code::eInvalidState, ResetOfPoolWithRunningList);
			}
		}

		for (const vk::Framebuffer framebuffer : commandPool->framebuffers)
		{
			if (framebuffer)
			{
				commandPool->owner->device.destroyFramebuffer(framebuffer, nullptr, commandPool->owner->dispatch);
			}
		}

		commandPool->framebuffers.clear();

		sweep_retired_command_buffers(commandPool);

		// Mark first. A failed reset must not leave the list submittable.
		for (vulkan_command_list * list : commandPool->lists)
		{
			list->lifecycle		 = list_lifecycle::eFresh;
			list->rendering		 = false;
			list->passScope		 = {};
			list->submitTimeline = NoSubmitTimeline;
			list->submitValue	 = 0;
			list->callerSignals.clear();
		}

		if (const vk::Result reset = commandPool->owner->device.resetCommandPool(commandPool->pool, {}, commandPool->owner->dispatch);
			reset != vk::Result::eSuccess)
		{
			return fail_native(error, "Vulkan command pool reset failed", reset);
		}

		commandPool->handedOut = 0;

		return succeed(error);
	}

	namespace
	{
		// Pending buffers cannot be freed, so the pool retains them until completion.
		// https://docs.vulkan.org/spec/latest/chapters/cmdbuffers.html#VUID-vkFreeCommandBuffers-pCommandBuffers-00047
		bool retire_and_replace_buffer(vulkan_command_list * list, const bool running, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.retireAndReplaceBuffer");
			vulkan_command_pool * pool = list->pool;
			vulkan_device * device	   = list->owner;

			if (pool == nullptr)
			{
				return fail(error, error_code::eInvalidState, "command list has no pool to take a fresh buffer from");
			}

			const vk::CommandBufferAllocateInfo info(pool->pool, vk::CommandBufferLevel::ePrimary, 1);
			vk::CommandBuffer replacement;
			if (const vk::Result allocated = device->device.allocateCommandBuffers(&info, &replacement, device->dispatch); allocated != vk::Result::eSuccess)
			{
				return fail_native(error, "vkAllocateCommandBuffers failed replacing a used command buffer", allocated);
			}

			const vk::CommandBuffer retiring = list->buffer;
			if (running)
			{
				retired_command_buffer entry{};
				entry.buffer		 = retiring;
				entry.submitTimeline = list->submitTimeline;
				entry.submitValue	 = list->submitValue;

				if (!detail_rhi::try_push_back(pool->retired, std::move(entry)))
				{
					device->device.freeCommandBuffers(pool->pool, 1, &replacement, device->dispatch);
					return fail(error, error_code::eOutOfHostMemory, "could not park a command buffer that is still executing");
				}

				pool->retired.back().callerSignals = std::move(list->callerSignals);
			}
			else
			{
				device->device.freeCommandBuffers(pool->pool, 1, &retiring, device->dispatch);
			}

			list->buffer = replacement;

			return true;
		}
	} // namespace

	bool vulkan_command_list_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.commandListBegin");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;

		sweep_retired_command_buffers(list->pool);

		// Only a pool carrying eResetCommandBuffer may reset a begun buffer in place.
		const bool used	   = list->lifecycle != list_lifecycle::eFresh;
		const bool running = list_still_running(list);

		// Vulkan forbids beginning a pending buffer. The backend also replaces a buffer still recording.
		// https://docs.vulkan.org/spec/latest/chapters/cmdbuffers.html#VUID-vkBeginCommandBuffer-commandBuffer-00049
		const bool resetHere = list->pool != nullptr && list->pool->resetsIndividualLists && !running && list->lifecycle != list_lifecycle::eRecording;
		if ((used && !resetHere) && (!retire_and_replace_buffer(list, running, error)))

		{
			return false;
		}

		if (const vk::Result began = list->buffer.begin(vk::CommandBufferBeginInfo(), device->dispatch); began != vk::Result::eSuccess)
		{
			return fail_native(error, "vkBeginCommandBuffer failed", began);
		}

		list->lifecycle		 = list_lifecycle::eRecording;
		list->rendering		 = false;
		list->passScope		 = {};
		list->submitTimeline = NoSubmitTimeline;
		list->submitValue	 = 0;
		list->callerSignals.clear();

		return succeed(error);
	}

	bool vulkan_command_list_end(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.commandListEnd");
		auto * list = static_cast<vulkan_command_list *>(impl);

		if (const vk::Result ended = list->buffer.end(list->owner->dispatch); ended != vk::Result::eSuccess)
		{
			return fail_native(error, "vkEndCommandBuffer failed", ended);
		}

		list->lifecycle = list_lifecycle::eEnded;
		list->rendering = false;

		return succeed(error);
	}

	bool vulkan_cmd_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		float originY = viewport.y;
		float height  = viewport.height;
		if (get_clip_space() == clip_space_convention::eYUp)
		{
			originY = viewport.y + viewport.height;
			height	= -viewport.height;
		}

		list->buffer.setViewport(0, vk::Viewport(viewport.x, originY, viewport.width, height, viewport.minDepth, viewport.maxDepth), list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.setScissor(0, vk::Rect2D(vk::Offset2D(scissor.x, scissor.y), vk::Extent2D(scissor.width, scissor.height)), list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.copyBuffer");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;

		buffer_slot * srcSlot = resolve_buffer(device, src);
		buffer_slot * dstSlot = resolve_buffer(device, dst);
		if (srcSlot == nullptr || dstSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		list->buffer.copyBuffer(vk::Buffer(srcSlot->buffer), vk::Buffer(dstSlot->buffer), vk::BufferCopy(srcOffset, dstOffset, size), device->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_reset_query_pool(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.resetQueryPool");
		auto * list = static_cast<vulkan_command_list *>(impl);

		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resetQueryPool with an invalid query pool handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (firstQuery > slot->queryCount || queryCount > slot->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resetQueryPool runs past the end of the pool");
		}

		list->buffer.resetQueryPool(slot->pool, firstQuery, queryCount, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.setPassTimestamps");

		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		return set_pass_timestamps_by_writes(list->passScope,
			writes,
			sampled,
			[impl, error](const query_pool_handle pool, const std::uint32_t query) AZO_NOEXCEPT
			{
				return vulkan_cmd_write_timestamp(impl, pool, query, stage::eAllCommands, error);
			});
	}

	bool vulkan_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);

		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "writeTimestamp with an invalid query pool handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "writeTimestamp names a query past the end of the pool");
		}

		if (!is_one_timestamp_stage(stage))
		{
			return fail(error, error_code::eInvalidArgument, "writeTimestamp takes a single stage and this mask names more than one");
		}

		const vk::PipelineStageFlagBits2 stageBit = timestamp_stage(stage);
		if (list->owner->coreVk13)
		{
			list->buffer.writeTimestamp2(stageBit, slot->pool, query, list->owner->dispatch);
		}
		else
		{
			list->buffer.writeTimestamp2KHR(stageBit, slot->pool, query, list->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_cmd_begin_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);

		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "beginQuery with an invalid query pool handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "beginQuery names a query past the end of the pool");
		}

		list->buffer.beginQuery(slot->pool, query, vk::QueryControlFlags{}, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_end_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);

		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "endQuery with an invalid query pool handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "endQuery names a query past the end of the pool");
		}

		list->buffer.endQuery(slot->pool, query, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.resolveQueryData");
		auto * list = static_cast<vulkan_command_list *>(impl);

		query_pool_slot * poolSlot = resolve_query_pool(list->owner, pool);
		buffer_slot * dstSlot	   = resolve_buffer(list->owner, dst);
		if (poolSlot == nullptr || dstSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveQueryData with an invalid query pool or buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (firstQuery > poolSlot->queryCount || queryCount > poolSlot->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resolveQueryData runs past the end of the pool");
		}

		list->buffer.copyQueryPoolResults(poolSlot->pool,
			firstQuery,
			queryCount,
			vk::Buffer(dstSlot->buffer),
			dstOffset,
			sizeof(std::uint64_t),
			vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWait,
			list->owner->dispatch);

		return succeed(error);
	}

	[[nodiscard]] std::array<float, 4> unpack_label_color(std::uint32_t color) AZO_NOEXCEPT
	{
		return {
			static_cast<float>((color >> 24) & 0xFFu) / 255.0f,
			static_cast<float>((color >> 16) & 0xFFu) / 255.0f,
			static_cast<float>((color >> 8) & 0xFFu) / 255.0f,
			static_cast<float>(color & 0xFFu) / 255.0f,
		};
	}

	bool vulkan_cmd_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list->owner->debugUtils && list->owner->debugLabels)
		{
			list->buffer.beginDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT(name != nullptr ? name : "", unpack_label_color(color)), list->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list->owner->debugUtils && list->owner->debugLabels)
		{
			list->buffer.endDebugUtilsLabelEXT(list->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_cmd_begin_native_mutation(void * impl, graphics_api_id api, const native_mutation_desc & /*unused*/, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native mutation API does not match the device backend");
		}

		if (!list_takes(static_cast<vulkan_command_list *>(impl), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

	bool vulkan_cmd_end_native_mutation(void * impl, const native_mutation_desc & /*unused*/, rhi::error * error) AZO_NOEXCEPT
	{
		if (!list_takes(static_cast<vulkan_command_list *>(impl), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

	bool vulkan_queue_begin_debug_label(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		auto * queue = static_cast<vulkan_queue *>(impl);
		if (queue->owner->debugUtils && queue->owner->debugLabels)
		{
			queue->queue.beginDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT(name != nullptr ? name : "", unpack_label_color(color)), queue->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_queue_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		auto * queue = static_cast<vulkan_queue *>(impl);
		if (queue->owner->debugUtils && queue->owner->debugLabels)
		{
			queue->queue.endDebugUtilsLabelEXT(queue->owner->dispatch);
		}

		return succeed(error);
	}

	namespace
	{
		struct ownership_families final
		{
			std::uint32_t src = VK_QUEUE_FAMILY_IGNORED;
			std::uint32_t dst = VK_QUEUE_FAMILY_IGNORED;
		};

		[[nodiscard]] ownership_families families_for(const vulkan_command_list * list, const queue_ownership & ownership) AZO_NOEXCEPT
		{
			const std::uint32_t here = list->family;

			switch (ownership.op)
			{
			case ownership_op::eRelease:
			{
				const std::uint32_t there = list->owner->family_for_type(ownership.counterpart);
				return here == there ? ownership_families{}
									 : ownership_families{
										   .src = here,
										   .dst = there,
									   };
			}
			case ownership_op::eAcquire:
			{
				const std::uint32_t there = list->owner->family_for_type(ownership.counterpart);
				return here == there ? ownership_families{}
									 : ownership_families{
										   .src = there,
										   .dst = here,
									   };
			}
			case ownership_op::eReleaseToExternal:
				return {
					.src = here,
					.dst = VK_QUEUE_FAMILY_EXTERNAL,
				};
			case ownership_op::eAcquireFromExternal:
				return {
					.src = VK_QUEUE_FAMILY_EXTERNAL,
					.dst = here,
				};
			case ownership_op::eNone: break;
			}

			return {};
		}
	} // namespace

	bool vulkan_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.barriers");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;

		for (const buffer_barrier & b : barriers.buffers)
		{
			if (resolve_buffer(device, b.buffer) == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "buffer barrier with an invalid buffer handle");
			}
		}

		for (const texture_barrier & b : barriers.textures)
		{
			const texture_slot * const slot = device->textureSlots.resolve(b.texture, HandleAlreadyChecked);
			if (slot == nullptr || slot->image == VK_NULL_HANDLE)
			{
				return fail(error, error_code::eInvalidHandle, "texture barrier with an invalid texture handle");
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		azo::small_vector<vk::MemoryBarrier2, 4> memoryBarriers;
		azo::small_vector<vk::BufferMemoryBarrier2, 8> bufferBarriers;
		azo::small_vector<vk::ImageMemoryBarrier2, 8> imageBarriers;
		if (!detail_rhi::try_reserve(memoryBarriers, barriers.memory.size()) || !detail_rhi::try_reserve(bufferBarriers, barriers.buffers.size()) ||
			!detail_rhi::try_reserve(imageBarriers, barriers.textures.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan barrier recording allocation failed");
		}

		for (const memory_barrier & b : barriers.memory)
		{
			memoryBarriers.emplace_back(map_barrier_stages(b.before.stages, b.before.use),
				map_barrier_access(b.before.use),
				map_barrier_stages(b.after.stages, b.after.use),
				map_barrier_access(b.after.use));
		}

		for (const buffer_barrier & b : barriers.buffers)
		{
			const buffer_slot * slot = resolve_buffer(device, b.buffer);

			const detail_rhi::work_verdict verdict = detail_rhi::judge_buffer_range(b.offset, b.size, slot->size);
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BufferRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const ownership_families families = families_for(list, b.ownership);

			bufferBarriers.emplace_back(map_barrier_stages(b.before.stages, b.before.use),
				map_barrier_access(b.before.use),
				map_barrier_stages(b.after.stages, b.after.use),
				map_barrier_access(b.after.use),
				families.src,
				families.dst,
				vk::Buffer(slot->buffer),
				b.offset,
				b.size);
		}

		for (const texture_barrier & b : barriers.textures)
		{
			const texture_slot * const slot = device->textureSlots.resolve(b.texture, HandleAlreadyChecked);

			const detail_rhi::work_verdict verdict = detail_rhi::judge_subresource_range(b.range, slot->mipLevels, slot->arrayLayers);
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::SubresourceRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const vk::Image image{ slot->image };
			const ownership_families families = families_for(list, b.ownership);

			imageBarriers.emplace_back(map_barrier_stages(b.before.stages, b.before.use),
				map_barrier_access(b.before.use),
				map_barrier_stages(b.after.stages, b.after.use),
				map_barrier_access(b.after.use),
				layout_for_use(b.before.use, device->unifiedImageLayouts),
				layout_for_use(b.after.use, device->unifiedImageLayouts),
				families.src,
				families.dst,
				image,
				map_subresource_range(b.range));
		}

		vk::DependencyInfo depInfo;
		depInfo.setMemoryBarriers(memoryBarriers);
		depInfo.setBufferMemoryBarriers(bufferBarriers);
		depInfo.setImageMemoryBarriers(imageBarriers);
		if (list->owner->coreVk13)
		{
			list->buffer.pipelineBarrier2(depInfo, list->owner->dispatch);
		}
		else
		{
			list->buffer.pipelineBarrier2KHR(depInfo, list->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.aliasBarriers");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;
		const auto liveBuffer  = [device](const buffer_handle handle) AZO_NOEXCEPT
		{
			return !handle.is_valid() || device->bufferSlots.resolve(handle, true) != nullptr;
		};

		const auto liveTexture = [device](const texture_handle handle) AZO_NOEXCEPT
		{
			return !handle.is_valid() || device->textureSlots.resolve(handle, true) != nullptr;
		};

		for (const alias_barrier & barrier : barriers)
		{
			if (!liveBuffer(barrier.beforeBuffer) || !liveBuffer(barrier.afterBuffer) || !liveTexture(barrier.beforeTexture) ||
				!liveTexture(barrier.afterTexture))
			{
				return fail(error, error_code::eInvalidHandle, "aliasBarriers with an invalid resource handle");
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (barriers.empty())
		{
			return succeed(error);
		}

		const vk::MemoryBarrier2 memory(vk::PipelineStageFlagBits2::eAllCommands,
			vk::AccessFlagBits2::eMemoryWrite,
			vk::PipelineStageFlagBits2::eAllCommands,
			vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite);
		vk::DependencyInfo depInfo;
		depInfo.setMemoryBarriers(memory);
		if (list->owner->coreVk13)
		{
			list->buffer.pipelineBarrier2(depInfo, list->owner->dispatch);
		}
		else
		{
			list->buffer.pipelineBarrier2KHR(depInfo, list->owner->dispatch);
		}

		return succeed(error);
	}

	bool vulkan_cmd_begin_render_pass_scope(vulkan_command_list * list, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.beginRenderPassScope");
		vulkan_device * device = list->owner;

		render_pass_key key;
		if (desc.colors.size() > key.colors.size())
		{
			return fail(error, error_code::eInvalidArgument, "rendering scope exceeds the maximum color attachment count");
		}

		key.colorCount = static_cast<std::uint32_t>(desc.colors.size());

		azo::small_vector<vk::ImageView, 9> views;
		azo::small_vector<vk::ClearValue, 9> clears;
		if (!detail_rhi::try_reserve(views, desc.colors.size() + 1) || !detail_rhi::try_reserve(clears, desc.colors.size() + 1))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan rendering attachment allocation failed");
		}

		for (std::size_t i = 0; i < desc.colors.size(); ++i)
		{
			const rendering_attachment & a = azo::rhi::detail_rhi::at(desc.colors, i);
			const texture_view_slot * slot = resolve_texture_view_slot(device, a.view);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering color attachment with an invalid view handle");
			}

			azo::rhi::detail_rhi::at(key.colors, i) = render_pass_attachment_key{
				.format	 = slot->format,
				.samples = slot->samples,
				.loadOp	 = map_load_op(a.load),
				.storeOp = map_store_op(a.store),
				.layout	 = layout_for_use(a.state.use, device->unifiedImageLayouts),
			};

			views.push_back(slot->view);
			clears.emplace_back(vk::ClearColorValue(std::array<float, 4>{ a.clearColor.r, a.clearColor.g, a.clearColor.b, a.clearColor.a }));
		}

		if (desc.depthStencil != nullptr)
		{
			const texture_view_slot * slot = resolve_texture_view_slot(device, desc.depthStencil->view);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering depth attachment with an invalid view handle");
			}

			key.hasDepth = true;
			key.depth	 = render_pass_attachment_key{
				.format	 = slot->format,
				.samples = slot->samples,
				.loadOp	 = map_load_op(desc.depthStencil->load),
				.storeOp = map_store_op(desc.depthStencil->store),
				.layout	 = layout_for_use(desc.depthStencil->state.use, device->unifiedImageLayouts),
			};

			views.push_back(slot->view);
			clears.emplace_back(vk::ClearDepthStencilValue(desc.depthStencil->clearDepthStencil.depth, desc.depthStencil->clearDepthStencil.stencil));
		}

		vk::Result renderPassResult		= vk::Result::eSuccess;
		const vk::RenderPass renderPass = get_or_create_render_pass(device, list->pool->renderPasses, key, renderPassResult);
		if (!renderPass)
		{
			return fail_native(error, "Vulkan render pass creation failed", renderPassResult);
		}

		vk::FramebufferCreateInfo fbInfo;
		fbInfo.renderPass = renderPass;
		fbInfo.setAttachments(views);
		fbInfo.width  = desc.x + desc.width;
		fbInfo.height = desc.y + desc.height;
		fbInfo.layers = desc.layers;

		const auto created = device->device.createFramebuffer(fbInfo, nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native(error, "Vulkan framebuffer creation failed", created.result);
		}

		if (!detail_rhi::try_push_back(list->pool->framebuffers, created.value))
		{
			device->device.destroyFramebuffer(created.value, nullptr, device->dispatch);
			return fail(error, error_code::eOutOfHostMemory, "Vulkan rendering attachment allocation failed");
		}

		vk::RenderPassBeginInfo beginInfo;
		beginInfo.renderPass  = renderPass;
		beginInfo.framebuffer = created.value;
		beginInfo.renderArea =
			vk::Rect2D(vk::Offset2D(static_cast<std::int32_t>(desc.x), static_cast<std::int32_t>(desc.y)), vk::Extent2D(desc.width, desc.height));
		beginInfo.setClearValues(clears);

		list->buffer.beginRenderPass(beginInfo, vk::SubpassContents::eInline, list->owner->dispatch);
		list->rendering = true;

		return succeed(error);
	}

	namespace
	{
		bool begin_rendering_timestamps(vulkan_command_list * list, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			list->pendingEndTimestamp = vk::QueryPool{};

			if (desc.timestamps == nullptr)
			{
				return succeed(error);
			}

			query_pool_slot * slot = resolve_query_pool(list->owner, desc.timestamps->pool);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering timestamp writes name a query pool this device never created");
			}

			if ((desc.timestamps->beginQuery != InvalidIndex && desc.timestamps->beginQuery >= slot->queryCount) ||
				(desc.timestamps->endQuery != InvalidIndex && desc.timestamps->endQuery >= slot->queryCount))
			{
				return fail(error, error_code::eInvalidArgument, "rendering timestamp writes name a query past the end of the pool");
			}

			if (desc.timestamps->beginQuery != InvalidIndex)
			{
				const vk::PipelineStageFlags2 stage = vk::PipelineStageFlagBits2::eTopOfPipe;
				if (list->owner->coreVk13)
				{
					list->buffer.writeTimestamp2(stage, slot->pool, desc.timestamps->beginQuery, list->owner->dispatch);
				}
				else
				{
					list->buffer.writeTimestamp2KHR(stage, slot->pool, desc.timestamps->beginQuery, list->owner->dispatch);
				}
			}

			if (desc.timestamps->endQuery != InvalidIndex)
			{
				list->pendingEndTimestamp	   = slot->pool;
				list->pendingEndTimestampQuery = desc.timestamps->endQuery;
			}

			return succeed(error);
		}
	} // namespace

	bool vulkan_cmd_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.beginRendering");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;

		if (desc.timestamps != nullptr && resolve_query_pool(device, desc.timestamps->pool) == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "rendering timestamp writes name a query pool this device never created");
		}

		for (const rendering_attachment & a : desc.colors)
		{
			if (!resolve_texture_view(device, a.view))
			{
				return fail(error, error_code::eInvalidHandle, "rendering color attachment with an invalid view handle");
			}
		}

		if (desc.depthStencil != nullptr && resolve_texture_view_slot(device, desc.depthStencil->view) == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "rendering depth attachment with an invalid view handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (!begin_rendering_timestamps(list, desc, error))
		{
			return false;
		}

		if (!device->dynamicRendering)
		{
			return vulkan_cmd_begin_render_pass_scope(list, desc, error);
		}

		azo::small_vector<vk::RenderingAttachmentInfo, 8> colorAttachments;
		if (!detail_rhi::try_reserve(colorAttachments, desc.colors.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan rendering attachment allocation failed");
		}

		for (const rendering_attachment & a : desc.colors)
		{
			const vk::ImageView view = resolve_texture_view(device, a.view);
			if (!view)
			{
				return fail(error, error_code::eInvalidHandle, "rendering color attachment with an invalid view handle");
			}

			vk::RenderingAttachmentInfo info;
			info.imageView	 = view;
			info.imageLayout = layout_for_use(a.state.use, device->unifiedImageLayouts);
			info.loadOp		 = map_load_op(a.load);
			info.storeOp	 = map_store_op(a.store);
			info.clearValue	 = vk::ClearValue(vk::ClearColorValue(std::array<float, 4>{ a.clearColor.r, a.clearColor.g, a.clearColor.b, a.clearColor.a }));
			colorAttachments.push_back(info);
		}

		vk::RenderingAttachmentInfo depthAttachment;
		vk::RenderingAttachmentInfo stencilAttachment;
		const bool hasDepth = desc.depthStencil != nullptr;
		bool hasStencil		= false;
		if (hasDepth)
		{
			const texture_view_slot * slot = resolve_texture_view_slot(device, desc.depthStencil->view);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering depth attachment with an invalid view handle");
			}

			const vk::ImageView view = slot->view;

			depthAttachment.imageView	= view;
			depthAttachment.imageLayout = layout_for_use(desc.depthStencil->state.use, device->unifiedImageLayouts);
			depthAttachment.loadOp		= map_load_op(desc.depthStencil->load);
			depthAttachment.storeOp		= map_store_op(desc.depthStencil->store);
			depthAttachment.clearValue =
				vk::ClearValue(vk::ClearDepthStencilValue(desc.depthStencil->clearDepthStencil.depth, desc.depthStencil->clearDepthStencil.stencil));

			hasStencil = slot->format == vk::Format::eD24UnormS8Uint || slot->format == vk::Format::eD32SfloatS8Uint;
			if (hasStencil)
			{
				stencilAttachment = depthAttachment;
			}
		}

		vk::RenderingInfo renderingInfo;
		renderingInfo.renderArea =
			vk::Rect2D(vk::Offset2D(static_cast<std::int32_t>(desc.x), static_cast<std::int32_t>(desc.y)), vk::Extent2D(desc.width, desc.height));
		renderingInfo.layerCount = desc.layers;
		renderingInfo.setColorAttachments(colorAttachments);

		if (hasDepth)
		{
			renderingInfo.setPDepthAttachment(&depthAttachment);
		}

		if (hasStencil)
		{
			renderingInfo.setPStencilAttachment(&stencilAttachment);
		}

		if (list->owner->coreVk13)
		{
			list->buffer.beginRendering(renderingInfo, list->owner->dispatch);
		}
		else
		{
			list->buffer.beginRenderingKHR(renderingInfo, list->owner->dispatch);
		}

		list->rendering = true;

		return succeed(error);
	}

	bool vulkan_cmd_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.endRendering");
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (!list->owner->dynamicRendering)
		{
			list->buffer.endRenderPass(list->owner->dispatch);
		}
		else if (list->owner->coreVk13)
		{
			list->buffer.endRendering(list->owner->dispatch);
		}
		else
		{
			list->buffer.endRenderingKHR(list->owner->dispatch);
		}

		if (list->pendingEndTimestamp)
		{
			const vk::PipelineStageFlags2 stage = vk::PipelineStageFlagBits2::eBottomOfPipe;
			if (list->owner->coreVk13)
			{
				list->buffer.writeTimestamp2(stage, list->pendingEndTimestamp, list->pendingEndTimestampQuery, list->owner->dispatch);
			}
			else
			{
				list->buffer.writeTimestamp2KHR(stage, list->pendingEndTimestamp, list->pendingEndTimestampQuery, list->owner->dispatch);
			}

			list->pendingEndTimestamp = vk::QueryPool{};
		}

		list->rendering = false;

		return succeed(error);
	}

	bool vulkan_cmd_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					  = static_cast<vulkan_command_list *>(impl);
		const vk::Pipeline vkPipeline = resolve_graphics_pipeline(list->owner, pipeline);
		if (!vkPipeline)
		{
			return fail(error, error_code::eInvalidHandle, "setGraphicsPipeline with an invalid pipeline handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.bindPipeline(vk::PipelineBindPoint::eGraphics, vkPipeline, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_push_constants(void * impl, pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
		const void * data, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list						  = static_cast<vulkan_command_list *>(impl);
		const vk::PipelineLayout vkLayout = resolve_pipeline_layout(list->owner, layout);
		if (!vkLayout)
		{
			return fail(error, error_code::eInvalidHandle, "pushConstants with an invalid pipeline layout handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		list->buffer.pushConstants(vkLayout, map_shader_stages(stages), offset, size, data, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					   = static_cast<vulkan_command_list *>(impl);
		const buffer_slot * bufferSlot = resolve_buffer(list->owner, buffer);
		if (bufferSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setVertexBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.bindVertexBuffers(slot, vk::Buffer(bufferSlot->buffer), static_cast<vk::DeviceSize>(offset), list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					   = static_cast<vulkan_command_list *>(impl);
		const buffer_slot * bufferSlot = resolve_buffer(list->owner, buffer);
		if (bufferSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setIndexBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.bindIndexBuffer(vk::Buffer(bufferSlot->buffer), offset, index32 ? vk::IndexType::eUint32 : vk::IndexType::eUint16, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		list->buffer.draw(vertexCount, instanceCount, firstVertex, firstInstance, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		list->buffer.drawIndexed(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance, list->owner->dispatch);

		return succeed(error);
	}

	namespace
	{
		template <typename RecordFn>
		[[nodiscard]] bool lower_multi_draw(const vulkan_command_list & list, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride,
			std::size_t commandSize, rhi::error * error, const RecordFn & record) AZO_NOEXCEPT
		{
			if (drawCount > 1 && !list.owner->caps.supportsMultiDrawIndirect)
			{
				if (stride < commandSize)
				{
					return fail(error, error_code::eInvalidArgument, "an indirect multi-draw needs a stride of at least one command");
				}

				for (std::uint32_t draw = 0; draw < drawCount; ++draw)
				{
					record(offset + (std::uint64_t{ draw } * stride), 1u);
				}

				return succeed(error);
			}

			record(offset, drawCount);

			return succeed(error);
		}
	} // namespace

	bool vulkan_cmd_draw_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list		   = static_cast<vulkan_command_list *>(impl);
		buffer_slot * slot = resolve_buffer(list->owner, args);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndirect with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		return lower_multi_draw(*list,
			offset,
			drawCount,
			stride,
			sizeof(vk::DrawIndirectCommand),
			error,
			[list, slot, stride](std::uint64_t commandOffset, std::uint32_t count) AZO_NOEXCEPT
			{
				list->buffer.drawIndirect(vk::Buffer(slot->buffer), commandOffset, count, stride, list->owner->dispatch);
			});
	}

	bool vulkan_cmd_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list		   = static_cast<vulkan_command_list *>(impl);
		buffer_slot * slot = resolve_buffer(list->owner, args);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndexedIndirect with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		return lower_multi_draw(*list,
			offset,
			drawCount,
			stride,
			sizeof(vk::DrawIndexedIndirectCommand),
			error,
			[list, slot, stride](std::uint64_t commandOffset, std::uint32_t count) AZO_NOEXCEPT
			{
				list->buffer.drawIndexedIndirect(vk::Buffer(slot->buffer), commandOffset, count, stride, list->owner->dispatch);
			});
	}

	bool vulkan_cmd_draw_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list->owner->caps.supportsIndirectCount)
		{
			return fail(error, error_code::eUnsupportedFeature, "drawIndirectCount requires Vulkan 1.2 (vkCmdDrawIndirectCount)");
		}

		buffer_slot * argsSlot	= resolve_buffer(list->owner, args);
		buffer_slot * countSlot = resolve_buffer(list->owner, count);
		if (argsSlot == nullptr || countSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndirectCount with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		list->buffer.drawIndirectCount(
			vk::Buffer(argsSlot->buffer), argsOffset, vk::Buffer(countSlot->buffer), countOffset, maxDrawCount, stride, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_draw_indexed_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list->owner->caps.supportsIndirectCount)
		{
			return fail(error, error_code::eUnsupportedFeature, "drawIndexedIndirectCount requires Vulkan 1.2 (vkCmdDrawIndexedIndirectCount)");
		}

		buffer_slot * argsSlot	= resolve_buffer(list->owner, args);
		buffer_slot * countSlot = resolve_buffer(list->owner, count);
		if (argsSlot == nullptr || countSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndexedIndirectCount with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		list->buffer.drawIndexedIndirectCount(
			vk::Buffer(argsSlot->buffer), argsOffset, vk::Buffer(countSlot->buffer), countOffset, maxDrawCount, stride, list->owner->dispatch);

		return succeed(error);
	}

	[[nodiscard]] vk::ImageSubresourceLayers map_subresource_layers(const texture_subresource & sub) AZO_NOEXCEPT
	{
		return { map_aspect(sub.aspects), sub.mip, sub.layer, 1 };
	}

	bool vulkan_cmd_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.copyBufferToTexture");
		auto * list = static_cast<vulkan_command_list *>(impl);

		const vk::Image dstImage = resolve_texture(list->owner, dst);
		buffer_slot * srcSlot	 = resolve_buffer(list->owner, src);
		if (!dstImage || srcSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBufferToTexture with an invalid texture or buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		azo::small_vector<vk::BufferImageCopy, 4> copies;
		if (!detail_rhi::try_reserve(copies, regions.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "copyBufferToTexture ran out of host memory building its region list");
		}

		for (const buffer_texture_copy & r : regions)
		{
			if (detail_rhi::is_empty(r))
			{
				continue;
			}

			copies.emplace_back(r.bufferOffset,
				r.bufferRowLength,
				r.bufferImageHeight,
				map_subresource_layers(r.subresource),
				vk::Offset3D(r.textureOffset.x, r.textureOffset.y, r.textureOffset.z),
				vk::Extent3D(r.textureExtent.width, r.textureExtent.height, r.textureExtent.depth));
		}

		const vk::ImageLayout dstLayout = layout_for_use(resource_use::eCopyDst, list->owner->unifiedImageLayouts);
		list->buffer.copyBufferToImage(vk::Buffer(srcSlot->buffer), dstImage, dstLayout, copies, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.copyTextureToBuffer");
		auto * list = static_cast<vulkan_command_list *>(impl);

		buffer_slot * dstSlot	 = resolve_buffer(list->owner, dst);
		const vk::Image srcImage = resolve_texture(list->owner, src);
		if (dstSlot == nullptr || !srcImage)
		{
			return fail(error, error_code::eInvalidHandle, "copyTextureToBuffer with an invalid buffer or texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		azo::small_vector<vk::BufferImageCopy, 4> copies;
		if (!detail_rhi::try_reserve(copies, regions.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "copyTextureToBuffer ran out of host memory building its region list");
		}

		for (const buffer_texture_copy & r : regions)
		{
			if (detail_rhi::is_empty(r))
			{
				continue;
			}

			copies.emplace_back(r.bufferOffset,
				r.bufferRowLength,
				r.bufferImageHeight,
				map_subresource_layers(r.subresource),
				vk::Offset3D(r.textureOffset.x, r.textureOffset.y, r.textureOffset.z),
				vk::Extent3D(r.textureExtent.width, r.textureExtent.height, r.textureExtent.depth));
		}

		const vk::ImageLayout srcLayout = layout_for_use(resource_use::eCopySrc, list->owner->unifiedImageLayouts);
		list->buffer.copyImageToBuffer(srcImage, srcLayout, vk::Buffer(dstSlot->buffer), copies, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.copyTexture");
		auto * list = static_cast<vulkan_command_list *>(impl);

		const vk::Image dstImage = resolve_texture(list->owner, dst);
		const vk::Image srcImage = resolve_texture(list->owner, src);
		if (!dstImage || !srcImage)
		{
			return fail(error, error_code::eInvalidHandle, "copyTexture with an invalid texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		azo::small_vector<vk::ImageCopy, 4> copies;
		if (!detail_rhi::try_reserve(copies, regions.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "copyTexture ran out of host memory building its region list");
		}

		for (const texture_copy & r : regions)
		{
			if (detail_rhi::is_empty(r))
			{
				continue;
			}

			copies.emplace_back(map_subresource_layers(r.srcSubresource),
				vk::Offset3D(r.srcOffset.x, r.srcOffset.y, r.srcOffset.z),
				map_subresource_layers(r.dstSubresource),
				vk::Offset3D(r.dstOffset.x, r.dstOffset.y, r.dstOffset.z),
				vk::Extent3D(r.extent.width, r.extent.height, r.extent.depth));
		}

		const vk::ImageLayout srcLayout = layout_for_use(resource_use::eCopySrc, list->owner->unifiedImageLayouts);
		const vk::ImageLayout dstLayout = layout_for_use(resource_use::eCopyDst, list->owner->unifiedImageLayouts);
		list->buffer.copyImage(srcImage, srcLayout, dstImage, dstLayout, copies, list->owner->dispatch);

		return succeed(error);
	}

	[[nodiscard]] bool format_supports_blit(const vulkan_device * device, vk::Format format, bool asSource, bool linearFilter) AZO_NOEXCEPT
	{
		const vk::FormatFeatureFlags features = device->phys.getFormatProperties(format, device->dispatch).optimalTilingFeatures;
		const vk::FormatFeatureFlags required = asSource ? vk::FormatFeatureFlagBits::eBlitSrc : vk::FormatFeatureFlagBits::eBlitDst;
		if ((features & required) != required)
		{
			return false;
		}

		return !(asSource && linearFilter) || static_cast<bool>(features & vk::FormatFeatureFlagBits::eSampledImageFilterLinear);
	}

	bool vulkan_cmd_blit(void * impl, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.blit");
		auto * list = static_cast<vulkan_command_list *>(impl);

		const vk::Image dstImage = resolve_texture(list->owner, dst);
		const vk::Image srcImage = resolve_texture(list->owner, src);
		if (!dstImage || !srcImage)
		{
			return fail(error, error_code::eInvalidHandle, "blit with an invalid texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const bool linear		   = filter == filter::eLinear;
		const texture_slot * srcSlot = list->owner->textureSlots.resolve(src, false);
		const texture_slot * dstSlot = list->owner->textureSlots.resolve(dst, false);
		const vk::Format srcFormat	 = srcSlot->format;
		const vk::Format dstFormat	 = dstSlot->format;

		if (!format_supports_blit(list->owner, srcFormat, true, linear))
		{
			return fail(error, error_code::eUnsupportedFeature, "blit source format does not support blit, or linear filtering when requested");
		}

		if (!format_supports_blit(list->owner, dstFormat, false, false))
		{
			return fail(error, error_code::eUnsupportedFeature, "blit destination format does not support being a blit target");
		}

		const auto described = [](const texture_slot & slot)
		{
			return detail_rhi::blit_texture{
				.type	= slot.desc.type,
				.extent = {
					.width	= slot.width,
					.height = slot.height,
					.depth	= slot.depth,
				},
				.mipLevels	 = slot.mipLevels,
				.arrayLayers = slot.arrayLayers,
			};
		};

		const detail_rhi::blit_texture source  = described(*srcSlot);
		const detail_rhi::blit_texture target  = described(*dstSlot);
		const detail_rhi::work_verdict verdict = detail_rhi::judge_blits(regions, source, target);
		if (verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::BlitBoxRule);
		}

		if (verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		const vk::Filter vkFilter = filter == filter::eLinear ? vk::Filter::eLinear : vk::Filter::eNearest;
		azo::small_vector<vk::ImageBlit, 4> blits;
		if (!detail_rhi::try_reserve(blits, regions.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "blit ran out of host memory building its region list");
		}

		for (const texture_blit & r : regions)
		{
			if (detail_rhi::judge_blit(r, source, target) == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const std::array<vk::Offset3D, 2> srcBox
			{
				vk::Offset3D(
					azo::rhi::detail_rhi::at(r.srcOffsets, 0).x, azo::rhi::detail_rhi::at(r.srcOffsets, 0).y, azo::rhi::detail_rhi::at(r.srcOffsets, 0).z),
				vk::Offset3D(
					azo::rhi::detail_rhi::at(r.srcOffsets, 1).x, azo::rhi::detail_rhi::at(r.srcOffsets, 1).y, azo::rhi::detail_rhi::at(r.srcOffsets, 1).z),
			};

			const std::array<vk::Offset3D, 2> dstBox
			{
				vk::Offset3D(
					azo::rhi::detail_rhi::at(r.dstOffsets, 0).x, azo::rhi::detail_rhi::at(r.dstOffsets, 0).y, azo::rhi::detail_rhi::at(r.dstOffsets, 0).z),
				vk::Offset3D(
					azo::rhi::detail_rhi::at(r.dstOffsets, 1).x, azo::rhi::detail_rhi::at(r.dstOffsets, 1).y, azo::rhi::detail_rhi::at(r.dstOffsets, 1).z),
			};

			blits.emplace_back(map_subresource_layers(r.srcSubresource), srcBox, map_subresource_layers(r.dstSubresource), dstBox);
		}

		const vk::ImageLayout srcLayout = layout_for_use(resource_use::eCopySrc, list->owner->unifiedImageLayouts);
		const vk::ImageLayout dstLayout = layout_for_use(resource_use::eCopyDst, list->owner->unifiedImageLayouts);
		list->buffer.blitImage(srcImage, srcLayout, dstImage, dstLayout, blits, vkFilter, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.generateMips");
		auto * list			   = static_cast<vulkan_command_list *>(impl);
		vulkan_device * device = list->owner;

		const texture_slot * const resolved = device->textureSlots.resolve(texture, true);
		if (resolved == nullptr || resolved->image == VK_NULL_HANDLE)
		{
			return fail(error, error_code::eInvalidHandle, "generateMips with an invalid or stale texture handle");
		}

		const texture_slot & slot = *resolved;

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (slot.mipLevels <= 1)
		{
			return succeed(error);
		}

		if (!format_supports_blit(device, slot.format, true, true) || !format_supports_blit(device, slot.format, false, false))
		{
			return fail(
				error, error_code::eUnsupportedFeature, "generateMips needs a linear-filterable, blit-capable format (not block-compressed or integer)");
		}

		const vk::Image image	   = vk::Image(slot.image);
		const std::uint32_t layers = slot.arrayLayers;

		const vk::ImageLayout srcLayout = layout_for_use(resource_use::eCopySrc, device->unifiedImageLayouts);
		const vk::ImageLayout dstLayout = layout_for_use(resource_use::eCopyDst, device->unifiedImageLayouts);
		const auto transition			= [&](std::uint32_t mip)
		{
			const vk::ImageMemoryBarrier2 barrier(vk::PipelineStageFlagBits2::eTransfer,
				vk::AccessFlagBits2::eTransferWrite,
				vk::PipelineStageFlagBits2::eTransfer,
				vk::AccessFlagBits2::eTransferRead,
				dstLayout,
				srcLayout,
				VK_QUEUE_FAMILY_IGNORED,
				VK_QUEUE_FAMILY_IGNORED,
				image,
				vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, mip, 1, 0, layers));
			vk::DependencyInfo dep;
			dep.setImageMemoryBarriers(barrier);
			device->coreVk13 ? list->buffer.pipelineBarrier2(dep, device->dispatch) : list->buffer.pipelineBarrier2KHR(dep, device->dispatch);
		};

		auto mipWidth  = static_cast<std::int32_t>(slot.width);
		auto mipHeight = static_cast<std::int32_t>(slot.height);
		auto mipDepth  = static_cast<std::int32_t>(slot.depth);
		for (std::uint32_t i = 1; i < slot.mipLevels; ++i)
		{
			const std::int32_t nextWidth  = mipWidth > 1 ? mipWidth / 2 : 1;
			const std::int32_t nextHeight = mipHeight > 1 ? mipHeight / 2 : 1;
			const std::int32_t nextDepth  = mipDepth > 1 ? mipDepth / 2 : 1;
			const std::array<vk::Offset3D, 2> srcBox{ vk::Offset3D(0, 0, 0), vk::Offset3D(mipWidth, mipHeight, mipDepth) };
			const std::array<vk::Offset3D, 2> dstBox{ vk::Offset3D(0, 0, 0), vk::Offset3D(nextWidth, nextHeight, nextDepth) };
			const vk::ImageBlit blit(vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, i - 1, 0, layers),
				srcBox,
				vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, i, 0, layers),
				dstBox);
			list->buffer.blitImage(image, srcLayout, image, dstLayout, blit, vk::Filter::eLinear, device->dispatch);

			transition(i);

			mipWidth  = nextWidth;
			mipHeight = nextHeight;
			mipDepth  = nextDepth;
		}

		return succeed(error);
	}

	bool vulkan_cmd_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.clearBuffer");
		auto * list = static_cast<vulkan_command_list *>(impl);

		buffer_slot * slot = resolve_buffer(list->owner, buffer);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const detail_rhi::buffer_fill fill = detail_rhi::resolve_buffer_fill(offset, size, slot->size);
		if (fill.verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::BufferFillRule);
		}

		if (fill.verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		list->buffer.fillBuffer(vk::Buffer(slot->buffer), offset, fill.bytes, value, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.clearTexture");
		auto * list = static_cast<vulkan_command_list *>(impl);

		const texture_slot * const slot = list->owner->textureSlots.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearTexture with an invalid texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (!detail_rhi::clears_as_color(slot->rhiFormat))
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearFormatRule);
		}

		const detail_rhi::work_verdict verdict = detail_rhi::judge_clear_ranges(ranges, slot->mipLevels, slot->arrayLayers);
		if (verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearRangeRule);
		}

		if (verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		azo::small_vector<vk::ImageSubresourceRange, 4> subranges;
		if (!detail_rhi::try_reserve(subranges, ranges.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "clearTexture ran out of host memory building its subresource list");
		}

		for (const texture_subresource_range & r : ranges)
		{
			if (detail_rhi::judge_clear_range(r, slot->mipLevels, slot->arrayLayers) == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			subranges.push_back(map_subresource_range(r));
		}

		const vk::ClearColorValue clear(std::array<float, 4>{ color.r, color.g, color.b, color.a });
		const vk::ImageLayout clearLayout = layout_for_use(resource_use::eCopyDst, list->owner->unifiedImageLayouts);
		list->buffer.clearColorImage(vk::Image{ slot->image }, clearLayout, clear, subranges, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.resolveTexture");
		auto * list = static_cast<vulkan_command_list *>(impl);

		const vk::Image dstImage = resolve_texture(list->owner, dst);
		const vk::Image srcImage = resolve_texture(list->owner, src);
		if (!dstImage || !srcImage)
		{
			return fail(error, error_code::eInvalidHandle, "resolveTexture with an invalid texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		azo::small_vector<vk::ImageResolve, 4> resolves;
		if (!detail_rhi::try_reserve(resolves, regions.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "resolveTexture ran out of host memory building its region list");
		}

		for (const texture_resolve & r : regions)
		{
			if (detail_rhi::is_empty(r))
			{
				continue;
			}

			resolves.emplace_back(map_subresource_layers(r.srcSubresource),
				vk::Offset3D(r.srcOffset.x, r.srcOffset.y, r.srcOffset.z),
				map_subresource_layers(r.dstSubresource),
				vk::Offset3D(r.dstOffset.x, r.dstOffset.y, r.dstOffset.z),
				vk::Extent3D(r.extent.width, r.extent.height, r.extent.depth));
		}

		const vk::ImageLayout srcLayout = layout_for_use(resource_use::eResolveSrc, list->owner->unifiedImageLayouts);
		const vk::ImageLayout dstLayout = layout_for_use(resource_use::eResolveDst, list->owner->unifiedImageLayouts);
		list->buffer.resolveImage(srcImage, srcLayout, dstImage, dstLayout, resolves, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		const azo::array constants{ r, g, b, a };
		list->buffer.setBlendConstants(constants.data(), list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.setStencilReference(vk::StencilFaceFlagBits::eFrontAndBack, reference, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.setDepthBias(constantFactor, clamp, slopeFactor, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					  = static_cast<vulkan_command_list *>(impl);
		const vk::Pipeline vkPipeline = resolve_compute_pipeline(list->owner, pipeline);
		if (!vkPipeline)
		{
			return fail(error, error_code::eInvalidHandle, "setComputePipeline with an invalid pipeline handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->buffer.bindPipeline(vk::PipelineBindPoint::eCompute, vkPipeline, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.dispatch");
		auto * list = static_cast<vulkan_command_list *>(impl);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		list->buffer.dispatch(groupCountX, groupCountY, groupCountZ, list->owner->dispatch);

		return succeed(error);
	}

	bool vulkan_cmd_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.dispatchIndirect");
		auto * list		   = static_cast<vulkan_command_list *>(impl);
		buffer_slot * slot = resolve_buffer(list->owner, args);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "dispatchIndirect with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		list->buffer.dispatchIndirect(vk::Buffer(slot->buffer), offset, list->owner->dispatch);

		return succeed(error);
	}

} // namespace azo::rhi::vulkan

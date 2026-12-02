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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/core/stl/array.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLCommandBuffer.hpp>
#include <Metal/MTLCommandQueue.hpp>

#include <cstdint>

namespace azo::rhi::metal
{
	queue_type metal_queue_type_of(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal_object *>(impl)->queueType;
	}

	bool metal_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.submit");

		auto * queue		  = static_cast<metal_object *>(impl);
		metal_device * device = queue->owner;

		MTL::CommandQueue * commandQueue = device->command_queue_for(queue->queueType);
		if (commandQueue == nullptr)
		{
			return fail(error, error_code::eInvalidState, "submit on a queue type the device did not create");
		}

		// Pending status does not matter: this backend refuses resubmission.
		if (const char * refusal = submit_refusal_for_lists(desc.commandLists,
				device->caps.supportsCommandListResubmit,
				[](const command_list & list)
				{
					return static_cast<const metal_object *>(detail_rhi::unwrapped_impl_of(list))->list;
				},
				[](const metal_cmd_list &)
				{
					return false;
				});
			refusal != nullptr)
		{
			return fail(error, error_code::eInvalidState, refusal);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		for (const timeline_point & wait : desc.waits)
		{
			const auto * tracked = device->timelines.resolve(wait.timeline, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				continue;
			}

			MTL::CommandBuffer * commandBuffer = commandQueue->commandBuffer();
			commandBuffer->encodeWait(tracked->event.get(), wait.value);
			commandBuffer->commit();
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			const auto * tracked = device->binarySemaphores.resolve(sync.acquired, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				continue;
			}

			MTL::CommandBuffer * commandBuffer = commandQueue->commandBuffer();
			commandBuffer->encodeWait(tracked->event.get(), tracked->value);
			commandBuffer->commit();
		}

		azo::array<bool, QueueTypeCount> committed{};
		for (const command_list * list : desc.commandLists)
		{
			if (list == nullptr)
			{
				continue;
			}

			auto * listObject	 = static_cast<metal_object *>(detail_rhi::unwrapped_impl_of(*list));
			metal_cmd_list * rec = listObject->list;
			if (rec == nullptr || rec->lifecycle != list_lifecycle::eEnded)
			{
				continue;
			}

			rec->commandBuffer->commit();
			rec->lifecycle = list_lifecycle::eSubmitted;
			if (rec->holdsListSlot)
			{
				rec->holdsListSlot = false;
				device->openLists.close(listObject->queueType);
			}

			detail_rhi::at(committed, static_cast<std::size_t>(std::to_underlying(listObject->queueType))) = true;
		}

		for (const queue_type type : { queue_type::eGraphics, queue_type::eCompute, queue_type::eCopy })
		{
			if (!detail_rhi::at(committed, static_cast<std::size_t>(std::to_underlying(type))))
			{
				continue;
			}

			// The serial is taken after the commit so a signal covers every commit numbered before it.
			MTL::CommandBuffer * commandBuffer = device->command_queue_for(type)->commandBuffer();
			commandBuffer->encodeSignalEvent(device->retireClock.completed_event(type), device->retireClock.commit(type));
			commandBuffer->commit();
		}

		for (const timeline_point & signal : desc.signals)
		{
			const auto * tracked = device->timelines.resolve(signal.timeline, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				continue;
			}

			MTL::CommandBuffer * commandBuffer = commandQueue->commandBuffer();
			commandBuffer->encodeSignalEvent(tracked->event.get(), signal.value);
			commandBuffer->commit();
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			auto * tracked = device->binarySemaphores.resolve(sync.renderFinished, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				continue;
			}

			tracked->value += 1;
			MTL::CommandBuffer * commandBuffer = commandQueue->commandBuffer();
			commandBuffer->encodeSignalEvent(tracked->event.get(), tracked->value);
			commandBuffer->commit();
		}

		return succeed(error);
	}

	bool metal_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.waitIdle");

		auto * queue					 = static_cast<metal_object *>(impl);
		metal_device * device			 = queue->owner;
		MTL::CommandQueue * commandQueue = device->command_queue_for(queue->queueType);
		if (commandQueue == nullptr)
		{
			return fail(error, error_code::eInvalidState, "waitIdle on a queue type the device did not create");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::CommandBuffer * commandBuffer			  = commandQueue->commandBuffer();
		commandBuffer->commit();
		commandBuffer->waitUntilCompleted();

		return succeed(error);
	}

	bool metal_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "completed value output pointer is null");
		}

		auto * device = static_cast<metal_object *>(impl)->owner;

		const auto * tracked = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			*out = 0;
			return fail(error, error_code::eInvalidHandle, "completed value of a timeline this device never created");
		}

		*out = tracked->event->signaledValue();

		return succeed(error);
	}

	bool metal_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.queueSignal");
		auto * device = static_cast<metal_object *>(impl)->owner;

		const auto * tracked = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "signal of a timeline this device never created");
		}

		tracked->event->setSignaledValue(value);

		return succeed(error);
	}

	bool metal_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.queueWait");
		auto * device = static_cast<metal_object *>(impl)->owner;

		MTL::SharedEvent * event = nullptr;
		{
			const auto * tracked = device->timelines.resolve(timeline, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "wait on a timeline this device never created");
			}

			event = tracked->event.get();
		}

		return metal_wait_for_event(event, value, timeoutNanoseconds, error);
	}

	bool metal_queue_begin_debug_label(
		[[maybe_unused]] void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		return succeed(error);
	}

	bool metal_queue_end_debug_label([[maybe_unused]] void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		return succeed(error);
	}

	namespace
	{
		const void * metal_command_list_query_interface(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			const auto * list = static_cast<const metal_object *>(object);

			if ((id == interface_traits<query_command_api>::Id || id == interface_traits<pass_timestamp_api>::Id) &&
				!list->owner->caps.supportsTimestampQueries)
			{
				return nullptr;
			}

			return query_published<published<render_command_api, &render_command_block>,
				published<aliasing_command_api, &aliasing_command_block>,
				published<query_command_api, &query_command_block>,
				published<pass_timestamp_api, &pass_timestamp_block>,
				published<profile_zone_api, &profile_zone_block>,
				published<indirect_api, &indirect_block>,
				published<native_escape_api, &native_escape_block>>(object, id, minVersion);
		}

		const backend_object * command_list_object() AZO_NOEXCEPT
		{
			static constexpr backend_object object{ .queryInterface = &metal_command_list_query_interface };

			return &object;
		}
	} // namespace

	void * metal_command_pool_allocate(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.commandPool.allocate");

		metal_device * device	   = static_cast<metal_object *>(impl)->owner;
		const queue_type queueType = static_cast<metal_object *>(impl)->queueType;
		metal_cmd_pool * owner	   = static_cast<metal_object *>(impl)->pool;

		if (owner != nullptr && owner->handedOut < owner->lists.size())
		{
			metal_object * recycled = azo::rhi::detail_rhi::at(owner->lists, owner->handedOut);
			++owner->handedOut;
			recycled->list->debugName = debugName != nullptr ? debugName : "";
			return return_value(static_cast<void *>(recycled), error);
		}

		auto * listObject = static_cast<metal_object *>(alloc_object(device, command_list_object(), queueType));
		if (listObject == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command list allocation failed");
		}

		listObject->list = new_cmd_list(device);
		if (listObject->list == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command list allocation failed");
		}

		listObject->list->debugName = debugName != nullptr ? debugName : "";

		if (owner != nullptr)
		{
			if (!detail_rhi::try_push_back(owner->lists, listObject))
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal command list tracking failed");
			}

			++owner->handedOut;
		}

		return return_value(static_cast<void *>(listObject), error);
	}

	bool metal_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.commandPool.reset");

		auto * poolObject = static_cast<metal_object *>(impl);
		if (poolObject->pool != nullptr)
		{
			for (metal_object * listObject : poolObject->pool->lists)
			{
				release_cmd_buffer(poolObject->owner, listObject->list, listObject->queueType);
			}

			poolObject->pool->handedOut = 0;
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal

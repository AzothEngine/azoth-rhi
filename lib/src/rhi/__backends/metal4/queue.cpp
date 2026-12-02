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
#include "azoth/core/stl/small_vector.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTL4ArgumentTable.hpp>
#include <Metal/MTL4CommandAllocator.hpp>
#include <Metal/MTL4CommandBuffer.hpp>
#include <Metal/MTL4CommandQueue.hpp>
#include <Metal/MTLAllocation.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLResidencySet.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <utility>

namespace azo::rhi::metal4
{
	queue_type metal4_queue_type_of(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_object *>(impl)->queueType;
	}

	namespace
	{
		[[nodiscard]] [[maybe_unused]] MTL4::CommandBuffer * command_buffer_of(const command_list * list) AZO_NOEXCEPT
		{
			if (list == nullptr)
			{
				return nullptr;
			}

			auto * object	  = static_cast<metal4_object *>(detail_rhi::unwrapped_impl_of(*list));
			const cmd_list * record = list_of(object);

			return record != nullptr ? record->commandBuffer.get() : nullptr;
		}

		[[nodiscard]] bool submittable_list(const cmd_list * record) AZO_NOEXCEPT
		{
			return record != nullptr && record->commandBuffer.get() != nullptr && record->lifecycle == list_lifecycle::eEnded;
		}
	} // namespace

	bool metal4_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.submit");

		const auto * queue		   = static_cast<metal4_object *>(impl);
		metal4_device * device = queue->owner;

		MTL4::CommandQueue * commandQueue = device->command_queue_for(queue->queueType);
		if (commandQueue == nullptr)
		{
			return fail(error, error_code::eInvalidState, "submit on a queue type the device did not create");
		}

		// Pending status does not matter as this backend refuses resubmission.
		if (const char * refusal = submit_refusal_for_lists(desc.commandLists,
				device->caps.supportsCommandListResubmit,
				[](const command_list & list)
				{
					return list_of(static_cast<metal4_object *>(detail_rhi::unwrapped_impl_of(list)));
				},
				[](const cmd_list &)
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
			if (const auto * tracked = device->timelines.resolve(wait.timeline, HandleAlreadyChecked); tracked != nullptr)
			{
				commandQueue->wait(tracked->event.get(), wait.value);
			}
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			if (const auto * tracked = device->binarySemaphores.resolve(sync.acquired, HandleAlreadyChecked); tracked != nullptr)
			{
				commandQueue->wait(tracked->event.get(), tracked->value);
			}
		}

		azo::small_vector<const MTL4::CommandBuffer *, 4> buffers;
		if (!detail_rhi::try_reserve(buffers, desc.commandLists.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "submit could not gather its command buffers");
		}

		for (const command_list * list : desc.commandLists)
		{
			if (list == nullptr)
			{
				continue;
			}

			auto * listObject		= static_cast<metal4_object *>(detail_rhi::unwrapped_impl_of(*list));
			const cmd_list * record = list_of(listObject);
			if (!submittable_list(record))
			{
				continue;
			}

			if (!detail_rhi::try_push_back(buffers, record->commandBuffer.get()))
			{
				return fail(error, error_code::eOutOfHostMemory, "submit could not gather its command buffers");
			}
		}

		if (!buffers.empty())
		{
			commandQueue->commit(buffers.data(), buffers.size());

			// The serial is taken after the commit.
			commandQueue->signalEvent(device->retireClock.completed_event(queue->queueType), device->retireClock.commit(queue->queueType));

			for (const command_list * list : desc.commandLists)
			{
				if (list == nullptr)
				{
					continue;
				}

				auto * listObject = static_cast<metal4_object *>(detail_rhi::unwrapped_impl_of(*list));
				if (cmd_list * record = list_of(listObject); submittable_list(record))
				{
					record->lifecycle = list_lifecycle::eSubmitted;
				}
			}
		}

		for (const timeline_point & signal : desc.signals)
		{
			if (const auto * tracked = device->timelines.resolve(signal.timeline, HandleAlreadyChecked); tracked != nullptr)
			{
				commandQueue->signalEvent(tracked->event.get(), signal.value);
			}
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			auto * tracked = device->binarySemaphores.resolve(sync.renderFinished, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				continue;
			}

			tracked->value += 1;
			commandQueue->signalEvent(tracked->event.get(), tracked->value);
		}

		return succeed(error);
	}

	bool metal4_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.waitIdle");

		const auto * queue		   = static_cast<metal4_object *>(impl);
		metal4_device * device = queue->owner;

		MTL4::CommandQueue * commandQueue = device->command_queue_for(queue->queueType);
		if (commandQueue == nullptr)
		{
			return fail(error, error_code::eInvalidState, "waitIdle on a queue type the device did not create");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		MTL::SharedEvent * drain = device->drainEvent.get();
		if (drain == nullptr)
		{
			return fail(error, error_code::eInvalidState, "this device has no drain event to wait on");
		}

		const std::uint64_t target = device->drainValue.fetch_add(1, std::memory_order_acq_rel) + 1;
		commandQueue->signalEvent(drain, target);

		return metal_wait_for_event(drain, target, std::numeric_limits<std::uint64_t>::max(), error);
	}

	bool metal4_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "completed value output pointer is null");
		}

		auto * device = static_cast<metal4_object *>(impl)->owner;

		const auto * tracked = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			*out = 0;
			return fail(error, error_code::eInvalidHandle, "completed value of a timeline this device never created");
		}

		*out = tracked->event->signaledValue();

		return succeed(error);
	}

	bool metal4_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.queueSignal");
		auto * device = static_cast<metal4_object *>(impl)->owner;

		const auto * tracked = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "signal of a timeline this device never created");
		}

		tracked->event->setSignaledValue(value);

		return succeed(error);
	}

	bool metal4_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.queueWait");
		auto * device = static_cast<metal4_object *>(impl)->owner;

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

	bool metal4_queue_begin_debug_label(
		[[maybe_unused]] void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		return succeed(error);
	}

	bool metal4_queue_end_debug_label([[maybe_unused]] void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		return succeed(error);
	}

	namespace
	{
		const void * metal4_command_list_query_interface(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			const auto * list = static_cast<const metal4_object *>(object);

			if ((id == interface_traits<query_command_api>::Id || id == interface_traits<pass_timestamp_api>::Id) &&
				!list->owner->caps.supportsTimestampQueries)
			{
				return nullptr;
			}

			return query_published<published<render_command_api, &render_command_block>,
				published<query_command_api, &query_command_block>,
				published<pass_timestamp_api, &pass_timestamp_block>,
				published<profile_zone_api, &profile_zone_block>,
				published<aliasing_command_api, &aliasing_command_block>,
				published<indirect_api, &indirect_block>,
				published<native_escape_api, &native_escape_block>>(object, id, minVersion);
		}

		const backend_object * command_list_object() AZO_NOEXCEPT
		{
			static constexpr backend_object object{ .queryInterface = &metal4_command_list_query_interface };

			return &object;
		}
	} // namespace

	void * metal4_command_pool_allocate(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.commandPool.allocate");

		const auto * poolObject		   = static_cast<metal4_object *>(impl);
		metal4_device * device	   = poolObject->owner;
		const queue_type queueType = poolObject->queueType;
		cmd_pool * owner		   = poolObject->pool;

		if (owner != nullptr && owner->handedOut < owner->lists.size())
		{
			metal4_object * recycled = azo::rhi::detail_rhi::at(owner->lists, owner->handedOut);
			++owner->handedOut;
			recycled->list->debugName = debugName != nullptr ? debugName : "";
			return return_value(static_cast<void *>(recycled), error);
		}

		auto * listObject = static_cast<metal4_object *>(alloc_object(device, command_list_object(), queueType));
		if (listObject == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal 4 command list allocation failed");
		}

		std::unique_ptr<cmd_list> record{ new (std::nothrow) cmd_list() };
		if (record == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal 4 command list allocation failed");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		MTL4::CommandAllocator * allocator = device->device->newCommandAllocator();
		if (allocator == nullptr)
		{
			return fail_value<void *>(error, error_code::eNativeApiError, "Metal 4 command allocator creation failed");
		}

		record->allocator = NS::TransferPtr(allocator);

		MTL4::CommandBuffer * commandBuffer = device->device->newCommandBuffer();
		if (commandBuffer == nullptr)
		{
			return fail_value<void *>(error, error_code::eNativeApiError, "Metal 4 command buffer creation failed");
		}

		record->commandBuffer = NS::TransferPtr(commandBuffer);

		const NS::SharedPtr<MTL4::ArgumentTableDescriptor> tableDesc = NS::TransferPtr(MTL4::ArgumentTableDescriptor::alloc()->init());
		tableDesc->setMaxBufferBindCount(MetalMaxBufferArguments);
		tableDesc->setMaxTextureBindCount(MetalMaxTextureArguments);
		tableDesc->setMaxSamplerStateBindCount(MetalMaxSamplerArguments);

		tableDesc->setInitializeBindings(true);

		NS::Error * tableError		   = nullptr;
		MTL4::ArgumentTable * argTable = device->device->newArgumentTable(tableDesc.get(), &tableError);
		if (argTable == nullptr)
		{
			return fail_value<void *>(error, error_code::eNativeApiError, "Metal 4 argument table creation failed");
		}

		record->argumentTable = NS::TransferPtr(argTable);

		{
			const NS::SharedPtr<MTL::ResidencySetDescriptor> residencyDesc = NS::TransferPtr(MTL::ResidencySetDescriptor::alloc()->init());

			NS::Error * residencyError	  = nullptr;
			MTL::ResidencySet * residency = device->device->newResidencySet(residencyDesc.get(), &residencyError);
			if (residency == nullptr)
			{
				return fail_value<void *>(error, error_code::eNativeApiError, "Metal 4 command list residency set creation failed");
			}

			record->residency = NS::TransferPtr(residency);
		}

		record->debugName = debugName != nullptr ? debugName : "";

		cmd_list * raw = record.get();

		if (!detail_rhi::try_push_back(device->cmdLists, std::move(record)))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal 4 command list tracking failed");
		}

		listObject->list = raw;

		if (owner != nullptr)
		{
			if (!detail_rhi::try_push_back(owner->lists, listObject))
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal 4 command list tracking failed");
			}

			++owner->handedOut;
		}

		return return_value(static_cast<void *>(listObject), error);
	}

	bool metal4_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.commandPool.reset");

		const auto * poolObject = static_cast<metal4_object *>(impl);
		if (poolObject->pool != nullptr)
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			for (metal4_object * listObject : poolObject->pool->lists)
			{
				cmd_list * record = list_of(listObject);
				if (record == nullptr)
				{
					continue;
				}

				if (record->lifecycle == list_lifecycle::eRecording)
				{
					end_active_encoders(record);
					record->commandBuffer->endCommandBuffer();
				}

				record->profileZones.reset();
				record->lifecycle = list_lifecycle::eFresh;
			}

			poolObject->pool->handedOut = 0;
		}

		return succeed(error);
	}

	void note_list_allocation(const cmd_list * list, const MTL::Allocation * allocation) AZO_NOEXCEPT
	{
		if (list == nullptr || allocation == nullptr || list->residency.get() == nullptr)
		{
			return;
		}

		list->residency->addAllocation(allocation);
		list->residency->commit();
		list->residency->requestResidency();
	}

} // namespace azo::rhi::metal4

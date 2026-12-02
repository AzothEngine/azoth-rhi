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

#include "azoth/rhi/backend/blocks/queue.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/small_vector.hpp"

#include "__backends/vulkan/barrier_tables.hpp"
#include "__backends/vulkan/internal.hpp"
#include "vulkan/vulkan.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::vulkan
{
	// Only reads the timelines. submit and get_queue may run concurrently.
	std::uint32_t acquire_submit_timeline(vulkan_device * device, const queue_type type, const std::uint32_t index) AZO_NOEXCEPT
	{
		for (std::size_t at = 0; at < device->submitTimelines.size(); ++at)
		{
			const submit_timeline & existing = *azo::rhi::detail_rhi::at(device->submitTimelines, at);
			if (existing.type == type && existing.index == index)
			{
				return static_cast<std::uint32_t>(at);
			}
		}

		return NoSubmitTimeline;
	}

	bool build_submit_timelines(vulkan_device * device, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.buildSubmitTimelines");
		constexpr azo::array types{ queue_type::eGraphics, queue_type::eCompute, queue_type::eCopy };

		std::size_t wanted = 0;
		for (const queue_type type : types)
		{
			wanted += device->queues_for_type(type).size();
		}

		if (!detail_rhi::try_reserve(device->submitTimelines, wanted))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan submit timeline storage allocation failed");
		}

		for (const queue_type type : types)
		{
			const std::size_t count = device->queues_for_type(type).size();
			for (std::size_t index = 0; index < count; ++index)
			{
				const vk::SemaphoreTypeCreateInfo typeInfo(vk::SemaphoreType::eTimeline, 0);
				const auto created = device->device.createSemaphore(vk::SemaphoreCreateInfo({}, &typeInfo), nullptr, device->dispatch);
				if (created.result != vk::Result::eSuccess)
				{
					return fail_native(error, "Vulkan submit timeline creation failed", created.result);
				}

				std::unique_ptr<submit_timeline> tracked{ new (std::nothrow) submit_timeline() };
				if (tracked == nullptr)
				{
					device->device.destroySemaphore(created.value, nullptr, device->dispatch);
					return fail(error, error_code::eOutOfHostMemory, "Vulkan submit timeline allocation failed");
				}

				tracked->semaphore = created.value;
				tracked->type	   = type;
				tracked->index	   = static_cast<std::uint32_t>(index);

				if (!detail_rhi::try_push_back(device->submitTimelines, std::move(tracked)))
				{
					device->device.destroySemaphore(created.value, nullptr, device->dispatch);
					return fail(error, error_code::eOutOfHostMemory, "Vulkan submit timeline allocation failed");
				}
			}
		}

		return true;
	}

	bool caller_signal_reached(vulkan_device * device, const std::span<const timeline_point> callerSignals) AZO_NOEXCEPT
	{
		return std::ranges::any_of(callerSignals,
			[device](const timeline_point & signal)
			{
				// The caller may have destroyed this timeline since submission.
				const timeline_slot * slot = device->timelineSlots.resolve(signal.timeline, true);
				if (slot == nullptr)
				{
					return false;
				}

				const auto reached = device->device.getSemaphoreCounterValue(slot->semaphore, device->dispatch);
				return reached.result == vk::Result::eSuccess && reached.value >= signal.value;
			});
	}

	bool submission_still_running(vulkan_device * device, const std::uint32_t submitTimeline, const std::uint64_t submitValue,
		const std::span<const timeline_point> callerSignals) AZO_NOEXCEPT
	{
		if (submitTimeline == NoSubmitTimeline || submitValue == 0 || submitTimeline >= device->submitTimelines.size())
		{
			return false;
		}

		const auto reached =
			device->device.getSemaphoreCounterValue(azo::rhi::detail_rhi::at(device->submitTimelines, submitTimeline)->semaphore, device->dispatch);
		if (reached.result != vk::Result::eSuccess)
		{
			// Treat an unreadable counter as still running.
			return true;
		}

		// Semaphore signals are unordered within a batch. The caller's signal may complete first.
		// https://docs.vulkan.org/spec/latest/chapters/synchronization.html#synchronization-signal-operation-order
		return reached.value < submitValue && !caller_signal_reached(device, callerSignals);
	}

	bool list_still_running(const vulkan_command_list * list) AZO_NOEXCEPT
	{
		if (list == nullptr)
		{
			return false;
		}

		return submission_still_running(list->owner, list->submitTimeline, list->submitValue, list->callerSignals);
	}

	void sweep_retired_command_buffers(vulkan_command_pool * pool) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.sweepRetiredCommandBuffers");
		if (pool == nullptr || pool->retired.empty())
		{
			return;
		}

		vulkan_device * device = pool->owner;
		std::size_t kept	   = 0;
		for (std::size_t at = 0; at < pool->retired.size(); ++at)
		{
			retired_command_buffer & entry = azo::rhi::detail_rhi::at(pool->retired, at);
			if (submission_still_running(device, entry.submitTimeline, entry.submitValue, entry.callerSignals))
			{
				if (kept != at)
				{
					azo::rhi::detail_rhi::at(pool->retired, kept) = std::move(entry);
				}

				++kept;
				continue;
			}

			device->device.freeCommandBuffers(pool->pool, 1, &entry.buffer, device->dispatch);
		}

		pool->retired.resize(kept);
	}

	void * vulkan_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.getQueue");
		auto * device						= static_cast<vulkan_device *>(impl);
		const azo::vector<vk::Queue> & pool = device->queues_for_type(type);
		if (index >= pool.size())
		{
			return fail_value<void *>(error, error_code::eInvalidArgument, "queue index is out of range for the requested queue type");
		}

		std::unique_ptr<vulkan_queue> queue{ new (std::nothrow) vulkan_queue() };
		if (queue == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan queue allocation failed");
		}

		const bool bindsSparse = type == queue_type::eGraphics && device->caps.sparseTier > sparse_tier::eNone;

		queue->object	   = bindsSparse ? publishing_object<published<queue_api, &queue_block>, published<sparse_api, &sparse_block>>()
										 : publishing_object<published<queue_api, &queue_block>>();
		queue->owner	   = device;
		queue->type		   = type;
		queue->queue	   = azo::rhi::detail_rhi::at(pool, index);
		queue->familyIndex = device->family_for_type(type);

		queue->submitTimeline = acquire_submit_timeline(device, type, index);

		vulkan_queue * raw = queue.get();

		if (!detail_rhi::try_push_back(device->queues, std::move(queue)))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Vulkan queue allocation failed");
		}

		return return_value(raw, error);
	}

	bool vulkan_queue_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.bindSparse");

		auto * queue		   = static_cast<vulkan_queue *>(impl);
		vulkan_device * device = queue->owner;

		azo::vector<vk::SparseMemoryBind> bufferBinds;
		azo::vector<vk::SparseBufferMemoryBindInfo> bufferInfos;
		azo::vector<vk::SparseImageMemoryBind> imageBinds;
		azo::vector<vk::SparseImageMemoryBindInfo> imageInfos;
		azo::vector<vk::Semaphore> waits;
		azo::vector<vk::Semaphore> signals;
		azo::vector<std::uint64_t> waitValues;
		azo::vector<std::uint64_t> signalValues;

		if (!detail_rhi::try_reserve(bufferBinds, desc.buffers.size()) || !detail_rhi::try_reserve(bufferInfos, desc.buffers.size()) ||
			!detail_rhi::try_reserve(imageBinds, desc.textures.size()) || !detail_rhi::try_reserve(imageInfos, desc.textures.size()) ||
			!detail_rhi::try_reserve(waits, desc.timelineWaits.size()) || !detail_rhi::try_reserve(signals, desc.timelineSignals.size() + 1) ||
			!detail_rhi::try_reserve(waitValues, desc.timelineWaits.size()) || !detail_rhi::try_reserve(signalValues, desc.timelineSignals.size() + 1))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan sparse bind storage allocation failed");
		}

		for (const timeline_point & wait : desc.timelineWaits)
		{
			const vk::Semaphore semaphore = resolve_timeline(device, wait.timeline);
			if (!semaphore)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind waits on an invalid timeline");
			}

			waits.push_back(semaphore);
			waitValues.push_back(wait.value);
		}

		for (const timeline_point & signal : desc.timelineSignals)
		{
			const vk::Semaphore semaphore = resolve_timeline(device, signal.timeline);
			if (!semaphore)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind signals an invalid timeline");
			}

			signals.push_back(semaphore);
			signalValues.push_back(signal.value);
		}

		for (const sparse_buffer_bind & bind : desc.buffers)
		{
			const buffer_slot * slot = resolve_buffer(device, bind.buffer);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind of an invalid buffer handle");
			}

			if (!slot->sparse)
			{
				return fail(error, error_code::eValidationFailed, "sparse bind targets a buffer not created with allowSparseBinding");
			}

			vk::DeviceMemory memory{};
			if (bind.page.heap.is_valid())
			{
				const heap_slot * heap = resolve_heap(device, bind.page.heap);
				if (heap == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "sparse bind names an invalid heap");
				}

				memory = heap->memory;
			}

			bufferBinds.push_back(vk::SparseMemoryBind{ bind.resourceOffset, bind.page.size, memory, bind.page.heapOffset, {} });
			bufferInfos.emplace_back(vk::Buffer(slot->buffer), 1, nullptr);
		}

		for (const sparse_texture_bind & bind : desc.textures)
		{
			const texture_slot * slot = device->textureSlots.resolve(bind.texture, HandleAlreadyChecked);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind of an invalid texture handle");
			}

			if (!slot->sparse)
			{
				return fail(error, error_code::eValidationFailed, "sparse bind targets a texture not created with allowSparseBinding");
			}

			vk::DeviceMemory memory{};
			if (bind.page.heap.is_valid())
			{
				const heap_slot * heap = resolve_heap(device, bind.page.heap);
				if (heap == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "sparse bind names an invalid heap");
				}

				memory = heap->memory;
			}

			vk::SparseImageMemoryBind imageBind{};
			imageBind.subresource  = vk::ImageSubresource{ map_aspect(bind.subresource.aspects), bind.subresource.mip, bind.subresource.layer };
			imageBind.offset	   = vk::Offset3D{ bind.offset.x, bind.offset.y, bind.offset.z };
			imageBind.extent	   = vk::Extent3D{ bind.extent.width, bind.extent.height, bind.extent.depth };
			imageBind.memory	   = memory;
			imageBind.memoryOffset = bind.page.heapOffset;

			imageBinds.push_back(imageBind);
			imageInfos.emplace_back(vk::Image(slot->image), 1, nullptr);
		}

		// Assign pointers last because vector growth would invalidate them.
		std::uint32_t boundBuffers = 0;
		for (vk::SparseBufferMemoryBindInfo & bufferInfo : bufferInfos)
		{
			bufferInfo.pBinds = std::span(bufferBinds).subspan(boundBuffers, bufferInfo.bindCount).data();
			boundBuffers += bufferInfo.bindCount;
		}

		std::uint32_t boundImages = 0;
		for (vk::SparseImageMemoryBindInfo & imageInfo : imageInfos)
		{
			imageInfo.pBinds = std::span(imageBinds).subspan(boundImages, imageInfo.bindCount).data();
			boundImages += imageInfo.bindCount;
		}

		// Signal the submit timeline so teardown also drains sparse binds.
		submit_timeline & tracked	= *azo::rhi::detail_rhi::at(device->submitTimelines, queue->submitTimeline);
		const std::uint64_t boundAt = tracked.counter.fetch_add(1, std::memory_order_acq_rel) + 1;
		signals.push_back(tracked.semaphore);
		signalValues.push_back(boundAt);

		vk::TimelineSemaphoreSubmitInfo timelineInfo{};
		timelineInfo.setWaitSemaphoreValues(waitValues);
		timelineInfo.setSignalSemaphoreValues(signalValues);

		vk::BindSparseInfo info{};
		info.pNext = &timelineInfo;
		info.setWaitSemaphores(waits);
		info.setSignalSemaphores(signals);
		info.setBufferBinds(bufferInfos);
		info.setImageBinds(imageInfos);

		if (const vk::Result bound = queue->queue.bindSparse(1, &info, vk::Fence{}, device->dispatch); bound != vk::Result::eSuccess)
		{
			return fail_native(error, "vkQueueBindSparse failed", bound);
		}

		tracked.submitted.store(boundAt, std::memory_order_release);

		return succeed(error);
	}

	queue_type vulkan_queue_type(void * impl) AZO_NOEXCEPT
	{
		return static_cast<vulkan_queue *>(impl)->type;
	}

	bool vulkan_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.queue.submit");
		auto * queue		   = static_cast<vulkan_queue *>(impl);
		vulkan_device * device = queue->owner;

		if (const char * refusal = submit_refusal_for_lists(desc.commandLists,
				device->caps.supportsCommandListResubmit,
				[](const command_list & list)
				{
					return static_cast<const vulkan_command_list *>(detail_rhi::unwrapped_impl_of(list));
				},
				[](const vulkan_command_list & record)
				{
					return list_still_running(&record);
				});
			refusal != nullptr)
		{
			return fail(error, error_code::eInvalidState, refusal);
		}

		azo::small_vector<vk::SemaphoreSubmitInfo, 4> waits;
		azo::small_vector<vk::SemaphoreSubmitInfo, 4> signals;
		azo::small_vector<vk::CommandBufferSubmitInfo, 4> commandBuffers;
		if (!detail_rhi::try_reserve(waits, desc.waits.size() + desc.swapchains.size()) ||
			!detail_rhi::try_reserve(signals, desc.signals.size() + desc.swapchains.size() + 1) ||
			!detail_rhi::try_reserve(commandBuffers, desc.commandLists.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan submit storage allocation failed");
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			if (!sync.acquired.is_valid())
			{
				continue;
			}

			const vk::Semaphore sem = resolve_binary_semaphore(device, sync.acquired);
			if (!sem)
			{
				return fail(error, error_code::eInvalidHandle, "submit waits on an invalid acquire semaphore");
			}

			waits.emplace_back(sem, 0, map_stages(sync.waitStages));
		}

		for (const timeline_point & tw : desc.waits)
		{
			const vk::Semaphore sem = resolve_timeline(device, tw.timeline);
			if (!sem)
			{
				return fail(error, error_code::eInvalidHandle, "submit waits on an invalid timeline");
			}

			waits.emplace_back(sem, tw.value, map_stages(tw.waitStages));
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			if (!sync.renderFinished.is_valid())
			{
				continue;
			}

			const vk::Semaphore sem = resolve_binary_semaphore(device, sync.renderFinished);
			if (!sem)
			{
				return fail(error, error_code::eInvalidHandle, "submit signals an invalid present semaphore");
			}

			signals.emplace_back(sem, 0, vk::PipelineStageFlagBits2::eAllCommands);
		}

		for (const timeline_point & ts : desc.signals)
		{
			const vk::Semaphore sem = resolve_timeline(device, ts.timeline);
			if (!sem)
			{
				return fail(error, error_code::eInvalidHandle, "submit signals an invalid timeline");
			}

			signals.emplace_back(sem, ts.value, vk::PipelineStageFlagBits2::eAllCommands);
		}

		for (const command_list * list : desc.commandLists)
		{
			if (list == nullptr)
			{
				continue;
			}

			auto * record = static_cast<vulkan_command_list *>(detail_rhi::unwrapped_impl_of(*list));
			commandBuffers.emplace_back(record->buffer);
		}

		// The extra signal tracks completion for resubmission and begin.
		submit_timeline & tracked		= *azo::rhi::detail_rhi::at(device->submitTimelines, queue->submitTimeline);
		const std::uint64_t submittedAt = tracked.counter.fetch_add(1, std::memory_order_acq_rel) + 1;
		signals.emplace_back(tracked.semaphore, submittedAt, vk::PipelineStageFlagBits2::eAllCommands);

		const vk::SubmitInfo2 submitInfo({}, waits, commandBuffers, signals);
		const vk::Result submitted =
			device->coreVk13 ? queue->queue.submit2(submitInfo, nullptr, device->dispatch) : queue->queue.submit2KHR(submitInfo, nullptr, device->dispatch);
		if (submitted != vk::Result::eSuccess)
		{
			return fail_native(error, "vkQueueSubmit2 failed", submitted);
		}

		for (const command_list * list : desc.commandLists)
		{
			if (list == nullptr)
			{
				continue;
			}

			auto * record		   = static_cast<vulkan_command_list *>(detail_rhi::unwrapped_impl_of(*list));
			record->lifecycle	   = list_lifecycle::eSubmitted;
			record->submitTimeline = queue->submitTimeline;
			record->submitValue	   = submittedAt;

			record->callerSignals.clear();
			if (detail_rhi::try_reserve(record->callerSignals, desc.signals.size()))
			{
				record->callerSignals.assign(desc.signals.data(), desc.signals.data() + desc.signals.size());
			}
		}

		tracked.submitted.store(submittedAt, std::memory_order_release);

		return succeed(error);
	}

	bool vulkan_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.queue.waitIdle");
		auto * queue = static_cast<vulkan_queue *>(impl);
		if (const vk::Result waited = queue->queue.waitIdle(queue->owner->dispatch); waited != vk::Result::eSuccess)
		{
			return fail_native(error, "vkQueueWaitIdle failed", waited);
		}

		return succeed(error);
	}

	bool vulkan_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "completed value output pointer is null");
		}

		*out					= 0;
		vulkan_device * device	= static_cast<vulkan_queue *>(impl)->owner;
		const vk::Semaphore sem = resolve_timeline(device, timeline);
		if (!sem)
		{
			return fail(error, error_code::eInvalidHandle, "getCompletedValue on an invalid timeline");
		}

		const auto counter = device->device.getSemaphoreCounterValue(sem, device->dispatch);
		if (counter.result != vk::Result::eSuccess)
		{
			return fail_native(error, "vkGetSemaphoreCounterValue failed", counter.result);
		}

		return store(out, counter.value, error);
	}

	bool vulkan_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.queueWait");
		vulkan_device * device	= static_cast<vulkan_queue *>(impl)->owner;
		const vk::Semaphore sem = resolve_timeline(device, timeline);
		if (!sem)
		{
			return fail(error, error_code::eInvalidHandle, "wait on an invalid timeline");
		}

		const vk::SemaphoreWaitInfo waitInfo({}, sem, value);
		const vk::Result waited = device->device.waitSemaphores(waitInfo, timeoutNanoseconds, device->dispatch);
		if (waited == vk::Result::eTimeout)
		{
			return fail(error, error_code::eTimeout, "timeline wait timed out");
		}

		if (waited != vk::Result::eSuccess)
		{
			return fail_native(error, "vkWaitSemaphores failed", waited);
		}

		return succeed(error);
	}

	bool vulkan_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.queueSignal");
		vulkan_device * device	= static_cast<vulkan_queue *>(impl)->owner;
		const vk::Semaphore sem = resolve_timeline(device, timeline);
		if (!sem)
		{
			return fail(error, error_code::eInvalidHandle, "signal on an invalid timeline");
		}

		if (const vk::Result signaled = device->device.signalSemaphore(vk::SemaphoreSignalInfo(sem, value), device->dispatch); signaled != vk::Result::eSuccess)
		{
			return fail_native(error, "vkSignalSemaphore failed", signaled);
		}

		return succeed(error);
	}

	std::uint32_t queue_family_for_type(const vulkan_device * device, queue_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case queue_type::eCompute:	return device->computeFamily;
		case queue_type::eCopy:		return device->copyFamily;
		case queue_type::eGraphics: return device->graphicsFamily;
		}

		return device->graphicsFamily;
	}

} // namespace azo::rhi::vulkan

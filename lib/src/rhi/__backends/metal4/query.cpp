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

#include "azoth/rhi/resources/query.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSRange.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Metal/MTL4Counters.hpp>
#include <Metal/MTLAccelerationStructureTypes.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLFence.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>

#include <cstdint>
#include <limits>
#include <utility>

namespace azo::rhi::metal4
{
	[[nodiscard]] metal4_query_pool * resolve_query_pool(metal4_device * device, query_pool_handle handle) AZO_NOEXCEPT
	{
		return device->queryPools.resolve(handle, HandleAlreadyChecked);
	}

	query_pool_handle metal4_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createQueryPool");

		auto * device = static_cast<metal4_device *>(impl);

		if (desc.type != query_type::eTimestamp)
		{
			return fail_value<query_pool_handle>(
				error, error_code::eUnsupportedFeature, "Metal implements timestamp query pools only, and this pool asked for another type");
		}

		if (desc.queryCount == 0)
		{
			return fail_value<query_pool_handle>(error, error_code::eInvalidArgument, "query pool creation asked for no queries");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool			  = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		const NS::SharedPtr<MTL4::CounterHeapDescriptor> heapDesc = NS::TransferPtr(MTL4::CounterHeapDescriptor::alloc()->init());
		heapDesc->setType(MTL4::CounterHeapTypeTimestamp);
		heapDesc->setCount(desc.queryCount);

		NS::Error * heapError	 = nullptr;
		MTL4::CounterHeap * heap = device->device->newCounterHeap(heapDesc.get(), &heapError);
		if (heap == nullptr)
		{
			return fail_value<query_pool_handle>(error, error_code::eNativeApiError, "Metal 4 counter heap creation failed");
		}

		NS::SharedPtr<MTL4::CounterHeap> owned = NS::TransferPtr(heap);
		if (desc.debugName != nullptr)
		{
			owned->setLabel(NS::String::string(desc.debugName, NS::UTF8StringEncoding));
		}

		const query_pool_handle handle = device->queryPools.store(metal4_query_pool{
			.heap		= std::move(owned),
			.type		= desc.type,
			.queryCount = desc.queryCount,
		});
		if (!handle.is_valid())
		{
			return fail_value<query_pool_handle>(error, error_code::eOutOfHostMemory, "Metal 4 query pool tracking failed");
		}

		return return_value(handle, error);
	}

	bool metal4_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.calibrateTimestamp");
		auto * device = static_cast<metal4_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "calibrateTimestamp needs somewhere to write the result");
		}

		if (!device->caps.supportsTimestampCalibration)
		{
			return fail(error, error_code::eUnsupportedFeature, "this Metal adapter samples no counters, so its clocks cannot be correlated");
		}

		MTL::Timestamp cpu = 0;
		MTL::Timestamp gpu = 0;
		device->device->sampleTimestamps(&cpu, &gpu);

		const std::uint64_t frequency = device->device->queryTimestampFrequency();
		if (cpu == 0 || gpu == 0 || frequency == 0)
		{
			return fail(error, error_code::eNativeApiError, "Metal 4 timestamp calibration returned an invalid clock sample or frequency");
		}

		const __uint128_t ticks = static_cast<__uint128_t>(gpu) * frequency / 1'000'000'000;
		if (ticks == 0 || ticks > std::numeric_limits<std::uint64_t>::max())
		{
			return fail(error, error_code::eNativeApiError, "Metal 4 timestamp calibration is outside the query timestamp range");
		}

		out->queueType				 = queueType;
		out->gpuTimestamp			 = static_cast<std::uint64_t>(ticks);
		out->cpuTimestampNanoseconds = cpu;
		out->gpuPeriodNanoseconds	 = static_cast<float>(1'000'000'000.0 / static_cast<double>(frequency));
		out->calibrated				 = true;

		return succeed(error);
	}

	bool metal4_cmd_reset_query_pool(
		void * impl, query_pool_handle pool, const std::uint32_t firstQuery, const std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.resetQueryPool");
		auto * object				= static_cast<metal4_object *>(impl);
		metal4_query_pool * tracked = resolve_query_pool(object->owner, pool);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resetQueryPool names a query pool this device never created");
		}

		if (!list_takes(list_of(object), record_scope::eAnywhere, error))
		{
			return false;
		}

		if (firstQuery > tracked->queryCount || queryCount > tracked->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resetQueryPool runs past the end of the pool");
		}

		tracked->heap->invalidateCounterRange(NS::Range::Make(firstQuery, queryCount));

		return succeed(error);
	}

	namespace
	{
		[[nodiscard]] MTL::RenderStages render_stage_for(const flags<stage> stages) AZO_NOEXCEPT
		{
			const flags<stage> beyondVertex = stages & ~(flags<stage>(stage::eIndirectFetch) | stage::eVertexWork);

			return !stages.empty() && beyondVertex.empty() ? MTL::RenderStageVertex : MTL::RenderStageFragment;
		}
	} // namespace

	bool metal4_cmd_write_timestamp(void * impl, query_pool_handle pool, const std::uint32_t query, const flags<stage> stage, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object				= static_cast<metal4_object *>(impl);
		cmd_list * list				= list_of(object);
		metal4_query_pool * tracked = resolve_query_pool(object->owner, pool);
		if (tracked == nullptr || tracked->heap.get() == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "writeTimestamp names a query pool this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= tracked->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "writeTimestamp names a query past the end of the pool");
		}

		if (list->renderEncoder.get() != nullptr || list->computeEncoder.get() != nullptr)
		{
			if (list->timestampFence.get() == nullptr)
			{
				list->timestampFence = NS::TransferPtr(object->owner->device->newFence());
				if (list->timestampFence.get() == nullptr)
				{
					return fail(error, error_code::eNativeApiError, "Metal 4 timestamp fence allocation failed");
				}
			}

			list->wroteEncoderTimestamps = true;
		}

		if (list->renderEncoder.get() != nullptr)
		{
			// A Fragment stamp in an encoder with no draws may never be written.
			const MTL::RenderStages after = list->scopeDrew ? render_stage_for(stage) : MTL::RenderStageVertex;
			list->renderEncoder->writeTimestamp(MTL4::TimestampGranularityPrecise, after, tracked->heap.get(), query);
			return succeed(error);
		}

		if (list->computeEncoder.get() != nullptr)
		{
			list->computeEncoder->writeTimestamp(MTL4::TimestampGranularityPrecise, tracked->heap.get(), query);
			return succeed(error);
		}

		list->commandBuffer->writeTimestampIntoHeap(tracked->heap.get(), query);

		return succeed(error);
	}

	bool metal4_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.setPassTimestamps");

		auto * object				= static_cast<metal4_object *>(impl);
		cmd_list * list				= list_of(object);
		metal4_query_pool * tracked = nullptr;
		if (writes != nullptr)
		{
			tracked = resolve_query_pool(object->owner, writes->pool);
			if (tracked == nullptr || tracked->heap.get() == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "pass timestamp writes name a query pool this device never created");
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (tracked != nullptr && ((writes->beginQuery != InvalidIndex && writes->beginQuery >= tracked->queryCount) ||
									  (writes->endQuery != InvalidIndex && writes->endQuery >= tracked->queryCount)))
		{
			return fail(error, error_code::eInvalidArgument, "pass timestamp writes name a query past the end of the pool");
		}

		const bool wasSampled = list->passScope.open && list->passScope.sampled;
		if (wasSampled && list->passScope.writes.endQuery != InvalidIndex)
		{
			write_pass_timestamp(list, list->passScope.writes.endQuery);
		}

		if (sampled != nullptr)
		{
			*sampled = wasSampled;
		}

		list->passScope = {};
		list->passHeap.reset();

		if (tracked != nullptr)
		{
			list->passHeap	= tracked->heap;
			list->passScope = pass_timestamp_scope{
				.writes = *writes,
				.open	= true,
			};
		}

		return succeed(error);
	}

	bool metal4_cmd_begin_query(void * impl, query_pool_handle /*unused*/, std::uint32_t /*unused*/, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_DISCARD(impl);

		return fail(error, error_code::eUnsupportedFeature, "Metal implements timestamp queries only, and a scoped query is not one");
	}

	bool metal4_cmd_end_query(void * impl, query_pool_handle /*unused*/, std::uint32_t /*unused*/, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_DISCARD(impl);

		return fail(error, error_code::eUnsupportedFeature, "Metal implements timestamp queries only, and a scoped query is not one");
	}

	bool metal4_cmd_resolve_query_data(void * impl, query_pool_handle pool, const std::uint32_t firstQuery, const std::uint32_t queryCount, buffer_handle dst,
		const std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.resolveQueryData");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);

		metal4_query_pool * tracked = resolve_query_pool(device, pool);
		MTL::Buffer * destination	= resolve_buffer(device, dst);
		if (tracked == nullptr || tracked->heap.get() == nullptr || destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveQueryData names a handle this device never created");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (firstQuery > tracked->queryCount || queryCount > tracked->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resolveQueryData runs past the end of the pool");
		}

		end_active_encoders(list);

		const std::uint64_t entrySize = device->device->sizeOfCounterHeapEntry(MTL4::CounterHeapTypeTimestamp);
		const std::uint64_t bytes	  = entrySize * queryCount;

		if (dstOffset > destination->length() || bytes > destination->length() - dstOffset)
		{
			return fail(error, error_code::eInvalidArgument, "resolveQueryData writes past the end of the destination buffer");
		}

		if (list->timestampFence.get() == nullptr)
		{
			list->timestampFence = NS::TransferPtr(device->device->newFence());
			if (list->timestampFence.get() == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal 4 timestamp fence allocation failed");
			}
		}

		MTL4::ComputeCommandEncoder * encoder = begin_compute(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
		encoder->updateFence(list->timestampFence.get(), MTL::StageBlit);
		end_active_encoders(list);

		const MTL4::BufferRange range = MTL4::BufferRange::Make(destination->gpuAddress() + dstOffset, bytes);

		list->commandBuffer->resolveCounterHeap(tracked->heap.get(), NS::Range::Make(firstQuery, queryCount), range, list->timestampFence.get(), nullptr);

		return succeed(error);
	}

} // namespace azo::rhi::metal4

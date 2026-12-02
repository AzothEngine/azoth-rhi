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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSRange.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Metal/MTLBlitCommandEncoder.hpp>
#include <Metal/MTLBlitPass.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCounters.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLResource.hpp>

#include <cstdint>
#include <utility>

namespace azo::rhi::metal
{
	[[nodiscard]] metal_query_pool * resolve_query_pool(metal_device * device, query_pool_handle handle) AZO_NOEXCEPT
	{
		return device->queryPools.resolve(handle, HandleAlreadyChecked);
	}

	query_pool_handle metal_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createQueryPool");

		auto * device = static_cast<metal_device *>(impl);

		if (desc.type != query_type::eTimestamp)
		{
			return fail_value<query_pool_handle>(
				error, error_code::eUnsupportedFeature, "Metal implements timestamp query pools only, and this pool asked for another type");
		}

		if (device->timestampCounterSet.get() == nullptr)
		{
			return fail_value<query_pool_handle>(error, error_code::eUnsupportedFeature, "this Metal adapter exposes no timestamp counter set");
		}

		if (desc.queryCount == 0)
		{
			return fail_value<query_pool_handle>(error, error_code::eInvalidArgument, "query pool creation asked for no queries");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool				= NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		const NS::SharedPtr<MTL::CounterSampleBufferDescriptor> sbd = NS::TransferPtr(MTL::CounterSampleBufferDescriptor::alloc()->init());
		sbd->setCounterSet(device->timestampCounterSet.get());
		sbd->setSampleCount(desc.queryCount);
		sbd->setStorageMode(MTL::StorageModePrivate);
		if (desc.debugName != nullptr)
		{
			sbd->setLabel(NS::String::string(desc.debugName, NS::UTF8StringEncoding));
		}

		NS::Error * nativeError						= nullptr;
		NS::SharedPtr<MTL::CounterSampleBuffer> buf = NS::TransferPtr(device->device->newCounterSampleBuffer(sbd.get(), &nativeError));
		if (buf.get() == nullptr)
		{
			return fail_value<query_pool_handle>(error, error_code::eNativeApiError, "MTLDevice::newCounterSampleBuffer failed");
		}

		return return_value(device->queryPools.store(metal_query_pool{
								.sampleBuffer = std::move(buf),
								.type		  = desc.type,
								.queryCount	  = desc.queryCount,
							}),
			error);
	}

	bool metal_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.calibrateTimestamp");
		auto * device = static_cast<metal_device *>(impl);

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

		out->queueType				 = queueType;
		out->gpuTimestamp			 = cpu != 0 || gpu != 0 ? gpu : 0;
		out->cpuTimestampNanoseconds = cpu;
		out->gpuPeriodNanoseconds	 = device->caps.timestampPeriodNanoseconds;
		out->calibrated				 = cpu != 0 || gpu != 0;

		return succeed(error);
	}

	bool metal_cmd_reset_query_pool(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.resetQueryPool");
		auto * object			   = static_cast<metal_object *>(impl);
		metal_query_pool * tracked = resolve_query_pool(object->owner, pool);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resetQueryPool names a query pool this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (firstQuery > tracked->queryCount || queryCount > tracked->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resetQueryPool runs past the end of the pool");
		}

		return succeed(error);
	}

	bool metal_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, [[maybe_unused]] flags<stage> stage, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object			   = static_cast<metal_object *>(impl);
		metal_device * device	   = object->owner;
		metal_query_pool * tracked = resolve_query_pool(device, pool);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "writeTimestamp names a query pool this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= tracked->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "writeTimestamp names a query past the end of the pool");
		}

		metal_cmd_list * rec = object->list;
		if (rec->renderEncoder.get() != nullptr)
		{
			if (!device->samplesAtDrawBoundary)
			{
				return fail(error,
					error_code::eUnsupportedFeature,
					"this Metal adapter samples counters at stage boundaries only, so a timestamp cannot be written inside a rendering scope. Time the "
					"scope with begin_rendering_desc::timestamps instead");
			}

			rec->renderEncoder->sampleCountersInBuffer(tracked->sampleBuffer.get(), query, false);
			return succeed(error);
		}

		if (rec->computeEncoder.get() != nullptr)
		{
			if (device->samplesAtDispatchBoundary)
			{
				rec->computeEncoder->sampleCountersInBuffer(tracked->sampleBuffer.get(), query, false);
				return succeed(error);
			}

			rec->end_encoders();
		}

		const NS::SharedPtr<NS::AutoreleasePool> autoreleasePool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		if (device->samplesAtStageBoundary)
		{
			if (rec->timestampFence.get() == nullptr)
			{
				rec->timestampFence = NS::TransferPtr(device->device->newFence());
				if (rec->timestampFence.get() == nullptr)
				{
					return fail(error, error_code::eNativeApiError, "Metal timestamp fence allocation failed");
				}
			}

			MTL::BlitPassDescriptor * pass = MTL::BlitPassDescriptor::alloc()->init();

			const NS::SharedPtr<MTL::BlitPassDescriptor> passGuard	   = NS::TransferPtr(pass);
			MTL::BlitPassSampleBufferAttachmentDescriptor * attachment = pass->sampleBufferAttachments()->object(0);
			attachment->setSampleBuffer(tracked->sampleBuffer.get());
			attachment->setStartOfEncoderSampleIndex(query);
			attachment->setEndOfEncoderSampleIndex(MTL::CounterDontSample);

			MTL::BlitCommandEncoder * encoder = rec->commandBuffer->blitCommandEncoder(pass);
			if (encoder == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal blit command encoder creation failed");
			}

			consume_alias_wait(rec, encoder);
			encoder->updateFence(rec->timestampFence.get());
			encoder->endEncoding();
			return succeed(error);
		}

		if (device->samplesAtBlitBoundary)
		{
			MTL::BlitCommandEncoder * encoder = new_blit_encoder(rec);
			if (encoder == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal blit command encoder creation failed");
			}

			consume_alias_wait(rec, encoder);
			encoder->sampleCountersInBuffer(tracked->sampleBuffer.get(), query, false);
			encoder->endEncoding();
			return succeed(error);
		}

		return fail(error, error_code::eUnsupportedFeature, "this Metal adapter samples counters at no point a timestamp write can reach");
	}

	bool metal_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.setPassTimestamps");

		auto * object			   = static_cast<metal_object *>(impl);
		metal_device * device	   = object->owner;
		metal_query_pool * tracked = nullptr;
		if (writes != nullptr)
		{
			tracked = resolve_query_pool(device, writes->pool);
			if (tracked == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "pass timestamp writes name a query pool this device never created");
			}
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (tracked != nullptr && ((writes->beginQuery != InvalidIndex && writes->beginQuery >= tracked->queryCount) ||
									  (writes->endQuery != InvalidIndex && writes->endQuery >= tracked->queryCount)))
		{
			return fail(error, error_code::eInvalidArgument, "pass timestamp writes name a query past the end of the pool");
		}

		metal_cmd_list * rec = object->list;
		if (!device->samplesAtStageBoundary)
		{
			return set_pass_timestamps_by_writes(rec->passScope.scope,
				writes,
				sampled,
				[impl, error](const query_pool_handle pool, const std::uint32_t query) AZO_NOEXCEPT
				{
					return metal_cmd_write_timestamp(impl, pool, query, stage::eAllCommands, error);
				});
		}

		rec->end_encoders();
		if (sampled != nullptr)
		{
			*sampled = rec->passScope.scope.open && rec->passScope.scope.sampled;
		}

		rec->passScope = {};
		if (tracked != nullptr)
		{
			rec->passScope.buffer = tracked->sampleBuffer;
			rec->passScope.scope  = pass_timestamp_scope{
				.writes = *writes,
				.open	= true,
			};
		}

		return succeed(error);
	}

	void metal_cmd_push_profile_zone(void * impl, void * context, const void * location) AZO_NOEXCEPT
	{
		metal_cmd_list * rec = static_cast<metal_object *>(impl)->list;
		if (rec == nullptr || rec->lifecycle != list_lifecycle::eRecording)
		{
			return;
		}

		detail_rhi::push_profile_zone(rec->profileZones,
			rec->renderEncoder.get() != nullptr,
			context,
			location,
			&detail_rhi::tracy_metal_retain,
			&detail_rhi::tracy_metal_release,
			[rec]() AZO_NOEXCEPT
			{
				rec->end_encoders();
			});
	}

	void metal_cmd_pop_profile_zone(void * impl) AZO_NOEXCEPT
	{
		metal_cmd_list * rec = static_cast<metal_object *>(impl)->list;
		if (rec == nullptr || rec->lifecycle != list_lifecycle::eRecording)
		{
			return;
		}

		detail_rhi::pop_profile_zone(rec->profileZones,
			rec->renderEncoder.get() != nullptr,
			[rec]() AZO_NOEXCEPT
			{
				rec->end_encoders();
			});
	}

	bool metal_cmd_begin_query(
		[[maybe_unused]] void * impl, [[maybe_unused]] query_pool_handle pool, [[maybe_unused]] std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		return fail(error, error_code::eUnsupportedFeature, "Metal implements timestamp queries only, and beginQuery serves the counting kinds");
	}

	bool metal_cmd_end_query(
		[[maybe_unused]] void * impl, [[maybe_unused]] query_pool_handle pool, [[maybe_unused]] std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		return fail(error, error_code::eUnsupportedFeature, "Metal implements timestamp queries only, and endQuery serves the counting kinds");
	}

	bool metal_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.resolveQueryData");
		auto * object			   = static_cast<metal_object *>(impl);
		metal_device * device	   = object->owner;
		metal_query_pool * tracked = resolve_query_pool(device, pool);
		MTL::Buffer * destination  = resolve_buffer(device, dst);
		if (tracked == nullptr || destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveQueryData names a handle this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (firstQuery > tracked->queryCount || queryCount > tracked->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resolveQueryData runs past the end of the pool");
		}

		const NS::SharedPtr<NS::AutoreleasePool> autoreleasePool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder						 = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->resolveCounters(tracked->sampleBuffer.get(), NS::Range::Make(firstQuery, queryCount), destination, dstOffset);
		encoder->endEncoding();

		return succeed(error);
	}

} // namespace azo::rhi::metal

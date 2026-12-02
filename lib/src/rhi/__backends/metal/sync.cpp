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

#include "azoth/rhi/commands/sync.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLBlitCommandEncoder.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCommandBuffer.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLTexture.hpp>

#include <memory>
#include <new>
#include <utility>

namespace azo::rhi::metal
{
	timeline_handle metal_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal_refuse_unexportable(desc.exportableHandleTypes,
				external_handle_type::eMtlSharedEvent,
				"Metal exports a timeline only through MTLSharedEventHandle, and this asked for another handle type",
				error))
		{
			return timeline_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal.createTimeline");

		auto * device = static_cast<metal_device *>(impl);

		MTL::SharedEvent * raw = device->device->newSharedEvent();
		if (raw == nullptr)
		{
			return fail_value<timeline_handle>(error, error_code::eNativeApiError, "Metal shared event creation failed");
		}

		NS::SharedPtr<MTL::SharedEvent> event = NS::TransferPtr(raw);
		event->setSignaledValue(desc.initialValue);

		const timeline_handle handle = device->timelines.store(metal_timeline{
			.event				   = std::move(event),
			.exportableHandleTypes = desc.exportableHandleTypes,
		});
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Metal timeline tracking failed");
		}

		return return_value(handle, error);
	}

	[[nodiscard]] MTL::Buffer * resolve_buffer(metal_device * device, buffer_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->buffers.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->buffer.get() : nullptr;
	}

	[[nodiscard]] MTL::Texture * resolve_texture(metal_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->textures.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->texture.get() : nullptr;
	}

	[[nodiscard]] rhi::format resolve_texture_format(metal_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		auto * const tracked = device->textures.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->format : format::eRGBA8UNorm;
	}

	[[nodiscard]] MTL::CommandBuffer * cmd_buffer_of(metal_object * object) AZO_NOEXCEPT
	{
		return (object->list != nullptr) ? object->list->commandBuffer.get() : nullptr;
	}

	void metal_cmd_list::end_encoders() AZO_NOEXCEPT
	{
		if (renderEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(this, renderEncoder.get());
			renderEncoder->endEncoding();
			renderEncoder.reset();
		}

		if (computeEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(this, computeEncoder.get());
			computeEncoder->endEncoding();
			computeEncoder.reset();
		}
	}

	// End encoders first. Releasing an unfinished Metal encoder is fatal.
	metal_cmd_list::~metal_cmd_list()
	{
		end_encoders();
	}

	void end_active_encoders(metal_object * object) AZO_NOEXCEPT
	{
		if (object->list == nullptr)
		{
			return;
		}

		object->list->end_encoders();
	}

	void release_cmd_buffer(metal_device * device, metal_cmd_list * rec, queue_type queueType) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.releaseCommandBuffer");
		if (rec == nullptr)
		{
			return;
		}

		rec->end_encoders();
		rec->profileZones.reset();
		rec->commandBuffer.reset();
		rec->lifecycle = list_lifecycle::eFresh;

		// holdsListSlot is clear if submission already released the slot.
		if (rec->holdsListSlot)
		{
			rec->holdsListSlot = false;
			device->openLists.close(queueType);
		}
	}

	void consume_alias_wait(metal_cmd_list * rec, MTL::RenderCommandEncoder * encoder) AZO_NOEXCEPT
	{
		if (rec->aliasWaitPending && encoder != nullptr)
		{
			encoder->waitForFence(rec->aliasFence.get(), MTL::RenderStageVertex);
			rec->aliasWaitPending = false;
		}
	}

	void consume_alias_wait(metal_cmd_list * rec, MTL::ComputeCommandEncoder * encoder) AZO_NOEXCEPT
	{
		if (rec->aliasWaitPending && encoder != nullptr)
		{
			encoder->waitForFence(rec->aliasFence.get());
			rec->aliasWaitPending = false;
		}
	}

	void consume_alias_wait(metal_cmd_list * rec, MTL::BlitCommandEncoder * encoder) AZO_NOEXCEPT
	{
		if (rec->aliasWaitPending && encoder != nullptr)
		{
			encoder->waitForFence(rec->aliasFence.get());
			rec->aliasWaitPending = false;
		}
	}

	bool pass_sample_indices(metal_cmd_list * rec, NS::UInteger & start, NS::UInteger & end) AZO_NOEXCEPT
	{
		pass_timestamp_scope & scope = rec->passScope.scope;
		if (!scope.open || rec->passScope.buffer.get() == nullptr)
		{
			return false;
		}

		start		  = !scope.sampled && scope.writes.beginQuery != InvalidIndex ? scope.writes.beginQuery : MTL::CounterDontSample;
		end			  = scope.writes.endQuery != InvalidIndex ? scope.writes.endQuery : MTL::CounterDontSample;
		scope.sampled = true;

		return true;
	}

	MTL::BlitCommandEncoder * new_blit_encoder(metal_cmd_list * rec) AZO_NOEXCEPT
	{
		const void * location = rec->profileZones.top();
		if (location == nullptr)
		{
			return rec->commandBuffer->blitCommandEncoder();
		}

		const NS::SharedPtr<MTL::BlitPassDescriptor> pass = NS::TransferPtr(MTL::BlitPassDescriptor::alloc()->init());
		detail_rhi::tracy_metal_zone zone;
		detail_rhi::tracy_metal_begin_blit(rec->profileZones.context, pass.get(), location, zone);
		MTL::BlitCommandEncoder * encoder = rec->commandBuffer->blitCommandEncoder(pass.get());
		zone.end();

		return encoder;
	}

	[[nodiscard]] MTL::BlitCommandEncoder * begin_blit(metal_object * object, rhi::error * error) AZO_NOEXCEPT
	{
		if (object->list->renderEncoder.get() != nullptr)
		{
			return fail_value<MTL::BlitCommandEncoder *>(
				error, error_code::eInvalidState, "a transfer command cannot be recorded inside a rendering scope, so record it between passes");
		}

		end_active_encoders(object);

		MTL::BlitCommandEncoder * encoder = nullptr;
		NS::UInteger start				  = MTL::CounterDontSample;
		NS::UInteger end				  = MTL::CounterDontSample;
		if (pass_sample_indices(object->list, start, end))
		{
			const NS::SharedPtr<MTL::BlitPassDescriptor> pass		   = NS::TransferPtr(MTL::BlitPassDescriptor::alloc()->init());
			MTL::BlitPassSampleBufferAttachmentDescriptor * attachment = pass->sampleBufferAttachments()->object(0);
			attachment->setSampleBuffer(object->list->passScope.buffer.get());
			attachment->setStartOfEncoderSampleIndex(start);
			attachment->setEndOfEncoderSampleIndex(end);
			encoder = object->list->commandBuffer->blitCommandEncoder(pass.get());
		}
		else
		{
			encoder = new_blit_encoder(object->list);
		}

		if (encoder == nullptr)
		{
			return fail_value<MTL::BlitCommandEncoder *>(error, error_code::eNativeApiError, "Metal blit command encoder creation failed");
		}

		consume_alias_wait(object->list, encoder);

		return encoder;
	}

	[[nodiscard]] metal_cmd_list * new_cmd_list(metal_device * device)
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.newCommandList");
		std::unique_ptr<metal_cmd_list> record{ new (std::nothrow) metal_cmd_list() };
		if (record == nullptr)
		{
			return nullptr;
		}

		metal_cmd_list * raw = record.get();

		if (!detail_rhi::try_push_back(device->cmdLists, std::move(record)))
		{
			return nullptr;
		}

		return raw;
	}

	binary_semaphore_handle metal_create_binary_semaphore(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal_refuse_unexportable(desc.exportableHandleTypes,
				external_handle_type::eMtlSharedEvent,
				"Metal exports a binary semaphore only through MTLSharedEventHandle, and this asked for another handle type",
				error))
		{
			return binary_semaphore_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal.createBinarySemaphore");

		auto * device		   = static_cast<metal_device *>(impl);
		MTL::SharedEvent * raw = device->device->newSharedEvent();
		if (raw == nullptr)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eNativeApiError, "Metal shared event creation failed");
		}

		NS::SharedPtr<MTL::SharedEvent> event = NS::TransferPtr(raw);
		event->setSignaledValue(0);

		const binary_semaphore_handle handle = device->binarySemaphores.store(metal_binary_semaphore{
			.event				   = std::move(event),
			.value				   = 0,
			.exportableHandleTypes = desc.exportableHandleTypes,
		});
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Metal binary semaphore tracking failed");
		}

		return return_value(handle, error);
	}

} // namespace azo::rhi::metal

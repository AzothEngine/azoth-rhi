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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLBlitCommandEncoder.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCommandBuffer.hpp>
#include <Metal/MTLCommandEncoder.hpp>
#include <Metal/MTLCommandQueue.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLResource.hpp>
#include <Metal/MTLTexture.hpp>
#include <Metal/MTLTypes.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace azo::rhi::metal
{
	bool metal_cmd_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.commandListBegin");
		auto * object		 = static_cast<metal_object *>(impl);
		metal_cmd_list * rec = object->list;

		metal_device * device			 = object->owner;
		MTL::CommandQueue * commandQueue = device->command_queue_for(object->queueType);
		if (commandQueue == nullptr)
		{
			return fail(error, error_code::eInvalidState, "Metal command list has no command queue for its type");
		}

		release_cmd_buffer(device, rec, object->queueType);

		if (!device->openLists.try_open(object->queueType))
		{
			return fail(error, error_code::eInvalidState, OpenListBudgetExhausted);
		}

		rec->holdsListSlot = true;

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::CommandBuffer * commandBuffer			  = commandQueue->commandBuffer();
		if (commandBuffer == nullptr)
		{
			rec->holdsListSlot = false;
			device->openLists.close(object->queueType);
			return fail(error, error_code::eNativeApiError, "Metal command buffer allocation failed");
		}

		rec->commandBuffer = NS::RetainPtr(commandBuffer);
		if (!rec->debugName.empty())
		{
			commandBuffer->setLabel(NS::String::string(rec->debugName.c_str(), NS::UTF8StringEncoding));
		}

		rec->keepAlive.clear();

		rec->aliasWaitPending = false;
		rec->debugLabelScopes.clear();
		rec->pendingEndTimestamp.reset();

		rec->boundIndexBuffer = nullptr;
		rec->boundIndexOffset = 0;
		rec->boundIndexType	  = MTL::IndexTypeUInt32;
		rec->boundPrimitive	  = MTL::PrimitiveTypeTriangle;
		rec->boundThreadGroup = MTL::Size{ 1, 1, 1 };
		rec->compute.reset();
		rec->passScope	  = {};
		rec->profileZones.reset();

		rec->lifecycle = list_lifecycle::eRecording;

		return succeed(error);
	}

	void pop_encoder_debug_groups(metal_cmd_list * rec, MTL::CommandEncoder * encoder) AZO_NOEXCEPT
	{
		if (encoder == nullptr)
		{
			return;
		}

		for (std::size_t index = rec->debugLabelScopes.size(); index-- > 0;)
		{
			if (azo::rhi::detail_rhi::at(rec->debugLabelScopes, index) != rec->encoderEpoch)
			{
				break;
			}

			encoder->popDebugGroup();
			azo::rhi::detail_rhi::at(rec->debugLabelScopes, index) = DebugScopeClosed;
		}
	}

	bool metal_cmd_end(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.commandListEnd");
		auto * object		 = static_cast<metal_object *>(impl);
		metal_cmd_list * rec = object->list;

		if (rec->renderEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(rec, rec->renderEncoder.get());
			if (rec->pendingEndTimestamp.get() != nullptr)
			{
				rec->renderEncoder->sampleCountersInBuffer(rec->pendingEndTimestamp.get(), rec->pendingEndQuery, false);
				rec->pendingEndTimestamp.reset();
			}

			rec->renderEncoder->endEncoding();
			rec->renderEncoder.reset();
		}

		if (rec->computeEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(rec, rec->computeEncoder.get());
			rec->computeEncoder->endEncoding();
			rec->computeEncoder.reset();
		}

		rec->profileZones.reset();
		rec->lifecycle = list_lifecycle::eEnded;

		return succeed(error);
	}

	bool metal_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.barriers");
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		for (const buffer_barrier & barrier : barriers.buffers)
		{
			const auto * tracked = device->buffers.resolve(barrier.buffer, true);
			if (tracked == nullptr || tracked->buffer.get() == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "buffer barrier with an invalid buffer handle");
			}
		}

		for (const texture_barrier & barrier : barriers.textures)
		{
			const auto * tracked = device->textures.resolve(barrier.texture, true);
			if (tracked == nullptr || tracked->texture.get() == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "texture barrier with an invalid texture handle");
			}
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		for (const buffer_barrier & barrier : barriers.buffers)
		{
			const std::uint64_t length = resolve_buffer(device, barrier.buffer)->length();
			if (detail_rhi::judge_buffer_range(barrier.offset, barrier.size, length) == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BufferRangeRule);
			}
		}

		for (const texture_barrier & barrier : barriers.textures)
		{
			const MTL::Texture * texture = resolve_texture(device, barrier.texture);
			const auto mips				 = static_cast<std::uint32_t>(texture->mipmapLevelCount());
			if (detail_rhi::judge_subresource_range(barrier.range, mips, texture_slices(texture)) == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::SubresourceRangeRule);
			}
		}

		return succeed(error);
	}

	bool metal_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.aliasBarriers");

		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		metal_cmd_list * rec  = object->list;

		for (const alias_barrier & barrier : barriers)
		{
			if ((barrier.beforeBuffer.is_valid() && device->buffers.resolve(barrier.beforeBuffer, true) == nullptr) ||
				(barrier.afterBuffer.is_valid() && device->buffers.resolve(barrier.afterBuffer, true) == nullptr) ||
				(barrier.beforeTexture.is_valid() && device->textures.resolve(barrier.beforeTexture, true) == nullptr) ||
				(barrier.afterTexture.is_valid() && device->textures.resolve(barrier.afterTexture, true) == nullptr))
			{
				return fail(error, error_code::eInvalidHandle, "aliasBarriers with an invalid resource handle");
			}
		}

		if (!list_takes(rec, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (barriers.empty())
		{
			return succeed(error);
		}

		if (rec->aliasFence.get() == nullptr)
		{
			rec->aliasFence = NS::TransferPtr(object->owner->device->newFence());
			if (rec->aliasFence.get() == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal alias fence allocation failed");
			}
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		if (rec->computeEncoder.get() != nullptr)
		{
			pop_encoder_debug_groups(rec, rec->computeEncoder.get());
			rec->computeEncoder->updateFence(rec->aliasFence.get());
			rec->computeEncoder->endEncoding();
			rec->computeEncoder.reset();
		}
		else
		{
			MTL::BlitCommandEncoder * encoder = new_blit_encoder(rec);
			if (encoder == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal blit command encoder creation failed");
			}

			encoder->updateFence(rec->aliasFence.get());
			encoder->endEncoding();
		}

		rec->aliasWaitPending = true;

		return succeed(error);
	}

	bool metal_cmd_begin_debug_label(void * impl, c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		 = static_cast<metal_object *>(impl);
		metal_cmd_list * rec = object->list;
		if (!list_takes(rec, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (!object->owner->debugLabels)
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		NS::String * label							  = NS::String::string(name == nullptr ? "" : name, NS::UTF8StringEncoding);

		MTL::CommandEncoder * encoder = rec->renderEncoder.get() != nullptr ? static_cast<MTL::CommandEncoder *>(rec->renderEncoder.get())
																			: static_cast<MTL::CommandEncoder *>(rec->computeEncoder.get());
		if (!detail_rhi::try_push_back(rec->debugLabelScopes, encoder != nullptr ? rec->encoderEpoch : DebugScopeCommandBuffer))
		{
			return fail(error, error_code::eOutOfHostMemory, "Metal debug label tracking allocation failed");
		}

		if (encoder != nullptr)
		{
			encoder->pushDebugGroup(label);
		}
		else
		{
			rec->commandBuffer->pushDebugGroup(label);
		}

		return succeed(error);
	}

	bool metal_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		 = static_cast<metal_object *>(impl);
		metal_cmd_list * rec = object->list;
		if (!list_takes(rec, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (!object->owner->debugLabels)
		{
			return succeed(error);
		}

		if (rec->debugLabelScopes.empty())
		{
			return fail(error, error_code::eValidationFailed, "endDebugLabel without a matching beginDebugLabel");
		}

		const std::uint64_t opened = rec->debugLabelScopes.back();
		rec->debugLabelScopes.pop_back();

		if (opened == DebugScopeClosed)
		{
			return succeed(error);
		}

		if (opened == DebugScopeCommandBuffer)
		{
			rec->commandBuffer->popDebugGroup();
			return succeed(error);
		}

		MTL::CommandEncoder * live = rec->renderEncoder.get() != nullptr ? static_cast<MTL::CommandEncoder *>(rec->renderEncoder.get())
																		 : static_cast<MTL::CommandEncoder *>(rec->computeEncoder.get());
		if (live != nullptr && opened == rec->encoderEpoch)
		{
			live->popDebugGroup();
		}

		return succeed(error);
	}

	bool metal_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.copyBuffer");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Buffer * source	  = resolve_buffer(device, src);
		MTL::Buffer * destination = resolve_buffer(device, dst);
		if (source == nullptr || destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBuffer names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->copyFromBuffer(source, srcOffset, destination, dstOffset, size);
		encoder->endEncoding();

		return succeed(error);
	}

	bool metal_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.copyBufferToTexture");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Texture * texture = resolve_texture(device, dst);
		MTL::Buffer * buffer   = resolve_buffer(device, src);
		if (texture == nullptr || buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBufferToTexture names a resource this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const rhi::format format = resolve_texture_format(device, dst);
		if (!detail_rhi::has_linear_layout(format))
		{
			return fail(error, error_code::eUnsupportedFeature, "copyBufferToTexture on a combined depth-stencil format, whose aspects copy separately");
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const std::uint32_t rowTexels	 = region.bufferRowLength != 0 ? region.bufferRowLength : region.textureExtent.width;
			const std::uint32_t imageRows	 = region.bufferImageHeight != 0 ? region.bufferImageHeight : region.textureExtent.height;
			const auto bytesPerRow			 = static_cast<NS::UInteger>(detail_rhi::tight_row_pitch(format, rowTexels));
			const NS::UInteger bytesPerImage = bytesPerRow * detail_rhi::block_rows(format, imageRows);
			encoder->copyFromBuffer(buffer,
				region.bufferOffset,
				bytesPerRow,
				bytesPerImage,
				MTL::Size::Make(region.textureExtent.width, region.textureExtent.height, region.textureExtent.depth),
				texture,
				region.subresource.layer,
				region.subresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.textureOffset.x),
					static_cast<NS::UInteger>(region.textureOffset.y),
					static_cast<NS::UInteger>(region.textureOffset.z)));
		}

		encoder->endEncoding();

		return succeed(error);
	}

	bool metal_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.copyTextureToBuffer");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Texture * texture = resolve_texture(device, src);
		MTL::Buffer * buffer   = resolve_buffer(device, dst);
		if (texture == nullptr || buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTextureToBuffer names a resource this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const rhi::format format = resolve_texture_format(device, src);
		if (!detail_rhi::has_linear_layout(format))
		{
			return fail(error, error_code::eUnsupportedFeature, "copyTextureToBuffer on a combined depth-stencil format, whose aspects copy separately");
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const std::uint32_t rowTexels	 = region.bufferRowLength != 0 ? region.bufferRowLength : region.textureExtent.width;
			const std::uint32_t imageRows	 = region.bufferImageHeight != 0 ? region.bufferImageHeight : region.textureExtent.height;
			const auto bytesPerRow			 = static_cast<NS::UInteger>(detail_rhi::tight_row_pitch(format, rowTexels));
			const NS::UInteger bytesPerImage = bytesPerRow * detail_rhi::block_rows(format, imageRows);
			encoder->copyFromTexture(texture,
				region.subresource.layer,
				region.subresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.textureOffset.x),
					static_cast<NS::UInteger>(region.textureOffset.y),
					static_cast<NS::UInteger>(region.textureOffset.z)),
				MTL::Size::Make(region.textureExtent.width, region.textureExtent.height, region.textureExtent.depth),
				buffer,
				region.bufferOffset,
				bytesPerRow,
				bytesPerImage);
		}

		encoder->endEncoding();

		return succeed(error);
	}

	bool metal_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.copyTexture");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Texture * source	   = resolve_texture(device, src);
		MTL::Texture * destination = resolve_texture(device, dst);
		if (source == nullptr || destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTexture names a texture this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		for (const texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			encoder->copyFromTexture(source,
				region.srcSubresource.layer,
				region.srcSubresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.srcOffset.x),
					static_cast<NS::UInteger>(region.srcOffset.y),
					static_cast<NS::UInteger>(region.srcOffset.z)),
				MTL::Size::Make(region.extent.width, region.extent.height, region.extent.depth),
				destination,
				region.dstSubresource.layer,
				region.dstSubresource.mip,
				MTL::Origin::Make(static_cast<NS::UInteger>(region.dstOffset.x),
					static_cast<NS::UInteger>(region.dstOffset.y),
					static_cast<NS::UInteger>(region.dstOffset.z)));
		}

		encoder->endEncoding();

		return succeed(error);
	}

	bool metal_blit(void * impl, [[maybe_unused]] texture_handle dst, [[maybe_unused]] texture_handle src,
		[[maybe_unused]] std::span<const texture_blit> regions, [[maybe_unused]] filter filter, rhi::error * error) AZO_NOEXCEPT
	{
		[[maybe_unused]] auto * object = static_cast<metal_object *>(impl);

		return fail(error, error_code::eUnsupportedFeature, "Metal has no scaled blit; use generateMips or a compute downsample");
	}

	bool metal_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.generateMips");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Texture * tex = resolve_texture(device, texture);
		if (tex == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "generateMips names a texture this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (tex->mipmapLevelCount() <= 1)
		{
			return succeed(error);
		}

		auto * const tracked = device->textures.resolve(texture, HandleAlreadyChecked);
		if (tracked != nullptr && (is_compressed_format(tracked->format) || is_integer_format(tracked->format) || is_depth_format(tracked->format)))
		{
			return fail(
				error, error_code::eUnsupportedFeature, "generateMips needs a linear-filterable, renderable format (not block-compressed, integer, or depth)");
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->generateMipmaps(tex);
		encoder->endEncoding();

		return succeed(error);
	}

	bool metal_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.clearBuffer");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::Buffer * destination = resolve_buffer(device, buffer);
		if (destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearBuffer names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const detail_rhi::buffer_fill fill = detail_rhi::resolve_buffer_fill(offset, size, destination->length());
		if (fill.verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::BufferFillRule);
		}

		if (fill.verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		const std::uint64_t bytes		   = fill.bytes;
		NS::SharedPtr<MTL::Buffer> staging = NS::TransferPtr(device->device->newBuffer(bytes, MTL::ResourceStorageModeShared));
		if (staging.get() == nullptr)
		{
			return fail(error, error_code::eOutOfDeviceMemory, "Metal clear staging buffer allocation failed");
		}

		auto * words				  = static_cast<std::uint32_t *>(staging->contents());
		const std::uint64_t wordCount = bytes / detail_rhi::BufferFillWord;
		std::ranges::fill(std::span(words, wordCount), value);

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::BlitCommandEncoder * encoder			  = begin_blit(object, error);
		if (encoder == nullptr)
		{
			return false;
		}

		encoder->copyFromBuffer(staging.get(), 0, destination, offset, bytes);
		encoder->endEncoding();
		object->list->keepAlive.push_back(std::move(staging));

		return succeed(error);
	}

	bool metal_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.clearTexture");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::CommandBuffer * commandBuffer = cmd_buffer_of(object);
		const metal_texture_slot * slot = device->textures.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr || slot->texture.get() == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearTexture names a texture this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (!detail_rhi::clears_as_color(slot->format))
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearFormatRule);
		}

		MTL::Texture * tex = slot->texture.get();

		if (!slot->usage.contains(texture_usage::eColorAttachment))
		{
			return fail(error, error_code::eInvalidArgument, "clearTexture needs a texture usable as a color attachment, which is what Metal clears through");
		}

		const auto textureMips			  = static_cast<std::uint32_t>(tex->mipmapLevelCount());
		const std::uint32_t textureLayers = texture_slices(tex);
		const detail_rhi::work_verdict verdict = detail_rhi::judge_clear_ranges(ranges, textureMips, textureLayers);
		if (verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearRangeRule);
		}

		if (verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		end_active_encoders(object);
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		for (const texture_subresource_range & range : ranges)
		{
			if (detail_rhi::judge_clear_range(range, textureMips, textureLayers) == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const std::uint32_t mipCount   = range.mipCount == AllMips ? textureMips - range.baseMip : range.mipCount;
			const std::uint32_t layerCount = range.layerCount == AllLayers ? textureLayers - range.baseLayer : range.layerCount;

			for (std::uint32_t mip = range.baseMip; mip < range.baseMip + mipCount; ++mip)
			{
				for (std::uint32_t layer = range.baseLayer; layer < range.baseLayer + layerCount; ++layer)
				{
					MTL::RenderPassDescriptor * pass						 = MTL::RenderPassDescriptor::alloc()->init();
					const NS::SharedPtr<MTL::RenderPassDescriptor> passGuard = NS::TransferPtr(pass);

					MTL::RenderPassColorAttachmentDescriptor * attachment = pass->colorAttachments()->object(0);
					attachment->setTexture(tex);
					attachment->setLevel(mip);
					attachment->setSlice(layer);
					attachment->setLoadAction(MTL::LoadActionClear);
					attachment->setStoreAction(MTL::StoreActionStore);
					attachment->setClearColor(MTL::ClearColor::Make(color.r, color.g, color.b, color.a));

					detail_rhi::tracy_metal_zone zone;
					detail_rhi::tracy_metal_begin_render(object->list->profileZones.context, pass, object->list->profileZones.top(), zone);
					MTL::RenderCommandEncoder * encoder = commandBuffer->renderCommandEncoder(pass);
					zone.end();

					if (encoder == nullptr)
					{
						return fail(error, error_code::eNativeApiError, "Metal clear render command encoder creation failed");
					}

					consume_alias_wait(object->list, encoder);
					encoder->endEncoding();
				}
			}
		}

		return succeed(error);
	}

	bool metal_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.resolveTexture");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::CommandBuffer * commandBuffer = cmd_buffer_of(object);
		MTL::Texture * source	   = resolve_texture(device, src);
		MTL::Texture * destination = resolve_texture(device, dst);
		if (source == nullptr || destination == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveTexture names a texture this device never created");
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (detail_rhi::is_empty(regions))
		{
			return succeed(error);
		}

		end_active_encoders(object);
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		for (const texture_resolve & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const bool wholeSlice = region.srcOffset.x == 0 && region.srcOffset.y == 0 && region.srcOffset.z == 0 && region.dstOffset.x == 0 &&
									region.dstOffset.y == 0 && region.dstOffset.z == 0 &&
									region.extent.width == static_cast<std::uint32_t>(source->width() >> region.srcSubresource.mip) &&
									region.extent.height == static_cast<std::uint32_t>(source->height() >> region.srcSubresource.mip);
			if (!wholeSlice)
			{
				return fail(error, error_code::eUnsupportedFeature, "Metal resolveTexture resolves a whole subresource, not a sub-rectangle");
			}

			MTL::RenderPassDescriptor * pass						 = MTL::RenderPassDescriptor::alloc()->init();
			const NS::SharedPtr<MTL::RenderPassDescriptor> passGuard = NS::TransferPtr(pass);

			MTL::RenderPassColorAttachmentDescriptor * attachment = pass->colorAttachments()->object(0);
			attachment->setTexture(source);
			attachment->setLevel(region.srcSubresource.mip);
			attachment->setSlice(region.srcSubresource.layer);
			attachment->setLoadAction(MTL::LoadActionLoad);
			attachment->setStoreAction(MTL::StoreActionMultisampleResolve);
			attachment->setResolveTexture(destination);
			attachment->setResolveLevel(region.dstSubresource.mip);
			attachment->setResolveSlice(region.dstSubresource.layer);

			detail_rhi::tracy_metal_zone zone;
			detail_rhi::tracy_metal_begin_render(object->list->profileZones.context, pass, object->list->profileZones.top(), zone);
			MTL::RenderCommandEncoder * encoder = commandBuffer->renderCommandEncoder(pass);
			zone.end();

			if (encoder == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal resolve render command encoder creation failed");
			}

			consume_alias_wait(object->list, encoder);
			encoder->endEncoding();
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal

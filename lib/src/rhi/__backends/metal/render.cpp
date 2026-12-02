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

#include "azoth/rhi/commands/render.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/descriptors.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCommandBuffer.hpp>
#include <Metal/MTLComputeCommandEncoder.hpp>
#include <Metal/MTLCounters.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLTexture.hpp>

#include <cstdint>

namespace azo::rhi::metal
{
	bool metal_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.beginRendering");

		auto * object					   = static_cast<metal_object *>(impl);
		metal_device * device			   = object->owner;
		MTL::CommandBuffer * commandBuffer = cmd_buffer_of(object);

		const NS::SharedPtr<NS::AutoreleasePool> pool			 = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::RenderPassDescriptor * pass						 = MTL::RenderPassDescriptor::alloc()->init();
		const NS::SharedPtr<MTL::RenderPassDescriptor> passGuard = NS::TransferPtr(pass);

		std::uint32_t colorIndex = 0;
		for (const rendering_attachment & color : desc.colors)
		{
			MTL::Texture * view = resolve_texture_view(device, color.view);
			if (view == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering color attachment names an unknown texture view");
			}

			MTL::RenderPassColorAttachmentDescriptor * attachment = pass->colorAttachments()->object(colorIndex);
			attachment->setTexture(view);
			attachment->setLoadAction(metal_load_action(color.load));
			attachment->setStoreAction(metal_store_action(color.store));
			attachment->setClearColor(MTL::ClearColor::Make(color.clearColor.r, color.clearColor.g, color.clearColor.b, color.clearColor.a));
			++colorIndex;
		}

		if (desc.depthStencil != nullptr)
		{
			MTL::Texture * view = resolve_texture_view(device, desc.depthStencil->view);
			if (view == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering depth attachment names an unknown texture view");
			}

			MTL::RenderPassDepthAttachmentDescriptor * depth = pass->depthAttachment();
			depth->setTexture(view);
			depth->setLoadAction(metal_load_action(desc.depthStencil->load));
			depth->setStoreAction(metal_store_action(desc.depthStencil->store));
			depth->setClearDepth(desc.depthStencil->clearDepthStencil.depth);
		}

		metal_query_pool * timestamps = nullptr;
		if (desc.timestamps != nullptr)
		{
			timestamps = resolve_query_pool(device, desc.timestamps->pool);
			if (timestamps == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering timestamp writes name a query pool this device never created");
			}
		}

		if (!list_takes(object->list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (timestamps != nullptr)
		{
			if ((desc.timestamps->beginQuery != InvalidIndex && desc.timestamps->beginQuery >= timestamps->queryCount) ||
				(desc.timestamps->endQuery != InvalidIndex && desc.timestamps->endQuery >= timestamps->queryCount))
			{
				return fail(error, error_code::eInvalidArgument, "rendering timestamp writes name a query past the end of the pool");
			}

			if (device->samplesAtStageBoundary)
			{
				const NS::UInteger begin = desc.timestamps->beginQuery != InvalidIndex ? desc.timestamps->beginQuery : MTL::CounterDontSample;
				const NS::UInteger end	 = desc.timestamps->endQuery != InvalidIndex ? desc.timestamps->endQuery : MTL::CounterDontSample;

				MTL::RenderPassSampleBufferAttachmentDescriptor * attachment = pass->sampleBufferAttachments()->object(0);
				attachment->setSampleBuffer(timestamps->sampleBuffer.get());
				attachment->setStartOfVertexSampleIndex(begin);
				attachment->setStartOfFragmentSampleIndex(MTL::CounterDontSample);
				attachment->setEndOfVertexSampleIndex(end);
				attachment->setEndOfFragmentSampleIndex(end);
			}
		}

		end_active_encoders(object);
		detail_rhi::tracy_metal_zone zone;
		// A pass may write only its highest sample buffer slot. Pass timestamps keep it.
		if (timestamps == nullptr)
		{
			detail_rhi::tracy_metal_begin_render(object->list->profileZones.context, pass, object->list->profileZones.top(), zone);
		}

		MTL::RenderCommandEncoder * encoder = commandBuffer->renderCommandEncoder(pass);
		zone.end();

		if (encoder == nullptr)
		{
			return fail(error, error_code::eNativeApiError, "Metal render command encoder creation failed");
		}

		consume_alias_wait(object->list, encoder);
		object->list->renderEncoder = NS::RetainPtr(encoder);
		++object->list->encoderEpoch;

		if (timestamps != nullptr && !device->samplesAtStageBoundary && device->samplesAtDrawBoundary)
		{
			if (desc.timestamps->beginQuery != InvalidIndex)
			{
				encoder->sampleCountersInBuffer(timestamps->sampleBuffer.get(), desc.timestamps->beginQuery, false);
			}

			if (desc.timestamps->endQuery != InvalidIndex)
			{
				object->list->pendingEndTimestamp = timestamps->sampleBuffer;
				object->list->pendingEndQuery	  = desc.timestamps->endQuery;
			}
		}

		return succeed(error);
	}

	bool metal_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.endRendering");
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (object->list->pendingEndTimestamp.get() != nullptr)
		{
			object->list->renderEncoder->sampleCountersInBuffer(object->list->pendingEndTimestamp.get(), object->list->pendingEndQuery, false);
			object->list->pendingEndTimestamp.reset();
		}

		pop_encoder_debug_groups(object->list, object->list->renderEncoder.get());
		object->list->renderEncoder->endEncoding();
		object->list->renderEncoder.reset();

		return succeed(error);
	}

	bool metal_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		const auto * tracked  = device->graphicsPipelines.resolve(pipeline, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setGraphicsPipeline names a pipeline this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setGraphicsPipeline outside a rendering scope");
		}

		const metal_graphics_pipeline & pipe = (*tracked);
		MTL::RenderCommandEncoder * encoder	 = object->list->renderEncoder.get();
		encoder->setRenderPipelineState(pipe.state.get());
		encoder->setCullMode(pipe.cull);
		encoder->setFrontFacingWinding(pipe.winding);
		encoder->setTriangleFillMode(pipe.fill);
		if (pipe.depthStencil.get() != nullptr)
		{
			encoder->setDepthStencilState(pipe.depthStencil.get());
		}

		if (pipe.depthBiasEnable)
		{
			encoder->setDepthBias(pipe.depthBiasConstant, pipe.depthBiasSlope, pipe.depthBiasClamp);
		}

		object->list->boundPrimitive = pipe.primitive;

		return succeed(error);
	}

	bool metal_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setViewport outside a rendering scope");
		}

		double originY = viewport.y;
		double height  = viewport.height;
		if (get_clip_space() == clip_space_convention::eYDown)
		{
			originY = static_cast<double>(viewport.y) + static_cast<double>(viewport.height);
			height	= -static_cast<double>(viewport.height);
		}

		const MTL::Viewport vp
		{
			.originX = viewport.x,
			.originY = originY,
			.width	 = viewport.width,
			.height	 = height,
			.znear	 = viewport.minDepth,
			.zfar	 = viewport.maxDepth,
		};
		object->list->renderEncoder->setViewport(vp);

		return succeed(error);
	}

	bool metal_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setScissor outside a rendering scope");
		}

		const MTL::ScissorRect rect
		{
			.x		= static_cast<NS::UInteger>(scissor.x),
			.y		= static_cast<NS::UInteger>(scissor.y),
			.width	= scissor.width,
			.height = scissor.height,
		};
		object->list->renderEncoder->setScissorRect(rect);

		return succeed(error);
	}

	bool metal_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setBlendConstants outside a rendering scope");
		}

		object->list->renderEncoder->setBlendColor(r, g, b, a);

		return succeed(error);
	}

	bool metal_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setStencilReference outside a rendering scope");
		}

		object->list->renderEncoder->setStencilReferenceValue(reference);

		return succeed(error);
	}

	bool metal_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setDepthBias outside a rendering scope");
		}

		object->list->renderEncoder->setDepthBias(constantFactor, slopeFactor, clamp);

		return succeed(error);
	}

	bool metal_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		MTL::Buffer * resolved = resolve_buffer(device, buffer);
		if (resolved == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setVertexBuffer names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (object->list == nullptr || object->list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setVertexBuffer outside a rendering scope");
		}

		object->list->renderEncoder->setVertexBuffer(resolved, offset, MetalVertexBufferBase + slot);

		return succeed(error);
	}

	bool metal_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal_object *>(impl);
		metal_device * device  = object->owner;
		MTL::Buffer * resolved = resolve_buffer(device, buffer);
		if (resolved == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setIndexBuffer names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		object->list->boundIndexBuffer = resolved;
		object->list->boundIndexOffset = offset;
		object->list->boundIndexType   = index32 ? MTL::IndexTypeUInt32 : MTL::IndexTypeUInt16;

		return succeed(error);
	}

	bool metal_push_constants(void * impl, [[maybe_unused]] const pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset,
		std::uint32_t size, const void * data, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		if (offset != 0)
		{
			return fail(error, error_code::eUnsupportedFeature, "Metal pushConstants only supports a full update from offset 0");
		}

		constexpr std::uint32_t index = MetalPushConstantIndex;
		if (MTL::RenderCommandEncoder * render = object->list->renderEncoder.get(); render != nullptr)
		{
			if (stages.contains(shader_stage::eVertex))
			{
				render->setVertexBytes(data, size, index);
			}

			if (stages.contains(shader_stage::eFragment))
			{
				render->setFragmentBytes(data, size, index);
			}

			return succeed(error);
		}

		if (!ensure_compute_encoder(object, error))
		{
			return false;
		}

		MTL::ComputeCommandEncoder * compute = object->list->computeEncoder.get();
		if (compute == nullptr)
		{
			return fail(error, error_code::eInvalidState, "pushConstants outside a render or compute scope");
		}

		if (!record_compute_push_constants(object->list, data, size))
		{
			return fail(error, error_code::eOutOfHostMemory, "the compute push constants could not be recorded");
		}

		compute->setBytes(data, size, index);

		return succeed(error);
	}

	bool metal_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT
	{
		auto * object = static_cast<metal_object *>(impl);
		if (!list_takes(object->list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		object->list->renderEncoder->drawPrimitives(object->list->boundPrimitive, firstVertex, vertexCount, instanceCount, firstInstance);

		return succeed(error);
	}

	bool metal_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_cmd_list * list = object->list;
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->boundIndexBuffer == nullptr)
		{
			return fail(error, error_code::eInvalidState, "drawIndexed without a bound index buffer");
		}

		const std::uint64_t indexSize	= (list->boundIndexType == MTL::IndexTypeUInt32) ? 4 : 2;
		const std::uint64_t indexOffset = list->boundIndexOffset + (static_cast<std::uint64_t>(firstIndex) * indexSize);
		list->renderEncoder->drawIndexedPrimitives(
			list->boundPrimitive, indexCount, list->boundIndexType, list->boundIndexBuffer, indexOffset, instanceCount, vertexOffset, firstInstance);

		return succeed(error);
	}

	bool metal_draw_indirect(void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		MTL::Buffer * indirect = resolve_buffer(device, args);
		if (indirect == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndirect names a buffer this device never created");
		}

		if (!list_takes(object->list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		constexpr std::uint32_t indirectArgsSize = 16;
		const std::uint64_t step				 = stride != 0 ? stride : indirectArgsSize;
		MTL::RenderCommandEncoder * encoder		 = object->list->renderEncoder.get();
		for (std::uint32_t draw = 0; draw < drawCount; ++draw)
		{
			encoder->drawPrimitives(object->list->boundPrimitive, indirect, offset + (static_cast<std::uint64_t>(draw) * step));
		}

		return succeed(error);
	}

	bool metal_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		  = static_cast<metal_object *>(impl);
		metal_device * device = object->owner;
		metal_cmd_list * list = object->list;
		MTL::Buffer * indirect = resolve_buffer(device, args);
		if (indirect == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndexedIndirect names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->boundIndexBuffer == nullptr)
		{
			return fail(error, error_code::eInvalidState, "drawIndexedIndirect without a bound index buffer");
		}

		constexpr std::uint32_t indexedIndirectArgsSize = 20;
		const std::uint64_t step						= stride != 0 ? stride : indexedIndirectArgsSize;
		for (std::uint32_t draw = 0; draw < drawCount; ++draw)
		{
			list->renderEncoder->drawIndexedPrimitives(list->boundPrimitive,
				list->boundIndexType,
				list->boundIndexBuffer,
				list->boundIndexOffset,
				indirect,
				offset + (static_cast<std::uint64_t>(draw) * step));
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal

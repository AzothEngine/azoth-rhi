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
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTL4Counters.hpp>
#include <Metal/MTL4RenderCommandEncoder.hpp>
#include <Metal/MTL4RenderPass.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLTexture.hpp>

#include <cstdint>

namespace azo::rhi::metal4
{
	bool metal4_cmd_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.beginRendering");

		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);

		const NS::SharedPtr<NS::AutoreleasePool> pool		 = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		const NS::SharedPtr<MTL4::RenderPassDescriptor> pass = NS::TransferPtr(MTL4::RenderPassDescriptor::alloc()->init());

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

		metal4_query_pool * timestamps = nullptr;
		if (desc.timestamps != nullptr)
		{
			timestamps = resolve_query_pool(device, desc.timestamps->pool);
			if (timestamps == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering timestamp writes name a query pool this device never created");
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (timestamps != nullptr && ((desc.timestamps->beginQuery != InvalidIndex && desc.timestamps->beginQuery >= timestamps->queryCount) ||
										 (desc.timestamps->endQuery != InvalidIndex && desc.timestamps->endQuery >= timestamps->queryCount)))
		{
			return fail(error, error_code::eInvalidArgument, "rendering timestamp writes name a query past the end of the pool");
		}

		end_active_encoders(list);

		begin_encoder_zone(list);
		MTL4::RenderCommandEncoder * encoder = list->commandBuffer->renderCommandEncoder(pass.get());
		if (encoder == nullptr)
		{
			list->encoderZone.end();
			return fail(error, error_code::eNativeApiError, "Metal 4 render command encoder creation failed");
		}

		encoder->setArgumentTable(list->argumentTable.get(), MTL::RenderStageVertex | MTL::RenderStageFragment);
		list->renderEncoder = NS::RetainPtr(encoder);
		++list->encoderEpoch;
		list->scopeDrew = false;

		flush_pending_barrier(list, encoder);

		if (timestamps != nullptr && desc.timestamps->beginQuery != InvalidIndex && timestamps->heap.get() != nullptr)
		{
			encoder->writeTimestamp(MTL4::TimestampGranularityPrecise, MTL::RenderStageVertex, timestamps->heap.get(), desc.timestamps->beginQuery);
		}

		if (timestamps != nullptr && desc.timestamps->endQuery != InvalidIndex && timestamps->heap.get() != nullptr)
		{
			list->pendingEndHeap  = timestamps->heap;
			list->pendingEndQuery = desc.timestamps->endQuery;
		}

		return succeed(error);
	}

	bool metal4_cmd_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.endRendering");
		auto * object	= static_cast<metal4_object *>(impl);
		cmd_list * list = list_of(object);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->pendingEndHeap.get() != nullptr)
		{
			const MTL::RenderStages endStage = list->scopeDrew ? MTL::RenderStageFragment : MTL::RenderStageVertex;
			list->renderEncoder->writeTimestamp(MTL4::TimestampGranularityPrecise, endStage, list->pendingEndHeap.get(), list->pendingEndQuery);
			list->pendingEndHeap.reset();
		}

		pop_encoder_debug_groups(list, list->renderEncoder.get());
		list->renderEncoder->endEncoding();
		list->renderEncoder.reset();
		list->encoderZone.end();

		return succeed(error);
	}

	bool metal4_cmd_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		const auto * tracked   = device->graphicsPipelines.resolve(pipeline, HandleAlreadyChecked);
		if (tracked == nullptr || tracked->state.get() == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setGraphicsPipeline names a pipeline this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setGraphicsPipeline outside a rendering scope");
		}

		MTL4::RenderCommandEncoder * encoder = list->renderEncoder.get();

		encoder->setRenderPipelineState(tracked->state.get());
		encoder->setCullMode(tracked->cull);
		encoder->setFrontFacingWinding(tracked->winding);
		encoder->setTriangleFillMode(tracked->fill);

		if (tracked->depthStencil.get() != nullptr)
		{
			encoder->setDepthStencilState(tracked->depthStencil.get());
		}

		if (tracked->depthBiasEnable)
		{
			encoder->setDepthBias(tracked->depthBiasConstant, tracked->depthBiasSlope, tracked->depthBiasClamp);
		}

		list->boundPrimitive = tracked->primitive;

		return succeed(error);
	}

	bool metal4_cmd_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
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

		list->renderEncoder->setViewport(MTL::Viewport{
			.originX = viewport.x,
			.originY = originY,
			.width	 = viewport.width,
			.height	 = height,
			.znear	 = viewport.minDepth,
			.zfar	 = viewport.maxDepth,
		});

		return succeed(error);
	}

	bool metal4_cmd_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setScissor outside a rendering scope");
		}

		list->renderEncoder->setScissorRect(MTL::ScissorRect{
			.x		= static_cast<NS::UInteger>(scissor.x),
			.y		= static_cast<NS::UInteger>(scissor.y),
			.width	= static_cast<NS::UInteger>(scissor.width),
			.height = static_cast<NS::UInteger>(scissor.height),
		});

		return succeed(error);
	}

	bool metal4_cmd_set_blend_constants(void * impl, const float r, const float g, const float b, const float a, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setBlendConstants outside a rendering scope");
		}

		list->renderEncoder->setBlendColor(r, g, b, a);

		return succeed(error);
	}

	bool metal4_cmd_set_stencil_reference(void * impl, const std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setStencilReference outside a rendering scope");
		}

		list->renderEncoder->setStencilReferenceValue(reference);

		return succeed(error);
	}

	bool metal4_cmd_set_depth_bias(void * impl, const float constantFactor, const float clamp, const float slopeFactor, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->renderEncoder.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setDepthBias outside a rendering scope");
		}

		list->renderEncoder->setDepthBias(constantFactor, slopeFactor, clamp);

		return succeed(error);
	}

	bool metal4_cmd_set_vertex_buffer(void * impl, const std::uint32_t slot, buffer_handle buffer, const std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * resolved = resolve_buffer(device, buffer);
		if (resolved == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setVertexBuffer names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (list == nullptr || list->argumentTable.get() == nullptr)
		{
			return fail(error, error_code::eInvalidState, "setVertexBuffer outside a rendering scope");
		}

		list->argumentTable->setAddress(resolved->gpuAddress() + offset, MetalVertexBufferBase + slot);

		return succeed(error);
	}

	bool metal4_cmd_set_index_buffer(void * impl, buffer_handle buffer, const std::uint64_t offset, const bool index32, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * resolved = resolve_buffer(device, buffer);
		if (resolved == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setIndexBuffer names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (offset > resolved->length())
		{
			return fail(error, error_code::eInvalidArgument, "setIndexBuffer offset is past the end of the buffer");
		}

		list->boundIndexBuffer = resolved->gpuAddress() + offset;
		list->boundIndexLength = resolved->length() - offset;
		list->boundIndexType   = index32 ? MTL::IndexTypeUInt32 : MTL::IndexTypeUInt16;

		return succeed(error);
	}

	bool metal4_cmd_draw(void * impl, const std::uint32_t vertexCount, const std::uint32_t instanceCount, const std::uint32_t firstVertex,
		const std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		list->renderEncoder->drawPrimitives(list->boundPrimitive, firstVertex, vertexCount, instanceCount, firstInstance);
		list->scopeDrew = true;

		return succeed(error);
	}

	bool metal4_cmd_draw_indexed(void * impl, const std::uint32_t indexCount, const std::uint32_t instanceCount, const std::uint32_t firstIndex,
		const std::int32_t vertexOffset, const std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
	{
		cmd_list * list = list_of(static_cast<metal4_object *>(impl));
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->boundIndexBuffer == 0)
		{
			return fail(error, error_code::eInvalidState, "drawIndexed with no index buffer bound");
		}

		const std::uint64_t indexSize = list->boundIndexType == MTL::IndexTypeUInt32 ? 4 : 2;
		const std::uint64_t byteStart = static_cast<std::uint64_t>(firstIndex) * indexSize;

		if (byteStart + (static_cast<std::uint64_t>(indexCount) * indexSize) > list->boundIndexLength)
		{
			return fail(error, error_code::eInvalidArgument, "drawIndexed reads past the end of the bound index buffer");
		}

		list->renderEncoder->drawIndexedPrimitives(list->boundPrimitive,
			indexCount,
			list->boundIndexType,
			list->boundIndexBuffer + byteStart,
			list->boundIndexLength - byteStart,
			instanceCount,
			vertexOffset,
			firstInstance);
		list->scopeDrew = true;

		return succeed(error);
	}

	bool metal4_cmd_draw_indirect(
		void * impl, buffer_handle args, const std::uint64_t offset, const std::uint32_t drawCount, const std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * buffer   = resolve_buffer(device, args);
		if (buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndirect names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		const std::uint32_t step = stride != 0 ? stride : 16;
		for (std::uint32_t draw = 0; draw < drawCount; ++draw)
		{
			list->renderEncoder->drawPrimitives(list->boundPrimitive, buffer->gpuAddress() + offset + (static_cast<std::uint64_t>(draw) * step));
			list->scopeDrew = true;
		}

		return succeed(error);
	}

	bool metal4_cmd_draw_indexed_indirect(
		void * impl, buffer_handle args, const std::uint64_t offset, const std::uint32_t drawCount, const std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		auto * object		   = static_cast<metal4_object *>(impl);
		metal4_device * device = object->owner;
		cmd_list * list		   = list_of(object);
		MTL::Buffer * buffer   = resolve_buffer(device, args);
		if (buffer == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "drawIndexedIndirect names a buffer this device never created");
		}

		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->boundIndexBuffer == 0)
		{
			return fail(error, error_code::eInvalidState, "drawIndexedIndirect with no index buffer bound");
		}

		const std::uint32_t step = stride != 0 ? stride : 20;
		for (std::uint32_t draw = 0; draw < drawCount; ++draw)
		{
			list->renderEncoder->drawIndexedPrimitives(list->boundPrimitive,
				list->boundIndexType,
				list->boundIndexBuffer,
				list->boundIndexLength,
				buffer->gpuAddress() + offset + (static_cast<std::uint64_t>(draw) * step));
			list->scopeDrew = true;
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal4

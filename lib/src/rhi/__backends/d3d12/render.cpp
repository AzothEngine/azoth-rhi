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

#ifdef _WIN32

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/rhi/core/build_config.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/small_vector.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	bool d3d12_cmd_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.beginRendering");

		auto * list			  = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device = list->owner;

		query_pool_slot * timestamps = nullptr;
		if (desc.timestamps != nullptr)
		{
			timestamps = resolve_query_pool(device, desc.timestamps->pool);
			if (timestamps == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "rendering timestamp writes name a query pool this device never created");
			}

			if (timestamps->type != query_type::eTimestamp)
			{
				return fail(error, error_code::eInvalidArgument, "rendering timestamp writes name a pool that holds another query type");
			}

			if ((desc.timestamps->beginQuery != InvalidIndex && desc.timestamps->beginQuery >= timestamps->queryCount) ||
				(desc.timestamps->endQuery != InvalidIndex && desc.timestamps->endQuery >= timestamps->queryCount))
			{
				return fail(error, error_code::eInvalidArgument, "rendering timestamp writes name a query past the end of the pool");
			}
		}

		azo::vector<ID3D12Resource *> discards;
		azo::small_vector<D3D12_CPU_DESCRIPTOR_HANDLE, 8> rtvHandles;
		rtvHandles.reserve(desc.colors.size());
		for (const rendering_attachment & color : desc.colors)
		{
			texture_view_slot * view = resolve_texture_view(device, color.view);
			if (view == nullptr || view->rtvIndex == InvalidIndex)
			{
				return fail(error, error_code::eInvalidHandle, "beginRendering color attachment is not a render-target view");
			}

			rtvHandles.push_back(device->rtvHeap.handle(view->rtvIndex));
			if (color.store == store_op::eDontCare)
			{
				if (texture_slot * tex = resolve_texture(device, view->texture); tex != nullptr)
				{
					discards.push_back(tex->resource.Get());
				}
			}
		}

		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle{};
		bool haveDepth	   = false;
		bool dsvHasStencil = false;
		if (desc.depthStencil != nullptr)
		{
			texture_view_slot * view = resolve_texture_view(device, desc.depthStencil->view);
			if (view == nullptr || view->dsvIndex == InvalidIndex)
			{
				return fail(error, error_code::eInvalidHandle, "beginRendering depth attachment is not a depth-stencil view");
			}

			dsvHandle	  = device->dsvHeap.handle(view->dsvIndex);
			haveDepth	  = true;
			dsvHasStencil = view->format == DXGI_FORMAT_D24_UNORM_S8_UINT || view->format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
			if (desc.depthStencil->store == store_op::eDontCare)
			{
				if (texture_slot * tex = resolve_texture(device, view->texture); tex != nullptr)
				{
					discards.push_back(tex->resource.Get());
				}
			}
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		list->pendingDiscards		  = std::move(discards);
		list->pendingEndTimestampHeap = nullptr;
		if (timestamps != nullptr)
		{
			if (desc.timestamps->beginQuery != InvalidIndex)
			{
				list->list->EndQuery(timestamps->heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, desc.timestamps->beginQuery);
			}

			if (desc.timestamps->endQuery != InvalidIndex)
			{
				list->pendingEndTimestampHeap  = timestamps->heap.Get();
				list->pendingEndTimestampQuery = desc.timestamps->endQuery;
			}
		}

		list->list->OMSetRenderTargets(
			static_cast<UINT>(rtvHandles.size()), rtvHandles.empty() ? nullptr : rtvHandles.data(), FALSE, haveDepth ? &dsvHandle : nullptr);

		for (std::size_t i = 0; i < desc.colors.size(); ++i)
		{
			const rendering_attachment & color = desc.colors[i];
			if (color.load == load_op::eClear)
			{
				const azo::array rgba{ color.clearColor.r, color.clearColor.g, color.clearColor.b, color.clearColor.a };
				list->list->ClearRenderTargetView(rtvHandles[i], rgba.data(), 0, nullptr);
			}
		}

		if (haveDepth && desc.depthStencil->load == load_op::eClear)
		{
			const D3D12_CLEAR_FLAGS clearFlags = dsvHasStencil ? (D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL) : D3D12_CLEAR_FLAG_DEPTH;
			list->list->ClearDepthStencilView(dsvHandle,
				clearFlags,
				desc.depthStencil->clearDepthStencil.depth,
				static_cast<UINT8>(desc.depthStencil->clearDepthStencil.stencil),
				0,
				nullptr);
		}

		list->rendering = true;

		return succeed(error);
	}

	bool d3d12_cmd_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.endRendering");
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		if (list->pendingEndTimestampHeap != nullptr)
		{
			list->list->EndQuery(list->pendingEndTimestampHeap, D3D12_QUERY_TYPE_TIMESTAMP, list->pendingEndTimestampQuery);
			list->pendingEndTimestampHeap = nullptr;
		}

		for (ID3D12Resource * resource : list->pendingDiscards)
		{
			list->list->DiscardResource(resource, nullptr);
		}

		list->pendingDiscards.clear();
		list->rendering = false;

		return succeed(error);
	}

	bool d3d12_cmd_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					  = static_cast<d3d12_command_list *>(impl);
		graphics_pipeline_slot * slot = resolve_graphics_pipeline(list->owner, pipeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setGraphicsPipeline with an invalid pipeline handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->list->SetGraphicsRootSignature(slot->rootSignature.Get());
		list->list->SetPipelineState(slot->pipeline.Get());
		list->list->IASetPrimitiveTopology(slot->topology);

		if (slot->bakeBlendConstants)
		{
			list->list->OMSetBlendFactor(slot->blendConstants.data());
		}

		if (slot->bakeStencilReference)
		{
			list->list->OMSetStencilRef(slot->stencilReference);
		}

		if (list->owner->caps.supportsDepthBounds)
		{
			ComPtr<ID3D12GraphicsCommandList1> list1;
			if (SUCCEEDED(list->list.As(&list1)))
			{
				list1->OMSetDepthBounds(slot->depthBoundsTestEnable ? slot->minDepthBounds : 0.0f, slot->depthBoundsTestEnable ? slot->maxDepthBounds : 1.0f);
			}
		}

		list->vertexStrides		   = slot->vertexStrides;
		list->computePipelineBound = false;

		return succeed(error);
	}

	bool d3d12_cmd_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list					 = static_cast<d3d12_command_list *>(impl);
		compute_pipeline_slot * slot = resolve_compute_pipeline(list->owner, pipeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setComputePipeline with an invalid pipeline handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->list->SetComputeRootSignature(slot->rootSignature.Get());
		list->list->SetPipelineState(slot->pipeline.Get());
		list->computePipelineBound = true;

		return succeed(error);
	}

	bool d3d12_cmd_push_constants(void * impl, pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
		const void * data, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list						  = static_cast<d3d12_command_list *>(impl);
		pipeline_layout_slot * layoutSlot = resolve_pipeline_layout(list->owner, layout);
		if (layoutSlot == nullptr || layoutSlot->pushConstantParams.empty())
		{
			return fail(error, error_code::eInvalidArgument, "pushConstants with a layout that has no root constants");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		const pipeline_layout_slot::push_constant_param * target = nullptr;
		for (const pipeline_layout_slot::push_constant_param & pc : layoutSlot->pushConstantParams)
		{
			if (offset >= pc.offset && offset < pc.offset + pc.size)
			{
				target = &pc;
				break;
			}
		}

		if (target == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "pushConstants offset is outside every push-constant range of the layout");
		}

		const UINT num32Bit	 = size / sizeof(std::uint32_t);
		const UINT dstOffset = (offset - target->offset) / sizeof(std::uint32_t);
		if (stages.contains(shader_stage::eCompute))
		{
			list->list->SetComputeRoot32BitConstants(target->rootParam, num32Bit, data, dstOffset);
		}
		else
		{
			list->list->SetGraphicsRoot32BitConstants(target->rootParam, num32Bit, data, dstOffset);
		}

		return succeed(error);
	}

	bool d3d12_cmd_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		D3D12_VIEWPORT vp{};
		const bool flip = get_clip_space() == clip_space_convention::eYDown;

		vp.TopLeftX = viewport.x;
		vp.TopLeftY = flip ? viewport.y + viewport.height : viewport.y;
		vp.Width	= viewport.width;
		vp.Height	= flip ? -viewport.height : viewport.height;
		vp.MinDepth = viewport.minDepth;
		vp.MaxDepth = viewport.maxDepth;
		list->list->RSSetViewports(1, &vp);

		return succeed(error);
	}

	bool d3d12_cmd_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		D3D12_RECT rect{};
		rect.left	= scissor.x;
		rect.top	= scissor.y;
		rect.right	= scissor.x + static_cast<LONG>(scissor.width);
		rect.bottom = scissor.y + static_cast<LONG>(scissor.height);
		list->list->RSSetScissorRects(1, &rect);

		return succeed(error);
	}

	bool d3d12_cmd_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		const azo::array factor{ r, g, b, a };
		list->list->OMSetBlendFactor(factor.data());

		return succeed(error);
	}

	bool d3d12_cmd_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list->list->OMSetStencilRef(reference);

		return succeed(error);
	}

	bool d3d12_cmd_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		ComPtr<ID3D12GraphicsCommandList9> list9;
		if (FAILED(list->list.As(&list9)))
		{
			return fail(error, error_code::eUnsupportedFeature, "dynamic depth bias requires ID3D12GraphicsCommandList9");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		list9->RSSetDepthBias(constantFactor, clamp, slopeFactor);

		return succeed(error);
	}

	bool d3d12_cmd_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list			  = static_cast<d3d12_command_list *>(impl);
		buffer_slot * bufSlot = resolve_buffer(list->owner, buffer);
		if (bufSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setVertexBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		D3D12_VERTEX_BUFFER_VIEW view{};
		view.BufferLocation = bufSlot->resource->GetGPUVirtualAddress() + offset;
		view.SizeInBytes	= static_cast<UINT>(bufSlot->size - offset);

		// The slot is compared against the size on the same line.
		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		view.StrideInBytes = slot < list->vertexStrides.size() ? list->vertexStrides[slot] : 0;
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		list->list->IASetVertexBuffers(slot, 1, &view);

		return succeed(error);
	}

	bool d3d12_cmd_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list			  = static_cast<d3d12_command_list *>(impl);
		buffer_slot * bufSlot = resolve_buffer(list->owner, buffer);
		if (bufSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "setIndexBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		D3D12_INDEX_BUFFER_VIEW view{};
		view.BufferLocation = bufSlot->resource->GetGPUVirtualAddress() + offset;
		view.SizeInBytes	= static_cast<UINT>(bufSlot->size - offset);
		view.Format			= index32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
		list->list->IASetIndexBuffer(&view);

		return succeed(error);
	}

	void flush_pending_descriptor_sets(d3d12_command_list * list) AZO_NOEXCEPT
	{
		for (d3d12_command_list::pending_descriptor_set & pending : list->pendingSets)
		{
			if (!pending.valid)
			{
				continue;
			}

			if (pending.hasResource)
			{
				if (list->computePipelineBound)
				{
					list->list->SetComputeRootDescriptorTable(pending.resourceParam, pending.resourceHandle);
				}
				else
				{
					list->list->SetGraphicsRootDescriptorTable(pending.resourceParam, pending.resourceHandle);
				}
			}

			if (pending.hasSampler)
			{
				if (list->computePipelineBound)
				{
					list->list->SetComputeRootDescriptorTable(pending.samplerParam, pending.samplerHandle);
				}
				else
				{
					list->list->SetGraphicsRootDescriptorTable(pending.samplerParam, pending.samplerHandle);
				}
			}

			pending.valid = false;
		}
	}

	bool d3d12_cmd_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		flush_pending_descriptor_sets(list);
		list->list->DrawInstanced(vertexCount, instanceCount, firstVertex, firstInstance);

		return succeed(error);
	}

	bool d3d12_cmd_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eInsideRendering, error))
		{
			return false;
		}

		flush_pending_descriptor_sets(list);
		list->list->DrawIndexedInstanced(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);

		return succeed(error);
	}

	bool d3d12_execute_indirect(d3d12_command_list * list, D3D12_INDIRECT_ARGUMENT_TYPE type, std::uint32_t stride, buffer_handle args,
		std::uint64_t argsOffset, std::uint32_t maxCount, buffer_handle count, std::uint64_t countOffset, bool hasCount, record_scope scope,
		rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.executeIndirect");
		d3d12_device * device  = list->owner;
		buffer_slot * argsSlot = resolve_buffer(device, args);
		if (argsSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "indirect draw with an invalid argument buffer");
		}

		ID3D12Resource * countResource = nullptr;
		if (hasCount)
		{
			buffer_slot * countSlot = resolve_buffer(device, count);
			if (countSlot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "indirect draw with an invalid count buffer");
			}

			countResource = countSlot->resource.Get();
		}

		if (!list_takes(list, scope, error))
		{
			return false;
		}

		ID3D12CommandSignature * signature = get_command_signature(list, type, stride, error);
		if (signature == nullptr)
		{
			return false;
		}

		flush_pending_descriptor_sets(list);
		list->list->ExecuteIndirect(signature, maxCount, argsSlot->resource.Get(), argsOffset, countResource, countOffset);

		return succeed(error);
	}

	bool d3d12_cmd_draw_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		return d3d12_execute_indirect(static_cast<d3d12_command_list *>(impl),
			D3D12_INDIRECT_ARGUMENT_TYPE_DRAW,
			stride,
			args,
			offset,
			drawCount,
			{},
			0,
			false,
			record_scope::eInsideRendering,
			error);
	}

	bool d3d12_cmd_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		return d3d12_execute_indirect(static_cast<d3d12_command_list *>(impl),
			D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED,
			stride,
			args,
			offset,
			drawCount,
			{},
			0,
			false,
			record_scope::eInsideRendering,
			error);
	}

	bool d3d12_cmd_draw_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		return d3d12_execute_indirect(static_cast<d3d12_command_list *>(impl),
			D3D12_INDIRECT_ARGUMENT_TYPE_DRAW,
			stride,
			args,
			argsOffset,
			maxDrawCount,
			count,
			countOffset,
			true,
			record_scope::eInsideRendering,
			error);
	}

	bool d3d12_cmd_draw_indexed_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		return d3d12_execute_indirect(static_cast<d3d12_command_list *>(impl),
			D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED,
			stride,
			args,
			argsOffset,
			maxDrawCount,
			count,
			countOffset,
			true,
			record_scope::eInsideRendering,
			error);
	}

	bool d3d12_cmd_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.dispatch");
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		flush_pending_descriptor_sets(list);
		list->list->Dispatch(groupCountX, groupCountY, groupCountZ);

		return succeed(error);
	}

	bool d3d12_cmd_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.dispatchIndirect");
		return d3d12_execute_indirect(static_cast<d3d12_command_list *>(impl),
			D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH,
			static_cast<std::uint32_t>(sizeof(D3D12_DISPATCH_ARGUMENTS)),
			args,
			offset,
			1,
			{},
			0,
			false,
			record_scope::eOutsideRendering,
			error);
	}

} // namespace azo::rhi::d3d12

#endif

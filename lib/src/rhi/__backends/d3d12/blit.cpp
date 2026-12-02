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

	#include "azoth/base/pp/discard.hpp"
	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	bool d3d12_cmd_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.clearBuffer");

		auto * list			  = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device = list->owner;
		buffer_slot * slot	  = resolve_buffer(device, buffer);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if ((slot->resource->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS) == 0)
		{
			return fail(error, error_code::eInvalidArgument, "clearBuffer needs buffer_usage::eStorage because Direct3D 12 clears through a UAV");
		}

		const detail_rhi::buffer_fill fill = detail_rhi::resolve_buffer_fill(offset, size, slot->size);
		if (fill.verdict == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::BufferFillRule);
		}

		if (fill.verdict == detail_rhi::work_verdict::eNothingToDo)
		{
			return succeed(error);
		}

		if (list->clearGpuHeap && list->clearHeapNext >= list->clearHeapCapacity)
		{
			list->retiredClearHeaps.push_back(std::move(list->clearGpuHeap));
			list->retiredClearHeaps.push_back(std::move(list->clearStagingHeap));
			list->clearHeapNext = 0;
		}

		if (!list->clearGpuHeap)
		{
			constexpr std::uint32_t clearHeapSize = 256;
			D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
			heapDesc.Type			= D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
			heapDesc.NumDescriptors = clearHeapSize;
			heapDesc.Flags			= D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
			const HRESULT gpuHeapHr = device->device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(list->clearGpuHeap.GetAddressOf()));
			if (FAILED(gpuHeapHr))
			{
				return fail_native(error, gpuHeapHr, "failed to create the clearBuffer shader-visible heap");
			}

			heapDesc.Flags				= D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
			const HRESULT stagingHeapHr = device->device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(list->clearStagingHeap.GetAddressOf()));
			if (FAILED(stagingHeapHr))
			{
				return fail_native(error, stagingHeapHr, "failed to create the clearBuffer staging heap");
			}

			list->clearHeapIncrement = device->device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
			list->clearHeapCapacity	 = clearHeapSize;
		}

		const std::uint64_t bytes = fill.bytes;
		D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
		uav.Format				= DXGI_FORMAT_R32_TYPELESS;
		uav.ViewDimension		= D3D12_UAV_DIMENSION_BUFFER;
		uav.Buffer.FirstElement = offset / 4;
		uav.Buffer.NumElements	= static_cast<UINT>(bytes / 4);
		uav.Buffer.Flags		= D3D12_BUFFER_UAV_FLAG_RAW;

		const std::uint32_t index					 = list->clearHeapNext++;
		const D3D12_CPU_DESCRIPTOR_HANDLE stagingCpu = cpu_handle_at(list->clearStagingHeap.Get(), list->clearHeapIncrement, index);
		const D3D12_CPU_DESCRIPTOR_HANDLE gpuCpu	 = cpu_handle_at(list->clearGpuHeap.Get(), list->clearHeapIncrement, index);
		device->device->CreateUnorderedAccessView(slot->resource.Get(), nullptr, &uav, stagingCpu);
		device->device->CreateUnorderedAccessView(slot->resource.Get(), nullptr, &uav, gpuCpu);

		const azo::array heaps{ list->clearGpuHeap.Get() };
		list->list->SetDescriptorHeaps(static_cast<UINT>(heaps.size()), heaps.data());
		list->boundResourceHeap = list->clearGpuHeap.Get();
		list->boundSamplerHeap	= nullptr;

		const azo::array<UINT, 4> values{ value, value, value, value };
		list->list->ClearUnorderedAccessViewUint(
			gpu_handle_at(list->clearGpuHeap.Get(), list->clearHeapIncrement, index), stagingCpu, slot->resource.Get(), values.data(), 0, nullptr);

		return succeed(error);
	}

	bool d3d12_cmd_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.clearTexture");
		auto * list			  = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device = list->owner;
		texture_slot * slot	  = resolve_texture(device, texture);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "clearTexture with an invalid texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (!detail_rhi::clears_as_color(slot->rhiFormat))
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearFormatRule);
		}

		if (!slot->usage.contains(texture_usage::eColorAttachment))
		{
			return fail(
				error, error_code::eInvalidArgument, "clearTexture needs a texture usable as a color attachment, which is what Direct3D 12 clears through");
		}

		const azo::array rgba{ color.r, color.g, color.b, color.a };

		const auto clearMip = [&](const std::uint32_t mip, const detail_rhi::resolved_subresource_range & range) -> bool
		{
			const std::uint32_t rtvIndex = device->rtvHeap.allocate();
			if (rtvIndex == InvalidIndex)
			{
				return fail(error, error_code::eOutOfMemory, "out of RTV descriptors for clearTexture");
			}

			D3D12_RENDER_TARGET_VIEW_DESC rtv{};
			rtv.Format = slot->format;
			if (slot->arrayLayers > 1 || range.baseLayer > 0 || range.layerCount > 1)
			{
				rtv.ViewDimension				   = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
				rtv.Texture2DArray.MipSlice		   = mip;
				rtv.Texture2DArray.FirstArraySlice = range.baseLayer;
				rtv.Texture2DArray.ArraySize	   = range.layerCount;
			}
			else
			{
				rtv.ViewDimension	   = D3D12_RTV_DIMENSION_TEXTURE2D;
				rtv.Texture2D.MipSlice = mip;
			}

			device->device->CreateRenderTargetView(slot->resource.Get(), &rtv, device->rtvHeap.handle(rtvIndex));
			list->list->ClearRenderTargetView(device->rtvHeap.handle(rtvIndex), rgba.data(), 0, nullptr);
			list->transientRtvs.push_back(rtvIndex);

			return true;
		};

		if (detail_rhi::judge_clear_ranges(ranges, slot->mipLevels, slot->arrayLayers) == detail_rhi::work_verdict::eRefused)
		{
			return fail(error, error_code::eInvalidArgument, detail_rhi::ClearRangeRule);
		}

		for (const texture_subresource_range & range : ranges)
		{
			if (detail_rhi::judge_clear_range(range, slot->mipLevels, slot->arrayLayers) == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const detail_rhi::resolved_subresource_range resolved = detail_rhi::resolve_subresource_range(range, slot->mipLevels, slot->arrayLayers);
			for (std::uint32_t mip = resolved.baseMip; mip < resolved.baseMip + resolved.mipCount; ++mip)
			{
				if (!clearMip(mip, resolved))
				{
					return false;
				}
			}
		}

		return succeed(error);
	}

	bool d3d12_cmd_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.resolveTexture");
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		texture_slot * dstSlot = resolve_texture(device, dst);
		texture_slot * srcSlot = resolve_texture(device, src);
		if (dstSlot == nullptr || srcSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveTexture with an invalid handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		ComPtr<ID3D12GraphicsCommandList1> list1;
		const bool haveList1 = SUCCEEDED(list->list.As(&list1));
		for (const texture_resolve & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const bool subRegion = region.srcOffset.x != 0 || region.srcOffset.y != 0 || region.dstOffset.x != 0 || region.dstOffset.y != 0;
			if (subRegion)
			{
				if (!haveList1)
				{
					return fail(error, error_code::eUnsupportedFeature, "a sub-region resolveTexture requires ID3D12GraphicsCommandList1");
				}

				D3D12_RECT srcRect
				{
					.left	= region.srcOffset.x,
					.top	= region.srcOffset.y,
					.right	= region.srcOffset.x + static_cast<LONG>(region.extent.width),
					.bottom = region.srcOffset.y + static_cast<LONG>(region.extent.height),
				};

				list1->ResolveSubresourceRegion(dstSlot->resource.Get(),
					subresource_index(region.dstSubresource, dstSlot->mipLevels),
					static_cast<UINT>(region.dstOffset.x),
					static_cast<UINT>(region.dstOffset.y),
					srcSlot->resource.Get(),
					subresource_index(region.srcSubresource, srcSlot->mipLevels),
					&srcRect,
					dstSlot->format,
					D3D12_RESOLVE_MODE_AVERAGE);
			}
			else
			{
				list->list->ResolveSubresource(dstSlot->resource.Get(),
					subresource_index(region.dstSubresource, dstSlot->mipLevels),
					srcSlot->resource.Get(),
					subresource_index(region.srcSubresource, srcSlot->mipLevels),
					dstSlot->format);
			}
		}

		return succeed(error);
	}

	bool d3d12_cmd_blit(void * impl, [[maybe_unused]] texture_handle dst, [[maybe_unused]] texture_handle src,
		[[maybe_unused]] std::span<const texture_blit> regions, [[maybe_unused]] filter filter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.blit");
		AZO_DISCARD(impl);

		return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 has no scaled blit; resample through rhi::utils::resampler instead");
	}

	bool d3d12_cmd_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.generateMips");

		auto * list				  = static_cast<d3d12_command_list *>(impl);
		const texture_slot * slot = resolve_texture(list->owner, texture);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "generateMips with an invalid or stale texture handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		// A single-level chain is already complete.
		if (slot->mipLevels <= 1)
		{
			return succeed(error);
		}

		return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 has no scaled blit to build a mip chain from; use rhi::utils::resampler instead");
	}

} // namespace azo::rhi::d3d12

#endif

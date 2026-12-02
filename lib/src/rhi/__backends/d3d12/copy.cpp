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

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	[[nodiscard]] ID3D12Resource * allocate_copy_scratch(d3d12_device * device, d3d12_command_list * list, std::uint64_t bytes) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.allocateCopyScratch");

		D3D12_RESOURCE_DESC bufferDesc{};
		bufferDesc.Dimension		= D3D12_RESOURCE_DIMENSION_BUFFER;
		bufferDesc.Width			= bytes;
		bufferDesc.Height			= 1;
		bufferDesc.DepthOrArraySize = 1;
		bufferDesc.MipLevels		= 1;
		bufferDesc.Format			= DXGI_FORMAT_UNKNOWN;
		bufferDesc.SampleDesc.Count = 1;
		bufferDesc.Layout			= D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		D3D12MA::ALLOCATION_DESC allocationDesc{};
		allocationDesc.HeapType = D3D12_HEAP_TYPE_DEFAULT;

		ComPtr<D3D12MA::Allocation> allocation;
		ComPtr<ID3D12Resource> resource;
		if (FAILED(device->allocator->CreateResource(
				&allocationDesc, &bufferDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, allocation.GetAddressOf(), IID_PPV_ARGS(resource.GetAddressOf()))))
		{
			return nullptr;
		}

		ID3D12Resource * raw = resource.Get();
		list->retiredCopyScratch.push_back(std::move(resource));
		list->retiredCopyAllocs.push_back(std::move(allocation));

		return raw;
	}

	void barrier_scratch_to_source(d3d12_command_list * list, ID3D12Resource * scratch) AZO_NOEXCEPT
	{
		const D3D12_BUFFER_BARRIER toSource
		{
			.SyncBefore	  = D3D12_BARRIER_SYNC_COPY,
			.SyncAfter	  = D3D12_BARRIER_SYNC_COPY,
			.AccessBefore = D3D12_BARRIER_ACCESS_COPY_DEST,
			.AccessAfter  = D3D12_BARRIER_ACCESS_COPY_SOURCE,
			.pResource	  = scratch,
			.Offset		  = 0,
			.Size		  = std::numeric_limits<UINT64>::max(),
		};

		D3D12_BARRIER_GROUP group{};
		group.Type			  = D3D12_BARRIER_TYPE_BUFFER;
		group.NumBarriers	  = 1;
		group.pBufferBarriers = &toSource;
		list->list7->Barrier(1, &group);
	}

	[[nodiscard]] D3D12_RESOURCE_DESC region_footprint_desc(const D3D12_RESOURCE_DESC & texDesc, const extent_3d & extent) AZO_NOEXCEPT
	{
		D3D12_RESOURCE_DESC regionDesc = texDesc;
		regionDesc.Width			   = extent.width;
		regionDesc.Height			   = extent.height;
		regionDesc.MipLevels		   = 1;
		regionDesc.DepthOrArraySize	   = static_cast<UINT16>(texDesc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? extent.depth : 1);

		return regionDesc;
	}

	[[nodiscard]] D3D12_BOX region_source_box(const offset_3d & offset, const extent_3d & extent) AZO_NOEXCEPT
	{
		D3D12_BOX box{};
		box.left   = static_cast<UINT>(offset.x);
		box.top	   = static_cast<UINT>(offset.y);
		box.front  = static_cast<UINT>(offset.z);
		box.right  = box.left + extent.width;
		box.bottom = box.top + extent.height;
		box.back   = box.front + extent.depth;

		return box;
	}

	bool d3d12_cmd_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.copyBufferToTexture");

		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		texture_slot * dstSlot = resolve_texture(device, dst);
		buffer_slot * srcSlot  = resolve_buffer(device, src);

		if (dstSlot == nullptr || srcSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBufferToTexture with an invalid handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const D3D12_RESOURCE_DESC texDesc = dstSlot->resource->GetDesc();
		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const UINT subresource = subresource_index(region.subresource, dstSlot->mipLevels);

			const D3D12_RESOURCE_DESC regionDesc = region_footprint_desc(texDesc, region.textureExtent);

			D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
			UINT numRows		  = 0;
			UINT64 rowSizeInBytes = 0;
			device->device->GetCopyableFootprints(&regionDesc, 0, 1, region.bufferOffset, &footprint, &numRows, &rowSizeInBytes, nullptr);

			const std::uint64_t srcRowPitch =
				region.bufferRowLength != 0 ? static_cast<std::uint64_t>(region.bufferRowLength) * rowSizeInBytes / footprint.Footprint.Width : rowSizeInBytes;

			D3D12_TEXTURE_COPY_LOCATION dstLoc{};
			dstLoc.pResource		 = dstSlot->resource.Get();
			dstLoc.Type				 = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			dstLoc.SubresourceIndex	 = subresource;

			if (srcRowPitch != footprint.Footprint.RowPitch)
			{
				const UINT64 alignedPitch = footprint.Footprint.RowPitch;
				const UINT slices		  = footprint.Footprint.Depth;
				ID3D12Resource * scratch  = allocate_copy_scratch(device, list, alignedPitch * numRows * slices);
				if (scratch == nullptr)
				{
					return fail(error, error_code::eOutOfDeviceMemory, "failed to allocate a copy-repack scratch buffer");
				}

				for (UINT slice = 0; slice < slices; ++slice)
				{
					for (UINT row = 0; row < numRows; ++row)
					{
						const UINT64 scratchOff = (static_cast<UINT64>(slice) * numRows + row) * alignedPitch;
						const UINT64 srcOff		= region.bufferOffset + (static_cast<UINT64>(slice) * numRows + row) * srcRowPitch;
						list->list->CopyBufferRegion(scratch, scratchOff, srcSlot->resource.Get(), srcOff, rowSizeInBytes);
					}
				}

				barrier_scratch_to_source(list, scratch);

				D3D12_PLACED_SUBRESOURCE_FOOTPRINT scratchFootprint = footprint;
				scratchFootprint.Offset								= 0;

				D3D12_TEXTURE_COPY_LOCATION srcLoc{};
				srcLoc.pResource	   = scratch;
				srcLoc.Type			   = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
				srcLoc.PlacedFootprint = scratchFootprint;
				list->list->CopyTextureRegion(&dstLoc,
					static_cast<UINT>(region.textureOffset.x),
					static_cast<UINT>(region.textureOffset.y),
					static_cast<UINT>(region.textureOffset.z),
					&srcLoc,
					nullptr);

				continue;
			}

			D3D12_TEXTURE_COPY_LOCATION srcLoc{};
			srcLoc.pResource	   = srcSlot->resource.Get();
			srcLoc.Type			   = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			srcLoc.PlacedFootprint = footprint;
			list->list->CopyTextureRegion(&dstLoc,
				static_cast<UINT>(region.textureOffset.x),
				static_cast<UINT>(region.textureOffset.y),
				static_cast<UINT>(region.textureOffset.z),
				&srcLoc,
				nullptr);
		}

		return succeed(error);
	}

	bool d3d12_cmd_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.copyTextureToBuffer");

		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		buffer_slot * dstSlot  = resolve_buffer(device, dst);
		texture_slot * srcSlot = resolve_texture(device, src);
		if (dstSlot == nullptr || srcSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTextureToBuffer with an invalid handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		const D3D12_RESOURCE_DESC texDesc = srcSlot->resource->GetDesc();
		for (const buffer_texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			const UINT subresource = subresource_index(region.subresource, srcSlot->mipLevels);

			const D3D12_RESOURCE_DESC regionDesc = region_footprint_desc(texDesc, region.textureExtent);
			const D3D12_BOX srcBox				 = region_source_box(region.textureOffset, region.textureExtent);

			D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
			UINT numRows		  = 0;
			UINT64 rowSizeInBytes = 0;
			device->device->GetCopyableFootprints(&regionDesc, 0, 1, region.bufferOffset, &footprint, &numRows, &rowSizeInBytes, nullptr);

			const std::uint64_t dstRowPitch =
				region.bufferRowLength != 0 ? static_cast<std::uint64_t>(region.bufferRowLength) * rowSizeInBytes / footprint.Footprint.Width : rowSizeInBytes;

			D3D12_TEXTURE_COPY_LOCATION srcLoc{};
			srcLoc.pResource		 = srcSlot->resource.Get();
			srcLoc.Type				 = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			srcLoc.SubresourceIndex	 = subresource;

			if (dstRowPitch != footprint.Footprint.RowPitch)
			{
				const UINT64 alignedPitch = footprint.Footprint.RowPitch;
				const UINT slices		  = footprint.Footprint.Depth;
				ID3D12Resource * scratch  = allocate_copy_scratch(device, list, alignedPitch * numRows * slices);
				if (scratch == nullptr)
				{
					return fail(error, error_code::eOutOfDeviceMemory, "failed to allocate a copy-repack scratch buffer");
				}

				D3D12_PLACED_SUBRESOURCE_FOOTPRINT scratchFootprint = footprint;
				scratchFootprint.Offset								= 0;

				D3D12_TEXTURE_COPY_LOCATION scratchDst{};
				scratchDst.pResource	   = scratch;
				scratchDst.Type			   = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
				scratchDst.PlacedFootprint = scratchFootprint;
				list->list->CopyTextureRegion(&scratchDst, 0, 0, 0, &srcLoc, &srcBox);

				barrier_scratch_to_source(list, scratch);

				for (UINT slice = 0; slice < slices; ++slice)
				{
					for (UINT row = 0; row < numRows; ++row)
					{
						const UINT64 scratchOff = (static_cast<UINT64>(slice) * numRows + row) * alignedPitch;
						const UINT64 dstOff		= region.bufferOffset + (static_cast<UINT64>(slice) * numRows + row) * dstRowPitch;
						list->list->CopyBufferRegion(dstSlot->resource.Get(), dstOff, scratch, scratchOff, rowSizeInBytes);
					}
				}

				continue;
			}

			D3D12_TEXTURE_COPY_LOCATION dstLoc{};
			dstLoc.pResource	   = dstSlot->resource.Get();
			dstLoc.Type			   = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			dstLoc.PlacedFootprint = footprint;
			list->list->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, &srcBox);
		}

		return succeed(error);
	}

	bool d3d12_cmd_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.copyTexture");

		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		texture_slot * dstSlot = resolve_texture(device, dst);
		texture_slot * srcSlot = resolve_texture(device, src);
		if (dstSlot == nullptr || srcSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyTexture with an invalid handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		for (const texture_copy & region : regions)
		{
			if (detail_rhi::is_empty(region))
			{
				continue;
			}

			D3D12_TEXTURE_COPY_LOCATION dstLoc{};
			dstLoc.pResource		 = dstSlot->resource.Get();
			dstLoc.Type				 = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			dstLoc.SubresourceIndex	 = subresource_index(region.dstSubresource, dstSlot->mipLevels);

			D3D12_TEXTURE_COPY_LOCATION srcLoc{};
			srcLoc.pResource		 = srcSlot->resource.Get();
			srcLoc.Type				 = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			srcLoc.SubresourceIndex	 = subresource_index(region.srcSubresource, srcSlot->mipLevels);

			D3D12_BOX box{};
			box.left   = static_cast<UINT>(region.srcOffset.x);
			box.top	   = static_cast<UINT>(region.srcOffset.y);
			box.front  = static_cast<UINT>(region.srcOffset.z);
			box.right  = box.left + region.extent.width;
			box.bottom = box.top + region.extent.height;
			box.back   = box.front + region.extent.depth;

			list->list->CopyTextureRegion(
				&dstLoc, static_cast<UINT>(region.dstOffset.x), static_cast<UINT>(region.dstOffset.y), static_cast<UINT>(region.dstOffset.z), &srcLoc, &box);
		}

		return succeed(error);
	}

	[[nodiscard]] bool is_depth_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_D16_UNORM:
		case DXGI_FORMAT_D24_UNORM_S8_UINT:
		case DXGI_FORMAT_D32_FLOAT:
		case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return true;
		default:							   return false;
		}
	}

	[[nodiscard]] bool is_block_compressed_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		return (format >= DXGI_FORMAT_BC1_TYPELESS && format <= DXGI_FORMAT_BC5_SNORM) ||
			   (format >= DXGI_FORMAT_BC6H_TYPELESS && format <= DXGI_FORMAT_BC7_UNORM_SRGB);
	}

	[[nodiscard]] bool is_integer_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_R8_UINT:
		case DXGI_FORMAT_R8_SINT:
		case DXGI_FORMAT_R16_UINT:
		case DXGI_FORMAT_R16_SINT:
		case DXGI_FORMAT_R32_UINT:
		case DXGI_FORMAT_R32_SINT: return true;
		default:				   return false;
		}
	}

} // namespace azo::rhi::d3d12

#endif

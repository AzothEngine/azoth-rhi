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
	[[nodiscard]] DXGI_FORMAT map_format(rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR8UNorm:					 return DXGI_FORMAT_R8_UNORM;
		case format::eR8UInt:					 return DXGI_FORMAT_R8_UINT;
		case format::eR8SInt:					 return DXGI_FORMAT_R8_SINT;
		case format::eRG8UNorm:					 return DXGI_FORMAT_R8G8_UNORM;
		case format::eRGBA8UNorm:				 return DXGI_FORMAT_R8G8B8A8_UNORM;
		case format::eRGBA8Srgb:				 return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		case format::eBGRA8UNorm:				 return DXGI_FORMAT_B8G8R8A8_UNORM;
		case format::eBGRA8Srgb:				 return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
		case format::eR16UInt:					 return DXGI_FORMAT_R16_UINT;
		case format::eR16SInt:					 return DXGI_FORMAT_R16_SINT;
		case format::eR16Float:					 return DXGI_FORMAT_R16_FLOAT;
		case format::eRG16Float:				 return DXGI_FORMAT_R16G16_FLOAT;
		case format::eRGBA16Float:				 return DXGI_FORMAT_R16G16B16A16_FLOAT;
		case format::eR11G11B10Float:			 return DXGI_FORMAT_R11G11B10_FLOAT;
		case format::eRGB10A2UNorm:				 return DXGI_FORMAT_R10G10B10A2_UNORM;
		case format::eRGB9E5Float:				 return DXGI_FORMAT_R9G9B9E5_SHAREDEXP;
		case format::eR32UInt:					 return DXGI_FORMAT_R32_UINT;
		case format::eR32SInt:					 return DXGI_FORMAT_R32_SINT;
		case format::eR32Float:					 return DXGI_FORMAT_R32_FLOAT;
		case format::eRG32Float:				 return DXGI_FORMAT_R32G32_FLOAT;
		case format::eRGB32Float:				 return DXGI_FORMAT_R32G32B32_FLOAT;
		case format::eRGBA32Float:				 return DXGI_FORMAT_R32G32B32A32_FLOAT;
		case format::eD16UNorm:					 return DXGI_FORMAT_D16_UNORM;
		case format::eD24UNormS8UInt:			 return DXGI_FORMAT_D24_UNORM_S8_UINT;
		case format::eD32Float:					 return DXGI_FORMAT_D32_FLOAT;
		case format::eD32FloatS8UInt:			 return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
		case format::eBC1RGBAUNorm:				 return DXGI_FORMAT_BC1_UNORM;
		case format::eBC1RGBASrgb:				 return DXGI_FORMAT_BC1_UNORM_SRGB;
		case format::eBC3UNorm:					 return DXGI_FORMAT_BC3_UNORM;
		case format::eBC3Srgb:					 return DXGI_FORMAT_BC3_UNORM_SRGB;
		case format::eBC5UNorm:					 return DXGI_FORMAT_BC5_UNORM;
		case format::eBC5SNorm:					 return DXGI_FORMAT_BC5_SNORM;
		case format::eBC7UNorm:					 return DXGI_FORMAT_BC7_UNORM;
		case format::eBC7Srgb:					 return DXGI_FORMAT_BC7_UNORM_SRGB;
		case format::eBC6HUFloat:				 return DXGI_FORMAT_BC6H_UF16;
		case format::eBC6HSFloat:				 return DXGI_FORMAT_BC6H_SF16;
		case format::eX8D24UNorm:				 return DXGI_FORMAT_D24_UNORM_S8_UINT;
		case format::eG8B8R8Biplanar420UNorm:	 return DXGI_FORMAT_NV12;
		case format::eG10B10R10Biplanar420UNorm: return DXGI_FORMAT_P010;
		case format::eG8B8R8Triplanar420UNorm:	 return DXGI_FORMAT_UNKNOWN;
		case format::eUndefined:				 return DXGI_FORMAT_UNKNOWN;
		}

		return DXGI_FORMAT_UNKNOWN;
	}

	[[nodiscard]] UINT map_sample_count(sample_count samples) AZO_NOEXCEPT
	{
		switch (samples)
		{
		case sample_count::e2:	return 2;
		case sample_count::e4:	return 4;
		case sample_count::e8:	return 8;
		case sample_count::e16: return 16;
		case sample_count::e1:	return 1;
		}

		return 1;
	}

	[[nodiscard]] D3D12_RESOURCE_DIMENSION map_resource_dimension(texture_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_type::eTex1D:	 return D3D12_RESOURCE_DIMENSION_TEXTURE1D;
		case texture_type::eTex3D:	 return D3D12_RESOURCE_DIMENSION_TEXTURE3D;
		case texture_type::eTex2D:
		case texture_type::eTexCube: return D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		}

		return D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	}

	[[nodiscard]] D3D12_RESOURCE_FLAGS map_texture_resource_flags(rhi::flags<texture_usage> usage) AZO_NOEXCEPT
	{
		D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;
		if (usage.contains(texture_usage::eColorAttachment))
		{
			flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		}

		if (usage.contains(texture_usage::eDepthStencilAttachment))
		{
			flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
			if (!usage.contains(texture_usage::eSampled))
			{
				flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
			}
		}

		if (usage.contains(texture_usage::eStorage))
		{
			flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		}

		return flags;
	}

	[[nodiscard]] DXGI_FORMAT depth_typeless_resource_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_D16_UNORM:			   return DXGI_FORMAT_R16_TYPELESS;
		case DXGI_FORMAT_D24_UNORM_S8_UINT:	   return DXGI_FORMAT_R24G8_TYPELESS;
		case DXGI_FORMAT_D32_FLOAT:			   return DXGI_FORMAT_R32_TYPELESS;
		case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32G8X24_TYPELESS;
		default:							   return format;
		}
	}

	[[nodiscard]] DXGI_FORMAT depth_srv_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_D16_UNORM:			   return DXGI_FORMAT_R16_UNORM;
		case DXGI_FORMAT_D24_UNORM_S8_UINT:	   return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		case DXGI_FORMAT_D32_FLOAT:			   return DXGI_FORMAT_R32_FLOAT;
		case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
		default:							   return format;
		}
	}

	[[nodiscard]] DXGI_FORMAT typeless_resource_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_R8_UNORM:
		case DXGI_FORMAT_R8_UINT:
		case DXGI_FORMAT_R8_SINT:			  return DXGI_FORMAT_R8_TYPELESS;
		case DXGI_FORMAT_R8G8_UNORM:		  return DXGI_FORMAT_R8G8_TYPELESS;
		case DXGI_FORMAT_R8G8B8A8_UNORM:
		case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
		case DXGI_FORMAT_B8G8R8A8_UNORM:
		case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
		case DXGI_FORMAT_R16_UINT:
		case DXGI_FORMAT_R16_SINT:
		case DXGI_FORMAT_R16_FLOAT:			  return DXGI_FORMAT_R16_TYPELESS;
		case DXGI_FORMAT_R16G16_FLOAT:		  return DXGI_FORMAT_R16G16_TYPELESS;
		case DXGI_FORMAT_R16G16B16A16_FLOAT:  return DXGI_FORMAT_R16G16B16A16_TYPELESS;
		case DXGI_FORMAT_R10G10B10A2_UNORM:	  return DXGI_FORMAT_R10G10B10A2_TYPELESS;
		case DXGI_FORMAT_R32_UINT:
		case DXGI_FORMAT_R32_SINT:
		case DXGI_FORMAT_R32_FLOAT:			  return DXGI_FORMAT_R32_TYPELESS;
		case DXGI_FORMAT_R32G32_FLOAT:		  return DXGI_FORMAT_R32G32_TYPELESS;
		case DXGI_FORMAT_R32G32B32_FLOAT:	  return DXGI_FORMAT_R32G32B32_TYPELESS;
		case DXGI_FORMAT_R32G32B32A32_FLOAT:  return DXGI_FORMAT_R32G32B32A32_TYPELESS;
		case DXGI_FORMAT_BC1_UNORM:
		case DXGI_FORMAT_BC1_UNORM_SRGB:	  return DXGI_FORMAT_BC1_TYPELESS;
		case DXGI_FORMAT_BC3_UNORM:
		case DXGI_FORMAT_BC3_UNORM_SRGB:	  return DXGI_FORMAT_BC3_TYPELESS;
		case DXGI_FORMAT_BC5_UNORM:
		case DXGI_FORMAT_BC5_SNORM:			  return DXGI_FORMAT_BC5_TYPELESS;
		case DXGI_FORMAT_BC6H_UF16:
		case DXGI_FORMAT_BC6H_SF16:			  return DXGI_FORMAT_BC6H_TYPELESS;
		case DXGI_FORMAT_BC7_UNORM:
		case DXGI_FORMAT_BC7_UNORM_SRGB:	  return DXGI_FORMAT_BC7_TYPELESS;
		default:							  return depth_typeless_resource_format(format);
		}
	}

	[[nodiscard]] D3D12_RESOURCE_DESC make_texture_resource_desc(const texture_desc & desc) AZO_NOEXCEPT
	{
		const std::uint32_t arrayOrDepth = desc.type == texture_type::eTex3D ? desc.depth : desc.arrayLayers;

		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Dimension		  = map_resource_dimension(desc.type);
		resourceDesc.Width			  = desc.width;
		resourceDesc.Height			  = desc.height;
		resourceDesc.DepthOrArraySize = static_cast<UINT16>(arrayOrDepth);
		resourceDesc.MipLevels		  = static_cast<UINT16>(desc.mipLevels);
		resourceDesc.Format			  = map_format(desc.format);
		if (desc.usage.contains(texture_usage::eDepthStencilAttachment) && desc.usage.contains(texture_usage::eSampled))
		{
			resourceDesc.Format = depth_typeless_resource_format(resourceDesc.Format);
		}
		else if (desc.allowFormatViews)
		{
			resourceDesc.Format = typeless_resource_format(resourceDesc.Format);
		}

		resourceDesc.SampleDesc.Count = map_sample_count(desc.samples);
		resourceDesc.Layout			  = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		resourceDesc.Flags			  = map_texture_resource_flags(desc.usage);

		return resourceDesc;
	}

	texture_handle d3d12_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!d3d12_refuse_unexportable(desc.exportableHandleTypes,
				flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Resource,
				"texture creation asked for an external handle type Direct3D 12 cannot export",
				error))
		{
			return texture_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createTexture");

		auto * device			 = static_cast<d3d12_device *>(impl);
		const DXGI_FORMAT format = map_format(desc.format);
		if (format == DXGI_FORMAT_UNKNOWN)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFormat, "texture format is undefined or unsupported");
		}

		if (desc.allowFormatViews && typeless_resource_format(format) == format)
		{
			return fail_value<texture_handle>(
				error, error_code::eUnsupportedFormat, "allowFormatViews needs a format with a Direct3D 12 typeless family, which this one has not");
		}

		if (desc.width == 0 || desc.height == 0 || desc.depth == 0)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
		}

		if (desc.mipLevels > detail_rhi::max_mip_levels(desc.width, desc.height, desc.type == texture_type::eTex3D ? desc.depth : 1))
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
		}
		else if (desc.arrayLayers == 0)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "a texture must have at least one array layer");
		}

		const D3D12_RESOURCE_DESC resourceDesc = make_texture_resource_desc(desc);

		D3D12_CLEAR_VALUE clearValue{};
		D3D12_CLEAR_VALUE * clearPtr = nullptr;
		if (desc.usage.contains(texture_usage::eColorAttachment))
		{
			clearValue.Format = format;
			clearPtr		  = &clearValue;
		}
		else if (desc.usage.contains(texture_usage::eDepthStencilAttachment))
		{
			clearValue.Format				= format;
			clearValue.DepthStencil.Depth	= 1.0f;
			clearValue.DepthStencil.Stencil = 0;
			clearPtr						= &clearValue;
		}

		if (desc.allowSparseBinding)
		{
			if (desc.type == texture_type::eTex1D)
			{
				return fail_value<texture_handle>(
					error, error_code::eInvalidArgument, "Direct3D 12 has no 64KB tiled layout for a 1D texture, so a 1D texture cannot be sparse");
			}

			if (!desc.exportableHandleTypes.empty())
			{
				return fail_value<texture_handle>(error,
					error_code::eUnsupportedFeature,
					"Direct3D 12 shares memory through a heap and a reserved resource has none, so a sparse texture cannot also be exportable");
			}

			D3D12_RESOURCE_DESC reservedDesc = resourceDesc;
			reservedDesc.Layout				 = D3D12_TEXTURE_LAYOUT_64KB_UNDEFINED_SWIZZLE;

			ComPtr<ID3D12Resource> reserved;
			if (FAILED(device->device->CreateReservedResource(&reservedDesc, D3D12_RESOURCE_STATE_COMMON, clearPtr, IID_PPV_ARGS(reserved.GetAddressOf()))))
			{
				return fail_value<texture_handle>(error, error_code::eOutOfDeviceMemory, "CreateReservedResource failed for a sparse texture");
			}

			name_d3d12_object(reserved.Get(), desc.debugName, device->debugNames);

			return return_value(device->textureSlots.store(texture_slot{
									.resource	   = std::move(reserved),
									.format		   = format,
									.rhiFormat	   = desc.format,
									.type		   = desc.type,
									.mipLevels	   = desc.mipLevels,
									.arrayLayers   = static_cast<std::uint32_t>(reservedDesc.DepthOrArraySize),
									.usage		   = desc.usage,
									.mutableFormat = desc.allowFormatViews,
									.reserved	   = true,
									.desc		   = detail_rhi::recorded(desc),
								}),
				error);
		}

		D3D12MA::ALLOCATION_DESC allocationDesc{};
		allocationDesc.HeapType = D3D12_HEAP_TYPE_DEFAULT;

		if (!desc.exportableHandleTypes.empty())
		{
			allocationDesc.ExtraHeapFlags |= D3D12_HEAP_FLAG_SHARED;
			allocationDesc.Flags |= D3D12MA::ALLOCATION_FLAG_COMMITTED;
		}

		ComPtr<D3D12MA::Allocation> allocation;
		ComPtr<ID3D12Resource> resource;
		const HRESULT hr = device->allocator->CreateResource(
			&allocationDesc, &resourceDesc, D3D12_RESOURCE_STATE_COMMON, clearPtr, allocation.GetAddressOf(), IID_PPV_ARGS(resource.GetAddressOf()));
		if (FAILED(hr))
		{
			return fail_value<texture_handle>(error, error_code::eOutOfDeviceMemory, "D3D12MA::CreateResource failed for a texture");
		}

		name_d3d12_object(resource.Get(), desc.debugName, device->debugNames);

		texture_slot slot
		{
			.allocation			   = std::move(allocation),
			.resource			   = std::move(resource),
			.format				   = format,
			.rhiFormat			   = desc.format,
			.type				   = desc.type,
			.mipLevels			   = desc.mipLevels,
			.arrayLayers		   = static_cast<std::uint32_t>(resourceDesc.DepthOrArraySize),
			.usage				   = desc.usage,
			.mutableFormat		   = desc.allowFormatViews,
			.exportableHandleTypes = desc.exportableHandleTypes,
			.desc				   = detail_rhi::recorded(desc),
		};
		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.resource, slot.resource.Get(), slot.allocation->GetSize(), detail_rhi::GpuTexturePool);

		return return_value(device->textureSlots.store(std::move(slot)), error);
	}

	bool d3d12_get_texture_info(void * impl, const texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getTextureInfo");

		auto * device = static_cast<d3d12_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "getTextureInfo output pointer is null");
		}

		const texture_slot * const slot = device->textureSlots.resolve(texture, false);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getTextureInfo names a texture this device did not create");
		}

		if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
		{
			return fail(error, error_code::eUnsupportedFeature, "a swapchain back buffer has no texture description; ask the swapchain instead");
		}

		const std::uint64_t allocated = slot->allocation != nullptr ? slot->allocation->GetSize() : 0;

		*out = texture_info{
			.desc			= slot->desc,
			.allocationSize = allocated,
		};

		return true;
	}

	bool d3d12_get_buffer_info(void * impl, const buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getBufferInfo");

		auto * device = static_cast<d3d12_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "getBufferInfo output pointer is null");
		}

		const buffer_slot * const slot = device->bufferSlots.resolve(buffer, false);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getBufferInfo names a buffer this device did not create");
		}

		const std::uint64_t allocated = slot->allocation != nullptr ? slot->allocation->GetSize() : 0;

		const memory_access access = !slot->hostVisible						   ? memory_access::eGpuOnly
									 : host_reads_are_coherent(slot->heapType) ? memory_access::eCpuVisibleCoherent
																			   : memory_access::eCpuVisible;

		*out = buffer_info{
			.desc			= slot->desc,
			.allocationSize = allocated,
			.memoryAccess	= access,
		};

		return true;
	}

	bool d3d12_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getTextureMemoryInfo");

		auto * device = static_cast<d3d12_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "memory info output is null");
		}

		if (map_format(desc.format) == DXGI_FORMAT_UNKNOWN)
		{
			return fail(error, error_code::eUnsupportedFormat, "texture format is undefined or unsupported");
		}

		const D3D12_RESOURCE_DESC resourceDesc	  = make_texture_resource_desc(desc);
		const D3D12_RESOURCE_ALLOCATION_INFO info = device->device->GetResourceAllocationInfo(0, 1, &resourceDesc);
		*out									  = memory_info{
			.size	   = info.SizeInBytes,
			.alignment = info.Alignment,
		};

		return succeed(error);
	}

	bool d3d12_destroy_texture(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyTexture");
		const texture_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		texture_slot * slot = device->textureSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid texture handle");
		}

		if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
		{
			return succeed(error);
		}

		if (slot->lifetime == slot_lifetime::eAdopted)
		{
			slot->resource.Reset();
			AZO_DISCARD(device->textureSlots.retire(slotHandle, true));
			return succeed(error);
		}

		AZO_RHI_PROFILE_RELEASE_ALLOCATION(slot->memory);
		slot->resource.Reset();
		slot->allocation.Reset();
		AZO_DISCARD(device->textureSlots.retire(slotHandle, true));

		return succeed(error);
	}

	[[nodiscard]] texture_slot * resolve_texture(d3d12_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		texture_slot * slot = device->textureSlots.resolve(handle, HandleAlreadyChecked);

		return slot != nullptr && slot->resource != nullptr ? slot : nullptr;
	}

	void fill_rtv_desc(D3D12_RENDER_TARGET_VIEW_DESC & rtv, DXGI_FORMAT format, const texture_view_desc & desc) AZO_NOEXCEPT
	{
		const texture_subresource_range & range = desc.range;
		rtv.Format								= format;
		switch (desc.type)
		{
		case texture_view_type::eTex1D:
			rtv.ViewDimension	   = D3D12_RTV_DIMENSION_TEXTURE1D;
			rtv.Texture1D.MipSlice = range.baseMip;
			break;
		case texture_view_type::eTex1DArray:
			rtv.ViewDimension				   = D3D12_RTV_DIMENSION_TEXTURE1DARRAY;
			rtv.Texture1DArray.MipSlice		   = range.baseMip;
			rtv.Texture1DArray.FirstArraySlice = range.baseLayer;
			rtv.Texture1DArray.ArraySize	   = range.layerCount;
			break;
		case texture_view_type::eTex3D:
			rtv.ViewDimension		  = D3D12_RTV_DIMENSION_TEXTURE3D;
			rtv.Texture3D.MipSlice	  = range.baseMip;
			rtv.Texture3D.FirstWSlice = range.baseLayer;
			rtv.Texture3D.WSize		  = range.layerCount;
			break;
		case texture_view_type::eTex2DArray:
		case texture_view_type::eTexCube:
		case texture_view_type::eTexCubeArray:
			rtv.ViewDimension				   = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
			rtv.Texture2DArray.MipSlice		   = range.baseMip;
			rtv.Texture2DArray.FirstArraySlice = range.baseLayer;
			rtv.Texture2DArray.ArraySize	   = range.layerCount;
			break;
		case texture_view_type::eTex2D:
			rtv.ViewDimension	   = D3D12_RTV_DIMENSION_TEXTURE2D;
			rtv.Texture2D.MipSlice = range.baseMip;
			break;
		}
	}

	void fill_dsv_desc(D3D12_DEPTH_STENCIL_VIEW_DESC & dsv, DXGI_FORMAT format, const texture_view_desc & desc) AZO_NOEXCEPT
	{
		const texture_subresource_range & range = desc.range;
		dsv.Format								= format;
		dsv.Flags								= D3D12_DSV_FLAG_NONE;
		switch (desc.type)
		{
		case texture_view_type::eTex1D:
			dsv.ViewDimension	   = D3D12_DSV_DIMENSION_TEXTURE1D;
			dsv.Texture1D.MipSlice = range.baseMip;
			break;
		case texture_view_type::eTex1DArray:
			dsv.ViewDimension				   = D3D12_DSV_DIMENSION_TEXTURE1DARRAY;
			dsv.Texture1DArray.MipSlice		   = range.baseMip;
			dsv.Texture1DArray.FirstArraySlice = range.baseLayer;
			dsv.Texture1DArray.ArraySize	   = range.layerCount;
			break;
		case texture_view_type::eTex2DArray:
		case texture_view_type::eTexCube:
		case texture_view_type::eTexCubeArray:
			dsv.ViewDimension				   = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
			dsv.Texture2DArray.MipSlice		   = range.baseMip;
			dsv.Texture2DArray.FirstArraySlice = range.baseLayer;
			dsv.Texture2DArray.ArraySize	   = range.layerCount;
			break;
		case texture_view_type::eTex3D:
		case texture_view_type::eTex2D:
			dsv.ViewDimension	   = D3D12_DSV_DIMENSION_TEXTURE2D;
			dsv.Texture2D.MipSlice = range.baseMip;
			break;
		}
	}

	[[nodiscard]] UINT d3d12_component_source(component_swizzle swizzle, UINT self) AZO_NOEXCEPT
	{
		switch (swizzle)
		{
		case component_swizzle::eIdentity: return self;
		case component_swizzle::eZero:	   return D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_0;
		case component_swizzle::eOne:	   return D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1;
		case component_swizzle::eR:		   return D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0;
		case component_swizzle::eG:		   return D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_1;
		case component_swizzle::eB:		   return D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_2;
		case component_swizzle::eA:		   return D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_3;
		}

		return self;
	}

	[[nodiscard]] UINT d3d12_shader_component_mapping(component_mapping mapping) AZO_NOEXCEPT
	{
		return D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(d3d12_component_source(mapping.r, D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0),
			d3d12_component_source(mapping.g, D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_1),
			d3d12_component_source(mapping.b, D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_2),
			d3d12_component_source(mapping.a, D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_3));
	}

	texture_view_handle d3d12_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createTextureView");

		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Resource> resource;
		flags<texture_usage> usage;
		DXGI_FORMAT textureFormat = DXGI_FORMAT_UNKNOWN;
		bool mutableFormat		  = false;
		rhi::format rhiFormat	  = format::eUndefined;
		std::uint32_t texMips	  = 1;
		std::uint32_t texLayers	  = 1;
		{
			texture_slot * slot = resolve_texture(device, texture);
			if (slot == nullptr)
			{
				return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "texture view of an invalid texture handle");
			}

			resource	  = slot->resource;
			usage		  = slot->usage;
			textureFormat = slot->format;
			mutableFormat = slot->mutableFormat;
			rhiFormat	  = slot->rhiFormat;
			texMips		  = slot->mipLevels;
			texLayers	  = slot->arrayLayers;
		}

		if (const char * rule = detail_rhi::view_range_refusal(desc.type, desc.range, texMips, texLayers); rule != nullptr)
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, rule);
		}

		const std::uint32_t plane = plane_index_of(desc.range.aspects);

		if (desc.ycbcrConversion != nullptr)
		{
			return fail_value<texture_view_handle>(
				error, error_code::eUnsupportedFeature, "Direct3D 12 has no sampler Y'CbCr conversion, so convert in the shader over per-plane views");
		}

		if (plane == NoPlane && is_multi_planar_format(rhiFormat))
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, "a texture view of a multi-planar format must name a plane aspect");
		}

		DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
		if (plane != NoPlane)
		{
			const rhi::format planeFormat = plane_format_of(rhiFormat, plane);
			if (planeFormat == format::eUndefined)
			{
				return fail_value<texture_view_handle>(
					error, error_code::eInvalidArgument, "texture view names a plane the source texture's format does not have");
			}

			format = desc.format == format::eUndefined ? map_format(planeFormat) : map_format(desc.format);
		}
		else
		{
			format = desc.format == format::eUndefined ? textureFormat : map_format(desc.format);
		}

		if (format == DXGI_FORMAT_UNKNOWN)
		{
			return fail_value<texture_view_handle>(error, error_code::eUnsupportedFormat, "texture view format is unsupported");
		}

		if (plane == NoPlane && format != textureFormat && !mutableFormat)
		{
			return fail_value<texture_view_handle>(
				error, error_code::eInvalidArgument, "texture view names a format the source texture was not created with allowFormatViews for");
		}

		if (!desc.swizzle.is_identity() && usage_forbids_swizzle(resolve_view_usage(desc.usage, usage)))
		{
			return fail_value<texture_view_handle>(
				error, error_code::eInvalidArgument, "a swizzled texture view must be sampled only, so narrow texture_view_desc::usage to eSampled");
		}

		std::uint32_t rtvIndex = InvalidIndex;
		std::uint32_t dsvIndex = InvalidIndex;
		if (usage.contains(texture_usage::eDepthStencilAttachment))
		{
			dsvIndex = device->dsvHeap.allocate();
			if (dsvIndex == InvalidIndex)
			{
				return fail_value<texture_view_handle>(error, error_code::eOutOfDeviceMemory, "out of D3D12 depth-stencil view descriptors");
			}

			D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
			fill_dsv_desc(dsv, format, desc);
			device->device->CreateDepthStencilView(resource.Get(), &dsv, device->dsvHeap.handle(dsvIndex));
		}

		if (usage.contains(texture_usage::eColorAttachment))
		{
			rtvIndex = device->rtvHeap.allocate();
			if (rtvIndex == InvalidIndex)
			{
				device->dsvHeap.free(dsvIndex);
				return fail_value<texture_view_handle>(error, error_code::eOutOfDeviceMemory, "out of D3D12 render-target view descriptors");
			}

			D3D12_RENDER_TARGET_VIEW_DESC rtv{};
			fill_rtv_desc(rtv, format, desc);
			device->device->CreateRenderTargetView(resource.Get(), &rtv, device->rtvHeap.handle(rtvIndex));
		}

		return return_value(device->textureViewSlots.store(texture_view_slot{
								.texture				= texture,
								.format					= format,
								.type					= desc.type,
								.range					= desc.range,
								.rtvIndex				= rtvIndex,
								.dsvIndex				= dsvIndex,
								.planeSlice				= plane == NoPlane ? 0u : plane,
								.shaderComponentMapping = d3d12_shader_component_mapping(desc.swizzle),
							}),
			error);
	}

	bool d3d12_destroy_texture_view(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyTextureView");
		const texture_view_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		texture_view_slot * slot = device->textureViewSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid texture view handle");
		}

		if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
		{
			return succeed(error);
		}

		if (slot->lifetime == slot_lifetime::eAdopted)
		{
			AZO_DISCARD(device->textureViewSlots.retire(slotHandle, true));
			return succeed(error);
		}

		device->rtvHeap.free(slot->rtvIndex);
		device->dsvHeap.free(slot->dsvIndex);
		slot->rtvIndex = InvalidIndex;
		slot->dsvIndex = InvalidIndex;
		AZO_DISCARD(device->textureViewSlots.retire(slotHandle, true));

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

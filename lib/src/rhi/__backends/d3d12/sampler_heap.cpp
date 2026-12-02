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
	#include "azoth/rhi/backend/__detail/table_validation.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	[[nodiscard]] D3D12_TEXTURE_ADDRESS_MODE map_address_mode(address_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case address_mode::eMirroredRepeat:	   return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
		case address_mode::eClampToEdge:	   return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		case address_mode::eClampToBorder:	   return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
		case address_mode::eMirrorClampToEdge: return D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
		case address_mode::eRepeat:			   return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
		}

		return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	}

	[[nodiscard]] D3D12_COMPARISON_FUNC map_compare_op(compare_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case compare_op::eNever:		  return D3D12_COMPARISON_FUNC_NEVER;
		case compare_op::eLess:			  return D3D12_COMPARISON_FUNC_LESS;
		case compare_op::eEqual:		  return D3D12_COMPARISON_FUNC_EQUAL;
		case compare_op::eLessOrEqual:	  return D3D12_COMPARISON_FUNC_LESS_EQUAL;
		case compare_op::eGreater:		  return D3D12_COMPARISON_FUNC_GREATER;
		case compare_op::eNotEqual:		  return D3D12_COMPARISON_FUNC_NOT_EQUAL;
		case compare_op::eGreaterOrEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
		case compare_op::eAlways:		  return D3D12_COMPARISON_FUNC_ALWAYS;
		}

		return D3D12_COMPARISON_FUNC_ALWAYS;
	}

	void fill_border_color(float (&out)[4], border_color color) AZO_NOEXCEPT
	{
		switch (color)
		{
		case border_color::eOpaqueBlackFloat:
		case border_color::eOpaqueBlackInt:
			out[0] = out[1] = out[2] = 0.0f;
			out[3]					 = 1.0f;
			break;
		case border_color::eOpaqueWhiteFloat:
		case border_color::eOpaqueWhiteInt:		   out[0] = out[1] = out[2] = out[3] = 1.0f; break;
		case border_color::eTransparentBlackFloat:
		case border_color::eTransparentBlackInt:   out[0] = out[1] = out[2] = out[3] = 0.0f; break;
		}
	}

	[[nodiscard]] D3D12_FILTER map_filter(const sampler_desc & desc) AZO_NOEXCEPT
	{
		const D3D12_FILTER_REDUCTION_TYPE reduction = desc.compareEnable ? D3D12_FILTER_REDUCTION_TYPE_COMPARISON : D3D12_FILTER_REDUCTION_TYPE_STANDARD;
		if (desc.anisotropyEnable)
		{
			return D3D12_ENCODE_ANISOTROPIC_FILTER(reduction);
		}

		const D3D12_FILTER_TYPE minFilter = desc.minFilter == filter::eLinear ? D3D12_FILTER_TYPE_LINEAR : D3D12_FILTER_TYPE_POINT;
		const D3D12_FILTER_TYPE magFilter = desc.magFilter == filter::eLinear ? D3D12_FILTER_TYPE_LINEAR : D3D12_FILTER_TYPE_POINT;
		const D3D12_FILTER_TYPE mipFilter = desc.mipmapMode == mipmap_mode::eLinear ? D3D12_FILTER_TYPE_LINEAR : D3D12_FILTER_TYPE_POINT;

		return D3D12_ENCODE_BASIC_FILTER(minFilter, magFilter, mipFilter, reduction);
	}

	sampler_handle d3d12_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createSampler");

		auto * device = static_cast<d3d12_device *>(impl);

		if (desc.ycbcrConversion != nullptr)
		{
			return fail_value<sampler_handle>(
				error, error_code::eUnsupportedFeature, "Direct3D 12 has no sampler Y'CbCr conversion, so convert in the shader over per-plane views");
		}

		if (const rhi::result<void> checked = detail_rhi::check_sampler_desc(desc, device->caps); !checked)
		{
			return fail_value<sampler_handle>(error, checked.get_error().code, checked.get_error().message);
		}

		D3D12_SAMPLER_DESC sampler{};
		sampler.Filter		   = map_filter(desc);
		sampler.AddressU	   = map_address_mode(desc.addressU);
		sampler.AddressV	   = map_address_mode(desc.addressV);
		sampler.AddressW	   = map_address_mode(desc.addressW);
		sampler.MipLODBias	   = desc.mipLodBias;
		sampler.MaxAnisotropy  = static_cast<UINT>(desc.maxAnisotropy);
		sampler.ComparisonFunc = desc.compareEnable ? map_compare_op(desc.compareOp) : D3D12_COMPARISON_FUNC_NEVER;
		sampler.MinLOD		   = desc.minLod;
		sampler.MaxLOD		   = desc.maxLod;
		fill_border_color(sampler.BorderColor, desc.borderColor);

		return return_value(device->samplerSlots.store(sampler_slot{ .desc = sampler }), error);
	}

	bool d3d12_destroy_sampler(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroySampler");
		const sampler_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		if (device->samplerSlots.resolve(slotHandle, true) == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid sampler handle");
		}

		AZO_DISCARD(device->samplerSlots.retire(slotHandle, true));

		return succeed(error);
	}

	[[nodiscard]] D3D12_HEAP_TYPE map_heap_class(heap_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case heap_type::eCpuUpload:	  return D3D12_HEAP_TYPE_UPLOAD;
		case heap_type::eCpuReadback: return D3D12_HEAP_TYPE_READBACK;
		case heap_type::eGpuLocal:
		case heap_type::eTransient:	  return D3D12_HEAP_TYPE_DEFAULT;
		}

		return D3D12_HEAP_TYPE_DEFAULT;
	}

	[[nodiscard]] heap_slot * resolve_heap(d3d12_device * device, heap_handle handle) AZO_NOEXCEPT
	{
		return device->heapSlots.resolve(handle, HandleAlreadyChecked);
	}

	heap_handle d3d12_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!d3d12_refuse_unexportable(desc.exportableHandleTypes,
				flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Heap,
				"heap creation asked for an external handle type Direct3D 12 cannot export",
				error))
		{
			return heap_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createHeap");

		auto * device = static_cast<d3d12_device *>(impl);

		if (desc.size == 0)
		{
			return fail_value<heap_handle>(error, error_code::eInvalidArgument, "heap size must be greater than zero");
		}

		D3D12_HEAP_DESC heapDesc{};
		heapDesc.SizeInBytes	 = desc.size;
		heapDesc.Properties.Type = map_heap_class(desc.type);
		heapDesc.Alignment		 = desc.alignment != 0 ? desc.alignment : D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
		heapDesc.Flags			 = desc.allowTextures ? D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES : D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;

		if (!desc.exportableHandleTypes.empty())
		{
			if (heapDesc.Properties.Type != D3D12_HEAP_TYPE_DEFAULT)
			{
				return fail_value<heap_handle>(
					error, error_code::eUnsupportedFeature, "Direct3D 12 cannot share upload or readback memory, so an exportable heap must be device local");
			}

			heapDesc.Flags |= D3D12_HEAP_FLAG_SHARED;
		}

		ComPtr<ID3D12Heap> heap;
		if (FAILED(device->device->CreateHeap(&heapDesc, IID_PPV_ARGS(heap.GetAddressOf()))))
		{
			return fail_value<heap_handle>(error, error_code::eOutOfDeviceMemory, "ID3D12Device::CreateHeap failed");
		}

		heap_slot slot
		{
			.heap				   = std::move(heap),
			.type				   = heapDesc.Properties.Type,
			.size				   = desc.size,
			.exportableHandleTypes = desc.exportableHandleTypes,
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.heap, slot.heap.Get(), slot.size, detail_rhi::GpuHeapPool);

		return return_value(device->heapSlots.store(std::move(slot)), error);
	}

	buffer_handle d3d12_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createPlacedBuffer");

		auto * device = static_cast<d3d12_device *>(impl);

		if (desc.buffer.size == 0)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "placed buffer size must be greater than zero");
		}

		ComPtr<ID3D12Heap> heap;
		D3D12_HEAP_TYPE heapType = D3D12_HEAP_TYPE_DEFAULT;
		{
			heap_slot * heapSlot = resolve_heap(device, desc.heap);
			if (heapSlot == nullptr)
			{
				return fail_value<buffer_handle>(error, error_code::eInvalidHandle, "placed buffer references an invalid heap");
			}

			heap	 = heapSlot->heap;
			heapType = heapSlot->type;
		}

		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Dimension		  = D3D12_RESOURCE_DIMENSION_BUFFER;
		resourceDesc.Width			  = desc.buffer.size;
		resourceDesc.Height			  = 1;
		resourceDesc.DepthOrArraySize = 1;
		resourceDesc.MipLevels		  = 1;
		resourceDesc.Format			  = DXGI_FORMAT_UNKNOWN;
		resourceDesc.SampleDesc.Count = 1;
		resourceDesc.Layout			  = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		resourceDesc.Flags			  = map_buffer_resource_flags(desc.buffer.usage);

		if (desc.buffer.usage.contains(buffer_usage::eAccelerationStructureStorage) && heapType != D3D12_HEAP_TYPE_DEFAULT)
		{
			return fail_value<buffer_handle>(error,
				error_code::eInvalidArgument,
				"an acceleration structure buffer must be placed in a device-local heap, since Direct3D 12 places one only in the default heap");
		}

		ComPtr<ID3D12Resource> resource;
		if (FAILED(device->device->CreatePlacedResource(
				heap.Get(), desc.offset, &resourceDesc, initial_buffer_state(heapType, desc.buffer.usage), nullptr, IID_PPV_ARGS(resource.GetAddressOf()))))
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfDeviceMemory, "CreatePlacedResource failed for a buffer");
		}

		const bool hostVisible = heapType == D3D12_HEAP_TYPE_UPLOAD || heapType == D3D12_HEAP_TYPE_READBACK;

		return return_value(device->bufferSlots.store(buffer_slot{
								.resource	 = std::move(resource),
								.size		 = desc.buffer.size,
								.hostVisible = hostVisible,
								.heapType	 = heapType,
								.desc		 = detail_rhi::recorded(desc.buffer),
							}),
			error);
	}

	texture_handle d3d12_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createPlacedTexture");

		auto * device			 = static_cast<d3d12_device *>(impl);
		const DXGI_FORMAT format = map_format(desc.texture.format);
		if (format == DXGI_FORMAT_UNKNOWN)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFormat, "placed texture format is undefined or unsupported");
		}

		if (desc.texture.allowFormatViews && typeless_resource_format(format) == format)
		{
			return fail_value<texture_handle>(
				error, error_code::eUnsupportedFormat, "allowFormatViews needs a format with a Direct3D 12 typeless family, which this one has not");
		}

		if (desc.texture.width == 0 || desc.texture.height == 0 || desc.texture.depth == 0)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
		}

		if (desc.texture.mipLevels >
			detail_rhi::max_mip_levels(desc.texture.width, desc.texture.height, desc.texture.type == texture_type::eTex3D ? desc.texture.depth : 1))
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
		}

		ComPtr<ID3D12Heap> heap;
		{
			heap_slot * heapSlot = resolve_heap(device, desc.heap);
			if (heapSlot == nullptr)
			{
				return fail_value<texture_handle>(error, error_code::eInvalidHandle, "placed texture references an invalid heap");
			}

			heap = heapSlot->heap;
		}

		const D3D12_RESOURCE_DESC resourceDesc = make_texture_resource_desc(desc.texture);
		ComPtr<ID3D12Resource> resource;
		if (FAILED(device->device->CreatePlacedResource(
				heap.Get(), desc.offset, &resourceDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(resource.GetAddressOf()))))
		{
			return fail_value<texture_handle>(error, error_code::eOutOfDeviceMemory, "CreatePlacedResource failed for a texture");
		}

		return return_value(device->textureSlots.store(texture_slot{
								.resource	   = std::move(resource),
								.format		   = format,
								.rhiFormat	   = desc.texture.format,
								.type		   = desc.texture.type,
								.mipLevels	   = desc.texture.mipLevels,
								.arrayLayers   = static_cast<std::uint32_t>(resourceDesc.DepthOrArraySize),
								.usage		   = desc.texture.usage,
								.mutableFormat = desc.texture.allowFormatViews,
								.desc		   = detail_rhi::recorded(desc.texture),
							}),
			error);
	}

	bool d3d12_destroy_heap(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyHeap");
		const heap_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		heap_slot * slot = device->heapSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid heap handle");
		}

		AZO_RHI_PROFILE_RELEASE_ALLOCATION(slot->memory);
		slot->heap.Reset();
		AZO_DISCARD(device->heapSlots.retire(slotHandle, true));

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

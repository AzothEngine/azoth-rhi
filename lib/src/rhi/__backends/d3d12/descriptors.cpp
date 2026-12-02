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
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <memory>

namespace azo::rhi::d3d12
{
	[[nodiscard]] sampler_slot * resolve_sampler(d3d12_device * device, sampler_handle handle) AZO_NOEXCEPT
	{
		return device->samplerSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] descriptor_set_slot * resolve_descriptor_set(d3d12_device * device, descriptor_set_handle handle) AZO_NOEXCEPT
	{
		return device->descriptorSetSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] std::uint32_t binding_offset_in_class(const azo::vector<descriptor_binding> & bindings, std::uint32_t binding, bool wantSampler) AZO_NOEXCEPT
	{
		std::uint32_t offset = 0;
		for (const descriptor_binding & b : bindings)
		{
			if (!(wantSampler ? uses_sampler_heap(b.type) : uses_resource_heap(b.type)))
			{
				continue;
			}

			if (b.binding == binding)
			{
				return offset;
			}

			offset += b.count;
		}

		return InvalidIndex;
	}

	[[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT
	{
		return { heap->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(index) * increment };
	}

	[[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT
	{
		return { heap->GetGPUDescriptorHandleForHeapStart().ptr + static_cast<UINT64>(index) * increment };
	}

	[[nodiscard]] D3D12_SRV_DIMENSION map_srv_dimension(texture_view_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_view_type::eTex1D:		   return D3D12_SRV_DIMENSION_TEXTURE1D;
		case texture_view_type::eTex3D:		   return D3D12_SRV_DIMENSION_TEXTURE3D;
		case texture_view_type::eTexCube:	   return D3D12_SRV_DIMENSION_TEXTURECUBE;
		case texture_view_type::eTex2DArray:   return D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
		case texture_view_type::eTexCubeArray: return D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
		case texture_view_type::eTex1DArray:   return D3D12_SRV_DIMENSION_TEXTURE1DARRAY;
		case texture_view_type::eTex2D:		   return D3D12_SRV_DIMENSION_TEXTURE2D;
		}

		return D3D12_SRV_DIMENSION_TEXTURE2D;
	}

	[[nodiscard]] D3D12_UAV_DIMENSION map_uav_dimension(texture_view_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_view_type::eTex1D:		   return D3D12_UAV_DIMENSION_TEXTURE1D;
		case texture_view_type::eTex1DArray:   return D3D12_UAV_DIMENSION_TEXTURE1DARRAY;
		case texture_view_type::eTex3D:		   return D3D12_UAV_DIMENSION_TEXTURE3D;
		case texture_view_type::eTex2DArray:
		case texture_view_type::eTexCube:
		case texture_view_type::eTexCubeArray: return D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
		case texture_view_type::eTex2D:		   return D3D12_UAV_DIMENSION_TEXTURE2D;
		}

		return D3D12_UAV_DIMENSION_TEXTURE2D;
	}

	void * d3d12_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createDescriptorArena");

		auto * device = static_cast<d3d12_device *>(impl);

		auto arena	  = std::make_unique<d3d12_descriptor_arena>();
		arena->object = publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>();
		arena->owner  = device;

		arena->resourceHeap		 = device->globalResourceHeap;
		arena->samplerHeap		 = device->globalSamplerHeap;
		arena->resourceStaging	 = device->globalResourceStaging;
		arena->samplerStaging	 = device->globalSamplerStaging;
		arena->resourceIncrement = device->globalResourceIncrement;
		arena->samplerIncrement	 = device->globalSamplerIncrement;
		arena->resourceCapacity	 = device->globalResourceCapacity;
		arena->samplerCapacity	 = device->globalSamplerCapacity;

		d3d12_descriptor_arena * raw = arena.get();
		device->descriptorArenas.push_back(std::move(arena));
		succeed(error);

		return raw;
	}

	descriptor_set_handle d3d12_descriptor_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.descriptorArena.allocate");

		auto * arena		  = static_cast<d3d12_descriptor_arena *>(impl);
		d3d12_device * device = arena->owner;

		descriptor_set_layout_slot * layout = resolve_descriptor_set_layout(device, desc.layout);
		if (layout == nullptr)
		{
			return fail_value<descriptor_set_handle>(error, error_code::eInvalidHandle, "descriptor set allocation references an invalid layout");
		}

		azo::vector<descriptor_binding> bindings = layout->bindings;
		for (descriptor_binding & binding : bindings)
		{
			if (binding.flags.contains(descriptor_binding_flag::eVariableDescriptorCount))
			{
				binding.count = desc.variableDescriptorCount;
			}
		}

		std::uint32_t resourceCount = 0;
		std::uint32_t samplerCount	= 0;
		for (const descriptor_binding & binding : bindings)
		{
			if (uses_resource_heap(binding.type))
			{
				resourceCount += binding.count;
			}

			if (uses_sampler_heap(binding.type))
			{
				samplerCount += binding.count;
			}
		}

		if (device->globalResourceNext + resourceCount > device->globalResourceCapacity ||
			device->globalSamplerNext + samplerCount > device->globalSamplerCapacity)
		{
			return fail_value<descriptor_set_handle>(error, error_code::eOutOfMemory, "the shared D3D12 descriptor heap is out of space");
		}

		descriptor_set_slot slot;
		slot.arena		   = arena;
		slot.resourceBase  = device->globalResourceNext;
		slot.resourceCount = resourceCount;
		slot.samplerBase   = device->globalSamplerNext;
		slot.samplerCount  = samplerCount;
		slot.bindings	   = std::move(bindings);

		device->globalResourceNext += resourceCount;
		device->globalSamplerNext += samplerCount;

		return return_value(device->descriptorSetSlots.store(std::move(slot)), error);
	}

	bool d3d12_descriptor_arena_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.descriptorArena.reset");

		auto * arena		= static_cast<d3d12_descriptor_arena *>(impl);
		arena->resourceNext = 0;
		arena->samplerNext	= 0;

		return succeed(error);
	}

	bool d3d12_destroy_descriptor_set(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyDescriptorSet");
		const descriptor_set_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		descriptor_set_slot * slot = device->descriptorSetSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid descriptor set handle");
		}

		slot->bindings.clear();
		slot->arena = nullptr;
		AZO_DISCARD(device->descriptorSetSlots.retire(slotHandle, true));

		return succeed(error);
	}

	[[nodiscard]] descriptor_type layout_buffer_type(const azo::vector<descriptor_binding> & bindings, std::uint32_t binding, descriptor_type fallback) AZO_NOEXCEPT
	{
		for (const descriptor_binding & b : bindings)
		{
			if (b.binding == binding)
			{
				return b.type;
			}
		}

		return fallback;
	}

	bool d3d12_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.updateDescriptorsBuffer");

		auto * device = static_cast<d3d12_device *>(impl);
		for (const descriptor_write_buffer & write : writes)
		{
			descriptor_set_slot * set = resolve_descriptor_set(device, write.set);
			buffer_slot * buffer	  = resolve_buffer(device, write.buffer);
			if (set == nullptr || buffer == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsBuffer with an invalid handle");
			}

			const std::uint32_t inClass = binding_offset_in_class(set->bindings, write.binding, false);
			if (inClass == InvalidIndex)
			{
				return fail(error, error_code::eInvalidArgument, "updateDescriptorsBuffer binding is not in the set");
			}

			d3d12_descriptor_arena * arena		  = set->arena;
			const std::uint32_t index			  = set->resourceBase + inClass + write.arrayIndex;
			const D3D12_CPU_DESCRIPTOR_HANDLE cpu = cpu_handle_at(arena->resourceStaging.Get(), arena->resourceIncrement, index);
			const std::uint64_t range			  = write.range == std::numeric_limits<std::uint64_t>::max() ? buffer->size - write.offset : write.range;

			switch (layout_buffer_type(set->bindings, write.binding, write.type))
			{
			case descriptor_type::eUniformBuffer:
			case descriptor_type::eDynamicUniformBuffer:
			{
				D3D12_CONSTANT_BUFFER_VIEW_DESC cbv{};
				cbv.BufferLocation = buffer->resource->GetGPUVirtualAddress() + write.offset;
				cbv.SizeInBytes	   = static_cast<UINT>((range + 255) & ~static_cast<std::uint64_t>(255));
				device->device->CreateConstantBufferView(&cbv, cpu);
				break;
			}
			case descriptor_type::eBufferSRV:
			case descriptor_type::eTexelBufferSRV:
			{
				D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
				srv.Format					= DXGI_FORMAT_R32_TYPELESS;
				srv.ViewDimension			= D3D12_SRV_DIMENSION_BUFFER;
				srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
				srv.Buffer.FirstElement		= write.offset / 4;
				srv.Buffer.NumElements		= static_cast<UINT>(range / 4);
				srv.Buffer.Flags			= D3D12_BUFFER_SRV_FLAG_RAW;
				device->device->CreateShaderResourceView(buffer->resource.Get(), &srv, cpu);
				break;
			}
			default:
			{
				D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
				uav.Format				= DXGI_FORMAT_R32_TYPELESS;
				uav.ViewDimension		= D3D12_UAV_DIMENSION_BUFFER;
				uav.Buffer.FirstElement = write.offset / 4;
				uav.Buffer.NumElements	= static_cast<UINT>(range / 4);
				uav.Buffer.Flags		= D3D12_BUFFER_UAV_FLAG_RAW;
				device->device->CreateUnorderedAccessView(buffer->resource.Get(), nullptr, &uav, cpu);
				break;
			}
			}

			device->device->CopyDescriptorsSimple(
				1, cpu_handle_at(arena->resourceHeap.Get(), arena->resourceIncrement, index), cpu, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		}

		return succeed(error);
	}

	bool d3d12_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.updateDescriptorsTexture");

		auto * device = static_cast<d3d12_device *>(impl);
		for (const descriptor_write_texture & write : writes)
		{
			descriptor_set_slot * set = resolve_descriptor_set(device, write.set);
			texture_view_slot * view  = resolve_texture_view(device, write.view);
			if (set == nullptr || view == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsTexture with an invalid handle");
			}

			texture_slot * texture = resolve_texture(device, view->texture);
			if (texture == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsTexture references a destroyed texture");
			}

			const std::uint32_t inClass = binding_offset_in_class(set->bindings, write.binding, false);
			if (inClass == InvalidIndex)
			{
				return fail(error, error_code::eInvalidArgument, "updateDescriptorsTexture binding is not in the set");
			}

			d3d12_descriptor_arena * arena		  = set->arena;
			const std::uint32_t index			  = set->resourceBase + inClass + write.arrayIndex;
			const D3D12_CPU_DESCRIPTOR_HANDLE cpu = cpu_handle_at(arena->resourceStaging.Get(), arena->resourceIncrement, index);

			if (write.type == descriptor_type::eTextureUAV)
			{
				D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
				uav.Format		  = view->format;
				uav.ViewDimension = map_uav_dimension(view->type);
				switch (uav.ViewDimension)
				{
				case D3D12_UAV_DIMENSION_TEXTURE1D: uav.Texture1D.MipSlice = view->range.baseMip; break;
				case D3D12_UAV_DIMENSION_TEXTURE1DARRAY:
					uav.Texture1DArray.MipSlice		   = view->range.baseMip;
					uav.Texture1DArray.FirstArraySlice = view->range.baseLayer;
					uav.Texture1DArray.ArraySize	   = view->range.layerCount;
					break;
				case D3D12_UAV_DIMENSION_TEXTURE3D:
					uav.Texture3D.MipSlice	  = view->range.baseMip;
					uav.Texture3D.FirstWSlice = view->range.baseLayer;
					uav.Texture3D.WSize		  = view->range.layerCount;
					break;
				case D3D12_UAV_DIMENSION_TEXTURE2DARRAY:
					uav.Texture2DArray.MipSlice		   = view->range.baseMip;
					uav.Texture2DArray.FirstArraySlice = view->range.baseLayer;
					uav.Texture2DArray.ArraySize	   = view->range.layerCount;
					break;
				default: uav.Texture2D.MipSlice = view->range.baseMip; break;
				}

				device->device->CreateUnorderedAccessView(texture->resource.Get(), nullptr, &uav, cpu);
			}
			else
			{
				D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
				srv.Format					= is_depth_dxgi_format(view->format) ? depth_srv_format(view->format) : view->format;
				srv.ViewDimension			= map_srv_dimension(view->type);
				srv.Shader4ComponentMapping = view->shaderComponentMapping;
				switch (srv.ViewDimension)
				{
				case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
					srv.Texture1DArray.MostDetailedMip = view->range.baseMip;
					srv.Texture1DArray.MipLevels	   = view->range.mipCount;
					srv.Texture1DArray.FirstArraySlice = view->range.baseLayer;
					srv.Texture1DArray.ArraySize	   = view->range.layerCount;
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
					srv.Texture2DArray.MostDetailedMip = view->range.baseMip;
					srv.Texture2DArray.MipLevels	   = view->range.mipCount;
					srv.Texture2DArray.FirstArraySlice = view->range.baseLayer;
					srv.Texture2DArray.ArraySize	   = view->range.layerCount;
					srv.Texture2DArray.PlaneSlice	   = view->planeSlice;
					break;
				case D3D12_SRV_DIMENSION_TEXTURECUBEARRAY:
					srv.TextureCubeArray.MostDetailedMip  = view->range.baseMip;
					srv.TextureCubeArray.MipLevels		  = view->range.mipCount;
					srv.TextureCubeArray.First2DArrayFace = view->range.baseLayer;
					srv.TextureCubeArray.NumCubes		  = view->range.layerCount / 6;
					break;
				case D3D12_SRV_DIMENSION_TEXTURE3D:
					srv.Texture3D.MostDetailedMip = view->range.baseMip;
					srv.Texture3D.MipLevels		  = view->range.mipCount;
					break;
				case D3D12_SRV_DIMENSION_TEXTURECUBE:
					srv.TextureCube.MostDetailedMip = view->range.baseMip;
					srv.TextureCube.MipLevels		= view->range.mipCount;
					break;
				case D3D12_SRV_DIMENSION_TEXTURE1D:
					srv.Texture1D.MostDetailedMip = view->range.baseMip;
					srv.Texture1D.MipLevels		  = view->range.mipCount;
					break;
				default:
					srv.Texture2D.MostDetailedMip = view->range.baseMip;
					srv.Texture2D.MipLevels		  = view->range.mipCount;
					srv.Texture2D.PlaneSlice	  = view->planeSlice;
					break;
				}

				device->device->CreateShaderResourceView(texture->resource.Get(), &srv, cpu);
			}

			device->device->CopyDescriptorsSimple(
				1, cpu_handle_at(arena->resourceHeap.Get(), arena->resourceIncrement, index), cpu, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

			if (write.type == descriptor_type::eCombinedImageSampler)
			{
				sampler_slot * sampler = resolve_sampler(device, write.sampler);
				if (sampler == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "a combined image sampler write needs a valid sampler alongside its view");
				}

				const std::uint32_t samplerInClass = binding_offset_in_class(set->bindings, write.binding, true);
				if (samplerInClass == InvalidIndex)
				{
					return fail(error, error_code::eInvalidArgument, "updateDescriptorsTexture binding is not in the set's sampler class");
				}

				const std::uint32_t samplerIndex			 = set->samplerBase + samplerInClass + write.arrayIndex;
				const D3D12_CPU_DESCRIPTOR_HANDLE samplerCpu = cpu_handle_at(arena->samplerStaging.Get(), arena->samplerIncrement, samplerIndex);
				device->device->CreateSampler(&sampler->desc, samplerCpu);
				device->device->CopyDescriptorsSimple(
					1, cpu_handle_at(arena->samplerHeap.Get(), arena->samplerIncrement, samplerIndex), samplerCpu, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
			}
		}

		return succeed(error);
	}

	bool d3d12_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.updateDescriptorsSampler");

		auto * device = static_cast<d3d12_device *>(impl);
		for (const descriptor_write_sampler & write : writes)
		{
			descriptor_set_slot * set = resolve_descriptor_set(device, write.set);
			sampler_slot * sampler	  = resolve_sampler(device, write.sampler);
			if (set == nullptr || sampler == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "updateDescriptorsSampler with an invalid handle");
			}

			const std::uint32_t inClass = binding_offset_in_class(set->bindings, write.binding, true);
			if (inClass == InvalidIndex)
			{
				return fail(error, error_code::eInvalidArgument, "updateDescriptorsSampler binding is not in the set");
			}

			d3d12_descriptor_arena * arena		  = set->arena;
			const std::uint32_t index			  = set->samplerBase + inClass + write.arrayIndex;
			const D3D12_CPU_DESCRIPTOR_HANDLE cpu = cpu_handle_at(arena->samplerStaging.Get(), arena->samplerIncrement, index);
			device->device->CreateSampler(&sampler->desc, cpu);
			device->device->CopyDescriptorsSimple(
				1, cpu_handle_at(arena->samplerHeap.Get(), arena->samplerIncrement, index), cpu, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
		}

		return succeed(error);
	}

	bool d3d12_cmd_bind_descriptor_set(void * impl, pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.bindDescriptorSet");

		auto * list						  = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device			  = list->owner;
		descriptor_set_slot * setSlot	  = resolve_descriptor_set(device, set);
		pipeline_layout_slot * layoutSlot = resolve_pipeline_layout(device, layout);
		if (setSlot == nullptr || layoutSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "bindDescriptorSet with an invalid handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (setIndex >= layoutSlot->setParams.size())
		{
			return fail(error, error_code::eInvalidArgument, "bindDescriptorSet set index is outside the pipeline layout");
		}

		if (!dynamicOffsets.empty())
		{
			return fail(error, error_code::eUnsupportedFeature, "dynamic descriptor offsets are not supported by the D3D12 backend");
		}

		d3d12_descriptor_arena * arena = setSlot->arena;
		if (list->boundResourceHeap != arena->resourceHeap.Get() || list->boundSamplerHeap != arena->samplerHeap.Get())
		{
			const azo::array heaps{ arena->resourceHeap.Get(), arena->samplerHeap.Get() };
			list->list->SetDescriptorHeaps(static_cast<UINT>(heaps.size()), heaps.data());
			list->boundResourceHeap = arena->resourceHeap.Get();
			list->boundSamplerHeap	= arena->samplerHeap.Get();
		}

		if (setIndex >= list->pendingSets.size())
		{
			return fail(error, error_code::eUnsupportedFeature, "bindDescriptorSet set index exceeds the D3D12 backend's bound-set limit");
		}

		const pipeline_layout_slot::set_params & params		 = layoutSlot->setParams[setIndex];
		d3d12_command_list::pending_descriptor_set & pending = list->pendingSets[setIndex];
		pending												 = d3d12_command_list::pending_descriptor_set{};
		pending.valid										 = true;
		if (params.resourceParam != InvalidIndex && setSlot->resourceCount > 0)
		{
			pending.resourceHandle = gpu_handle_at(arena->resourceHeap.Get(), arena->resourceIncrement, setSlot->resourceBase);
			pending.resourceParam  = params.resourceParam;
			pending.hasResource	   = true;
		}

		if (params.samplerParam != InvalidIndex && setSlot->samplerCount > 0)
		{
			pending.samplerHandle = gpu_handle_at(arena->samplerHeap.Get(), arena->samplerIncrement, setSlot->samplerBase);
			pending.samplerParam  = params.samplerParam;
			pending.hasSampler	  = true;
		}

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

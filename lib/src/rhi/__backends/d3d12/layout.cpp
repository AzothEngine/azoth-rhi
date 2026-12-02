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
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	[[nodiscard]] D3D12_DESCRIPTOR_RANGE_TYPE map_range_type(descriptor_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case descriptor_type::eSampler:				  return D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
		case descriptor_type::eCombinedImageSampler:  return D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		case descriptor_type::eUniformBuffer:
		case descriptor_type::eDynamicUniformBuffer:  return D3D12_DESCRIPTOR_RANGE_TYPE_CBV;
		case descriptor_type::eTextureSRV:
		case descriptor_type::eBufferSRV:
		case descriptor_type::eTexelBufferSRV:
		case descriptor_type::eAccelerationStructure: return D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		case descriptor_type::eTextureUAV:
		case descriptor_type::eBufferUAV:
		case descriptor_type::eStorageBuffer:
		case descriptor_type::eDynamicStorageBuffer:
		case descriptor_type::eTexelBufferUAV:		  return D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		}

		return D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	}

	[[nodiscard]] bool uses_sampler_heap(descriptor_type type) AZO_NOEXCEPT
	{
		return type == descriptor_type::eSampler || type == descriptor_type::eCombinedImageSampler;
	}

	[[nodiscard]] bool uses_resource_heap(descriptor_type type) AZO_NOEXCEPT
	{
		return type != descriptor_type::eSampler;
	}

	[[nodiscard]] bool is_sampler_descriptor(descriptor_type type) AZO_NOEXCEPT
	{
		return type == descriptor_type::eSampler;
	}

	[[nodiscard]] D3D12_SHADER_VISIBILITY map_shader_visibility(flags<shader_stage> stages) AZO_NOEXCEPT
	{
		if (stages == flags<shader_stage>(shader_stage::eVertex))
		{
			return D3D12_SHADER_VISIBILITY_VERTEX;
		}

		if (stages == flags<shader_stage>(shader_stage::eFragment))
		{
			return D3D12_SHADER_VISIBILITY_PIXEL;
		}

		if (stages == flags<shader_stage>(shader_stage::eGeometry))
		{
			return D3D12_SHADER_VISIBILITY_GEOMETRY;
		}

		if (stages == flags<shader_stage>(shader_stage::eTessellationControl))
		{
			return D3D12_SHADER_VISIBILITY_HULL;
		}

		if (stages == flags<shader_stage>(shader_stage::eTessellationEvaluation))
		{
			return D3D12_SHADER_VISIBILITY_DOMAIN;
		}

		return D3D12_SHADER_VISIBILITY_ALL;
	}

	descriptor_set_layout_handle d3d12_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createDescriptorSetLayout");

		auto * device = static_cast<d3d12_device *>(impl);

		for (const descriptor_binding & binding : desc.bindings)
		{
			if (!binding.immutableSamplers.empty())
			{
				return fail_value<descriptor_set_layout_handle>(error,
					error_code::eUnsupportedFeature,
					"Direct3D 12 does not bake samplers into a descriptor set layout here, so write the sampler into the set instead");
			}
		}

		descriptor_set_layout_slot slot;
		slot.bindings.assign(desc.bindings.begin(), desc.bindings.end());
		for (const descriptor_binding & binding : slot.bindings)
		{
			if (uses_resource_heap(binding.type))
			{
				slot.cbvSrvUavCount += binding.count;
			}

			if (uses_sampler_heap(binding.type))
			{
				slot.samplerCount += binding.count;
			}
		}

		return return_value(device->descriptorSetLayoutSlots.store(std::move(slot)), error);
	}

	[[nodiscard]] descriptor_set_layout_slot * resolve_descriptor_set_layout(d3d12_device * device, descriptor_set_layout_handle handle) AZO_NOEXCEPT
	{
		return device->descriptorSetLayoutSlots.resolve(handle, HandleAlreadyChecked);
	}

	pipeline_layout_handle d3d12_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createPipelineLayout");

		auto * device = static_cast<d3d12_device *>(impl);

		azo::vector<descriptor_set_layout_slot *> setLayouts;
		setLayouts.reserve(desc.sets.size());
		std::size_t totalResourceRanges = 0;
		std::size_t totalSamplerRanges	= 0;
		for (const descriptor_set_layout_handle setHandle : desc.sets)
		{
			descriptor_set_layout_slot * setLayout = resolve_descriptor_set_layout(device, setHandle);
			if (setLayout == nullptr)
			{
				return fail_value<pipeline_layout_handle>(error, error_code::eInvalidHandle, "pipeline layout references an invalid descriptor set layout");
			}

			for (const descriptor_binding & binding : setLayout->bindings)
			{
				totalResourceRanges += uses_resource_heap(binding.type) ? 1 : 0;
				totalSamplerRanges += uses_sampler_heap(binding.type) ? 1 : 0;
			}

			setLayouts.push_back(setLayout);
		}

		azo::vector<D3D12_DESCRIPTOR_RANGE1> resourceRanges;
		azo::vector<D3D12_DESCRIPTOR_RANGE1> samplerRanges;
		resourceRanges.reserve(totalResourceRanges);
		samplerRanges.reserve(totalSamplerRanges);

		azo::vector<D3D12_ROOT_PARAMETER1> params;
		pipeline_layout_slot slot;
		slot.setParams.resize(setLayouts.size());

		azo::vector<descriptor_set_layout_desc> abiSets;
		abiSets.reserve(setLayouts.size());
		for (const descriptor_set_layout_slot * setLayout : setLayouts)
		{
			abiSets.push_back(descriptor_set_layout_desc{ .bindings = setLayout->bindings });
		}

		const shader_abi_layout abiLayout
		{
			.sets		   = abiSets,
			.pushConstants = desc.pushConstants,
		};

		slot.sets.assign(desc.sets.begin(), desc.sets.end());

		for (std::size_t i = 0; i < setLayouts.size(); ++i)
		{
			const std::size_t resourceStart = resourceRanges.size();
			const std::size_t samplerStart	= samplerRanges.size();
			std::size_t resourceCount		= 0;
			std::size_t samplerCount		= 0;
			for (const descriptor_binding & binding : setLayouts[i]->bindings)
			{
				const D3D12_DESCRIPTOR_RANGE_TYPE rangeType = map_range_type(binding.type);
				const native_binding abiSlot =
					native_binding_for(d3d12_api::Id, device->caps.bindingTier, abiLayout, static_cast<std::uint32_t>(i), binding.binding);

				D3D12_DESCRIPTOR_RANGE1 range{};
				range.RangeType							= rangeType;
				range.NumDescriptors					= binding.count;
				range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
				range.BaseShaderRegister				= abiSlot.resource.index;
				range.RegisterSpace						= abiSlot.resource.space;

				if (uses_resource_heap(binding.type))
				{
					range.Flags = D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE;
					resourceRanges.push_back(range);
					++resourceCount;
				}

				if (uses_sampler_heap(binding.type))
				{
					D3D12_DESCRIPTOR_RANGE1 samplerRange = range;
					samplerRange.RangeType				 = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
					samplerRange.Flags					 = D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE;
					if (abiSlot.hasSampler)
					{
						samplerRange.BaseShaderRegister = abiSlot.sampler.index;
						samplerRange.RegisterSpace		= abiSlot.sampler.space;
					}

					samplerRanges.push_back(samplerRange);
					++samplerCount;
				}
			}

			if (resourceCount > 0)
			{
				D3D12_ROOT_PARAMETER1 param{};
				param.ParameterType						  = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
				param.ShaderVisibility					  = D3D12_SHADER_VISIBILITY_ALL;
				param.DescriptorTable.NumDescriptorRanges = static_cast<UINT>(resourceCount);
				param.DescriptorTable.pDescriptorRanges	  = resourceRanges.data() + resourceStart;
				slot.setParams[i].resourceParam			  = static_cast<std::uint32_t>(params.size());
				params.push_back(param);
			}

			if (samplerCount > 0)
			{
				D3D12_ROOT_PARAMETER1 param{};
				param.ParameterType						  = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
				param.ShaderVisibility					  = D3D12_SHADER_VISIBILITY_ALL;
				param.DescriptorTable.NumDescriptorRanges = static_cast<UINT>(samplerCount);
				param.DescriptorTable.pDescriptorRanges	  = samplerRanges.data() + samplerStart;
				slot.setParams[i].samplerParam			  = static_cast<std::uint32_t>(params.size());
				params.push_back(param);
			}
		}

		for (std::size_t i = 0; i < desc.pushConstants.size(); ++i)
		{
			D3D12_ROOT_PARAMETER1 param{};
			param.ParameterType			   = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
			param.ShaderVisibility		   = map_shader_visibility(desc.pushConstants[i].stages);
			param.Constants.ShaderRegister = static_cast<UINT>(i);
			param.Constants.RegisterSpace  = PushConstantRegisterSpace;
			param.Constants.Num32BitValues = (desc.pushConstants[i].size + 3u) / 4u;
			slot.pushConstantParams.push_back(pipeline_layout_slot::push_constant_param{
				.rootParam = static_cast<std::uint32_t>(params.size()),
				.offset	   = desc.pushConstants[i].offset,
				.size	   = desc.pushConstants[i].size,
			});

			params.push_back(param);
		}

		D3D12_VERSIONED_ROOT_SIGNATURE_DESC versioned{};
		versioned.Version				 = D3D_ROOT_SIGNATURE_VERSION_1_1;
		versioned.Desc_1_1.NumParameters = static_cast<UINT>(params.size());
		versioned.Desc_1_1.pParameters	 = params.empty() ? nullptr : params.data();
		versioned.Desc_1_1.Flags		 = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

		ComPtr<ID3DBlob> blob;
		ComPtr<ID3DBlob> serializeError;
		const HRESULT serialized = D3D12SerializeVersionedRootSignature(&versioned, blob.GetAddressOf(), serializeError.GetAddressOf());
		if (FAILED(serialized))
		{
			return fail_value_native<pipeline_layout_handle>(error, serialized, "root signature serialization failed");
		}

		const HRESULT created =
			device->device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(slot.rootSignature.GetAddressOf()));
		if (FAILED(created))
		{
			return fail_value_native<pipeline_layout_handle>(error, created, "ID3D12Device::CreateRootSignature failed");
		}

		return return_value(device->pipelineLayoutSlots.store(std::move(slot)), error);
	}

	bool d3d12_destroy_descriptor_set_layout(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		const descriptor_set_layout_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};
		descriptor_set_layout_slot * slot = device->descriptorSetLayoutSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid descriptor set layout handle");
		}

		slot->bindings.clear();
		AZO_DISCARD(device->descriptorSetLayoutSlots.retire(slotHandle, true));

		return succeed(error);
	}

	bool d3d12_destroy_pipeline_layout(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyPipelineLayout");
		const pipeline_layout_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};
		pipeline_layout_slot * slot = device->pipelineLayoutSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid pipeline layout handle");
		}

		slot->rootSignature.Reset();
		slot->setParams.clear();
		slot->pushConstantParams.clear();
		AZO_DISCARD(device->pipelineLayoutSlots.retire(slotHandle, true));

		return succeed(error);
	}

	bool d3d12_destroy_graphics_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_compute_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_pipeline_cache(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_query_pool(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_descriptor_set(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_timeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_binary_semaphore(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;

	[[nodiscard]] bool destroy_by_type(d3d12_device * device, resource_type type, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyByType");
		switch (type)
		{
		case resource_type::eBuffer:			  return d3d12_destroy_buffer(device, handle, error);
		case resource_type::eTexture:			  return d3d12_destroy_texture(device, handle, error);
		case resource_type::eTextureView:		  return d3d12_destroy_texture_view(device, handle, error);
		case resource_type::eSampler:			  return d3d12_destroy_sampler(device, handle, error);
		case resource_type::eHeap:				  return d3d12_destroy_heap(device, handle, error);
		case resource_type::eDescriptorSetLayout: return d3d12_destroy_descriptor_set_layout(device, handle, error);
		case resource_type::eDescriptorSet:		  return d3d12_destroy_descriptor_set(device, handle, error);
		case resource_type::ePipelineLayout:	  return d3d12_destroy_pipeline_layout(device, handle, error);
		case resource_type::eGraphicsPipeline:	  return d3d12_destroy_graphics_pipeline(device, handle, error);
		case resource_type::eComputePipeline:	  return d3d12_destroy_compute_pipeline(device, handle, error);
		case resource_type::ePipelineCache:		  return d3d12_destroy_pipeline_cache(device, handle, error);
		case resource_type::eQueryPool:			  return d3d12_destroy_query_pool(device, handle, error);
		case resource_type::eTimeline:			  return d3d12_destroy_timeline(device, handle, error);
		case resource_type::eBinarySemaphore:	  return d3d12_destroy_binary_semaphore(device, handle, error);
		default: return fail(error, error_code::eUnsupportedFeature, "D3D12 RHI backend: destroy not implemented for this resource type yet");
		}
	}

	bool d3d12_destroy(void * impl, resource_type type, raw_handle handle, [[maybe_unused]] const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroy");

		auto * device = static_cast<d3d12_device *>(impl);
		if (!destroy_by_type(device, type, handle, error))
		{
			return false;
		}

		[[maybe_unused]] const std::uint64_t pending = device->pendingRetire.fetch_add(1, std::memory_order_relaxed) + 1;
		AZO_RHI_PROFILE_PLOT("rhi.d3d12.pendingRetire", static_cast<std::int64_t>(pending));

		return true;
	}

} // namespace azo::rhi::d3d12

#endif

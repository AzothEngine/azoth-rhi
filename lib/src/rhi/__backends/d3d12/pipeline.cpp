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
	#include "azoth/rhi/backend/support/__detail/blend_state.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <format>
	#include <limits>

namespace azo::rhi::d3d12
{
	[[nodiscard]] D3D12_PRIMITIVE_TOPOLOGY_TYPE map_primitive_topology_type(primitive_topology topology) AZO_NOEXCEPT
	{
		switch (topology)
		{
		case primitive_topology::ePointList:	 return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
		case primitive_topology::eLineList:
		case primitive_topology::eLineStrip:	 return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
		case primitive_topology::eTriangleList:
		case primitive_topology::eTriangleStrip: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		case primitive_topology::ePatchList:	 return D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH;
		}

		return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	}

	[[nodiscard]] D3D_PRIMITIVE_TOPOLOGY map_primitive_topology(primitive_topology topology) AZO_NOEXCEPT
	{
		switch (topology)
		{
		case primitive_topology::ePointList:	 return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
		case primitive_topology::eLineList:		 return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
		case primitive_topology::eLineStrip:	 return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
		case primitive_topology::eTriangleList:	 return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		case primitive_topology::eTriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
		}

		return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	}

	[[nodiscard]] D3D12_FILL_MODE map_fill_mode(fill_mode mode) AZO_NOEXCEPT
	{
		return mode == fill_mode::eWireframe ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
	}

	[[nodiscard]] D3D12_CULL_MODE map_cull_mode(cull_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case cull_mode::eFront: return D3D12_CULL_MODE_FRONT;
		case cull_mode::eBack:	return D3D12_CULL_MODE_BACK;
		case cull_mode::eNone:	return D3D12_CULL_MODE_NONE;
		}

		return D3D12_CULL_MODE_NONE;
	}

	[[nodiscard]] D3D12_STENCIL_OP map_stencil_op(stencil_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case stencil_op::eKeep:			  return D3D12_STENCIL_OP_KEEP;
		case stencil_op::eZero:			  return D3D12_STENCIL_OP_ZERO;
		case stencil_op::eReplace:		  return D3D12_STENCIL_OP_REPLACE;
		case stencil_op::eIncrementClamp: return D3D12_STENCIL_OP_INCR_SAT;
		case stencil_op::eDecrementClamp: return D3D12_STENCIL_OP_DECR_SAT;
		case stencil_op::eInvert:		  return D3D12_STENCIL_OP_INVERT;
		case stencil_op::eIncrementWrap:  return D3D12_STENCIL_OP_INCR;
		case stencil_op::eDecrementWrap:  return D3D12_STENCIL_OP_DECR;
		}

		return D3D12_STENCIL_OP_KEEP;
	}

	[[nodiscard]] D3D12_DEPTH_STENCILOP_DESC map_stencil_face(const stencil_face_desc & face) AZO_NOEXCEPT
	{
		D3D12_DEPTH_STENCILOP_DESC out{};
		out.StencilFailOp	   = map_stencil_op(face.failOp);
		out.StencilDepthFailOp = map_stencil_op(face.depthFailOp);
		out.StencilPassOp	   = map_stencil_op(face.passOp);
		out.StencilFunc		   = map_compare_op(face.compareOp);

		return out;
	}

	[[nodiscard]] D3D12_BLEND map_blend_factor(blend_factor factor) AZO_NOEXCEPT
	{
		switch (factor)
		{
		case blend_factor::eZero:				   return D3D12_BLEND_ZERO;
		case blend_factor::eOne:				   return D3D12_BLEND_ONE;
		case blend_factor::eSrcColor:			   return D3D12_BLEND_SRC_COLOR;
		case blend_factor::eOneMinusSrcColor:	   return D3D12_BLEND_INV_SRC_COLOR;
		case blend_factor::eDstColor:			   return D3D12_BLEND_DEST_COLOR;
		case blend_factor::eOneMinusDstColor:	   return D3D12_BLEND_INV_DEST_COLOR;
		case blend_factor::eSrcAlpha:			   return D3D12_BLEND_SRC_ALPHA;
		case blend_factor::eOneMinusSrcAlpha:	   return D3D12_BLEND_INV_SRC_ALPHA;
		case blend_factor::eDstAlpha:			   return D3D12_BLEND_DEST_ALPHA;
		case blend_factor::eOneMinusDstAlpha:	   return D3D12_BLEND_INV_DEST_ALPHA;
		case blend_factor::eConstantColor:		   return D3D12_BLEND_BLEND_FACTOR;
		case blend_factor::eOneMinusConstantColor: return D3D12_BLEND_INV_BLEND_FACTOR;
		case blend_factor::eConstantAlpha:		   return D3D12_BLEND_BLEND_FACTOR;
		case blend_factor::eOneMinusConstantAlpha: return D3D12_BLEND_INV_BLEND_FACTOR;
		}

		return D3D12_BLEND_ZERO;
	}

	[[nodiscard]] D3D12_BLEND to_alpha_blend_factor(D3D12_BLEND factor) AZO_NOEXCEPT
	{
		switch (factor)
		{
		case D3D12_BLEND_SRC_COLOR:		 return D3D12_BLEND_SRC_ALPHA;
		case D3D12_BLEND_INV_SRC_COLOR:	 return D3D12_BLEND_INV_SRC_ALPHA;
		case D3D12_BLEND_DEST_COLOR:	 return D3D12_BLEND_DEST_ALPHA;
		case D3D12_BLEND_INV_DEST_COLOR: return D3D12_BLEND_INV_DEST_ALPHA;
		case D3D12_BLEND_SRC1_COLOR:	 return D3D12_BLEND_SRC1_ALPHA;
		case D3D12_BLEND_INV_SRC1_COLOR: return D3D12_BLEND_INV_SRC1_ALPHA;
		default:						 return factor;
		}
	}

	[[nodiscard]] D3D12_BLEND_OP map_blend_op(blend_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case blend_op::eAdd:			 return D3D12_BLEND_OP_ADD;
		case blend_op::eSubtract:		 return D3D12_BLEND_OP_SUBTRACT;
		case blend_op::eReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
		case blend_op::eMin:			 return D3D12_BLEND_OP_MIN;
		case blend_op::eMax:			 return D3D12_BLEND_OP_MAX;
		}

		return D3D12_BLEND_OP_ADD;
	}

	[[nodiscard]] UINT8 map_color_write_mask(flags<color_write> mask) AZO_NOEXCEPT
	{
		UINT8 out = 0;
		if (mask.contains(color_write::eR))
		{
			out |= D3D12_COLOR_WRITE_ENABLE_RED;
		}

		if (mask.contains(color_write::eG))
		{
			out |= D3D12_COLOR_WRITE_ENABLE_GREEN;
		}

		if (mask.contains(color_write::eB))
		{
			out |= D3D12_COLOR_WRITE_ENABLE_BLUE;
		}

		if (mask.contains(color_write::eA))
		{
			out |= D3D12_COLOR_WRITE_ENABLE_ALPHA;
		}

		return out;
	}

	[[nodiscard]] pipeline_layout_slot * resolve_pipeline_layout(d3d12_device * device, pipeline_layout_handle handle) AZO_NOEXCEPT
	{
		return device->pipelineLayoutSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] graphics_pipeline_slot * resolve_graphics_pipeline(d3d12_device * device, graphics_pipeline_handle handle) AZO_NOEXCEPT
	{
		return device->graphicsPipelineSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] compute_pipeline_slot * resolve_compute_pipeline(d3d12_device * device, compute_pipeline_handle handle) AZO_NOEXCEPT
	{
		return device->computePipelineSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] ID3D12PipelineLibrary * resolve_pipeline_library(d3d12_device * device, pipeline_cache_handle handle) AZO_NOEXCEPT
	{
		const pipeline_cache_slot * const slot = device->pipelineCacheSlots.resolve(handle, true);

		return slot != nullptr ? slot->library.Get() : nullptr;
	}

	void build_input_elements(const vertex_input_desc & vertexInput, const char * semanticName, azo::vector<D3D12_INPUT_ELEMENT_DESC> & out)
	{
		out.reserve(vertexInput.attributes.size());
		for (const vertex_attribute_desc & attr : vertexInput.attributes)
		{
			bool perInstance = false;
			for (const vertex_binding_desc & binding : vertexInput.bindings)
			{
				if (binding.binding == attr.binding)
				{
					perInstance = binding.perInstance;
					break;
				}
			}

			D3D12_INPUT_ELEMENT_DESC element{};
			element.SemanticName		 = semanticName;
			element.SemanticIndex		 = attr.location;
			element.Format				 = map_format(attr.format);
			element.InputSlot			 = attr.binding;
			element.AlignedByteOffset	 = attr.offset;
			element.InputSlotClass		 = perInstance ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
			element.InstanceDataStepRate = perInstance ? 1u : 0u;
			out.push_back(element);
		}
	}

	[[nodiscard]] bool shader_bytes_usable(const shader_binary & shader, rhi::error * error) AZO_NOEXCEPT
	{
		if (shader.format != shader_binary_format::eDxil)
		{
			return fail(error, error_code::eUnsupportedFormat, "the Direct3D 12 backend takes DXIL shader binaries");
		}

		if (shader.isSource)
		{
			return fail(error, error_code::eUnsupportedFormat, "the Direct3D 12 backend has no shader compiler, so it takes compiled DXIL only");
		}

		if (shader.data == nullptr || shader.size == 0)
		{
			return fail(error, error_code::eInvalidArgument, "shader binary has no bytes");
		}

		return true;
	}

	[[nodiscard]] bool binding_maps_agree(
		d3d12_device * device, const pipeline_layout_slot & layout, const std::span<const shader_binary> shaders, rhi::error * error) AZO_NOEXCEPT
	{
		const bool anyMapped = std::ranges::any_of(shaders,
			[](const shader_binary & shader) AZO_NOEXCEPT
			{
				return shader.bindingMap != nullptr;
			});

		if (!anyMapped)
		{
			return true;
		}

		azo::vector<descriptor_set_layout_desc> abiSets;
		abiSets.reserve(layout.sets.size());
		for (const descriptor_set_layout_handle setHandle : layout.sets)
		{
			const descriptor_set_layout_slot * const setLayout = resolve_descriptor_set_layout(device, setHandle);
			if (setLayout == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "a descriptor set layout this pipeline layout was built from has been destroyed");
			}

			abiSets.push_back(descriptor_set_layout_desc{ .bindings = setLayout->bindings });
		}

		const shader_abi_layout abiLayout{ .sets = abiSets };

		for (const shader_binary & shader : shaders)
		{
			if (shader.bindingMap == nullptr)
			{
				continue;
			}

			const shader_binding_disagreement bad = check_shader_binding_map(d3d12_api::Id, device->caps.bindingTier, abiLayout, *shader.bindingMap);
			if (!bad.found)
			{
				continue;
			}

			if (bad.wrongAbiVersion)
			{
				return fail(
					error, error_code::eUnsupportedFormat, "a shader binary was built against a revision of the binding ABI this build does not implement");
			}

			if (bad.unknownToLayout)
			{
				return fail(error, error_code::eInvalidArgument, "a shader binary claims a binding the pipeline layout does not declare");
			}

			return fail(error, error_code::eInvalidArgument, "a shader binary put a binding at a different register than this pipeline layout binds it at");
		}

		return true;
	}

	graphics_pipeline_handle d3d12_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createGraphicsPipeline");
		if (desc.vertexInput == nullptr)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFeature, "graphics pipeline without vertex input needs a mesh or task stage, which this backend does not have");
		}

		const vertex_input_desc & vertexInput = *desc.vertexInput;
		if (vertexInput.topology == primitive_topology::ePatchList && vertexInput.patchControlPoints == 0)
		{
			return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "a patch list needs a non-zero patchControlPoints");
		}

		auto * device = static_cast<d3d12_device *>(impl);
		if (desc.raster.conservativeRasterEnable && device->caps.conservativeRasterTier == conservative_raster_tier::eNone)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFeature, "conservative rasterization was requested on a device that reports none");
		}

		if (desc.renderTarget.colorFormatCount > desc.renderTarget.colorFormats.size() || desc.blend.attachmentCount > desc.blend.attachments.size())
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eInvalidArgument, "graphics pipeline names more color attachments than a render target can hold");
		}

		pipeline_layout_slot * layout = resolve_pipeline_layout(device, desc.layout);
		if (layout == nullptr)
		{
			return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidHandle, "graphics pipeline references an invalid pipeline layout");
		}

		if (!binding_maps_agree(device, *layout, desc.shaders, error))
		{
			return {};
		}

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = layout->rootSignature.Get();

		const char * vertexSemanticName = VertexSemanticName;

		for (const shader_binary & shader : desc.shaders)
		{
			if (!shader_bytes_usable(shader, error))
			{
				return {};
			}

			const D3D12_SHADER_BYTECODE bytecode{ shader.data, shader.size };
			switch (shader.stage)
			{
			case shader_stage::eVertex:
				psoDesc.VS = bytecode;

				if (shader.bindingMap != nullptr && shader.bindingMap->vertexSemanticName != nullptr)
				{
					vertexSemanticName = shader.bindingMap->vertexSemanticName;
				}

				break;
			case shader_stage::eFragment:				psoDesc.PS = bytecode; break;
			case shader_stage::eGeometry:				psoDesc.GS = bytecode; break;
			case shader_stage::eTessellationControl:	psoDesc.HS = bytecode; break;
			case shader_stage::eTessellationEvaluation: psoDesc.DS = bytecode; break;
			default:									break;
			}
		}

		azo::vector<D3D12_INPUT_ELEMENT_DESC> inputElements;
		build_input_elements(vertexInput, vertexSemanticName, inputElements);
		psoDesc.InputLayout = { inputElements.data(), static_cast<UINT>(inputElements.size()) };

		psoDesc.RasterizerState.FillMode			  = map_fill_mode(desc.raster.fillMode);
		psoDesc.RasterizerState.CullMode			  = map_cull_mode(desc.raster.cullMode);
		psoDesc.RasterizerState.FrontCounterClockwise = desc.raster.frontFace == front_face::eCounterClockwise ? TRUE : FALSE;
		psoDesc.RasterizerState.DepthBias			  = desc.raster.depthBiasEnable ? static_cast<INT>(desc.raster.depthBiasConstantFactor) : 0;
		psoDesc.RasterizerState.DepthBiasClamp		  = desc.raster.depthBiasEnable ? desc.raster.depthBiasClamp : 0.0f;
		psoDesc.RasterizerState.SlopeScaledDepthBias  = desc.raster.depthBiasEnable ? desc.raster.depthBiasSlopeFactor : 0.0f;
		psoDesc.RasterizerState.DepthClipEnable		  = desc.raster.depthClampEnable ? FALSE : TRUE;
		psoDesc.RasterizerState.ForcedSampleCount	  = 0;
		psoDesc.RasterizerState.ConservativeRaster =
			desc.raster.conservativeRasterEnable ? D3D12_CONSERVATIVE_RASTERIZATION_MODE_ON : D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;

		psoDesc.DepthStencilState.DepthEnable	   = desc.depthStencil.depthTestEnable ? TRUE : FALSE;
		psoDesc.DepthStencilState.DepthWriteMask   = desc.depthStencil.depthWriteEnable ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		psoDesc.DepthStencilState.DepthFunc		   = map_compare_op(desc.depthStencil.depthCompareOp);
		psoDesc.DepthStencilState.StencilEnable	   = desc.depthStencil.stencilTestEnable ? TRUE : FALSE;
		psoDesc.DepthStencilState.StencilReadMask  = static_cast<UINT8>(desc.depthStencil.front.compareMask);
		psoDesc.DepthStencilState.StencilWriteMask = static_cast<UINT8>(desc.depthStencil.front.writeMask);
		psoDesc.DepthStencilState.FrontFace		   = map_stencil_face(desc.depthStencil.front);
		psoDesc.DepthStencilState.BackFace		   = map_stencil_face(desc.depthStencil.back);

		psoDesc.BlendState.AlphaToCoverageEnable  = desc.renderTarget.alphaToCoverageEnable ? TRUE : FALSE;
		psoDesc.BlendState.IndependentBlendEnable = TRUE;

		// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access)
		for (std::uint32_t i = 0; i < desc.renderTarget.colorFormatCount && i < 8; ++i)
		{
			const color_blend_attachment_desc a = detail_rhi::blend_attachment_for(desc.blend, i);
			D3D12_RENDER_TARGET_BLEND_DESC & rt = psoDesc.BlendState.RenderTarget[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
			rt.BlendEnable						= a.blendEnable ? TRUE : FALSE;
			rt.LogicOpEnable					= (i == 0 && desc.blend.logicOpEnable) ? TRUE : FALSE;
			rt.SrcBlend							= map_blend_factor(a.srcColorBlendFactor);
			rt.DestBlend						= map_blend_factor(a.dstColorBlendFactor);
			rt.BlendOp							= map_blend_op(a.colorBlendOp);
			rt.SrcBlendAlpha					= to_alpha_blend_factor(map_blend_factor(a.srcAlphaBlendFactor));
			rt.DestBlendAlpha					= to_alpha_blend_factor(map_blend_factor(a.dstAlphaBlendFactor));
			rt.BlendOpAlpha						= map_blend_op(a.alphaBlendOp);
			rt.LogicOp							= D3D12_LOGIC_OP_COPY;
			rt.RenderTargetWriteMask			= map_color_write_mask(a.colorWriteMask);
		}

		psoDesc.SampleMask			  = desc.renderTarget.sampleMask;
		psoDesc.PrimitiveTopologyType = map_primitive_topology_type(vertexInput.topology);
		psoDesc.IBStripCutValue =
			vertexInput.primitiveRestartEnable ? D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF : D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
		psoDesc.NumRenderTargets = desc.renderTarget.colorFormatCount;
		for (std::uint32_t i = 0; i < desc.renderTarget.colorFormatCount && i < 8; ++i)
		{
			psoDesc.RTVFormats[i] = map_format(desc.renderTarget.colorFormats[i]); // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
		}
		// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access)

		// An unmapped depth format would silently disable depth.
		const DXGI_FORMAT dsvFormat = map_format(desc.renderTarget.depthStencilFormat);
		if (desc.renderTarget.depthStencilFormat != format::eUndefined && dsvFormat == DXGI_FORMAT_UNKNOWN)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFormat, "the depth-stencil format is not supported by the D3D12 backend");
		}

		psoDesc.DSVFormat		 = dsvFormat;
		psoDesc.SampleDesc.Count = map_sample_count(desc.renderTarget.samples);

		ComPtr<ID3D12PipelineState> pipeline;
		ID3D12PipelineLibrary * library = resolve_pipeline_library(device, desc.pipelineCache);
		HRESULT hr						= S_OK;
		if (library != nullptr)
		{
			std::uint64_t h		= 0xcbf29ce484222325ULL;
			const auto mixBytes = [&h](const void * data, std::size_t size) AZO_NOEXCEPT
			{
				const auto * bytes = static_cast<const unsigned char *>(data);
				for (std::size_t i = 0; i < size; ++i)
				{
					h = (h ^ bytes[i]) * 0x100000001b3ULL;
				}
			};

			for (const shader_binary & shader : desc.shaders)
			{
				mixBytes(&shader.stage, sizeof(shader.stage));
				mixBytes(shader.data, shader.size);
			}

			for (const D3D12_INPUT_ELEMENT_DESC & element : inputElements)
			{
				for (const char * s = element.SemanticName; s != nullptr && *s != '\0'; ++s)
				{
					mixBytes(s, 1);
				}

				mixBytes(&element.SemanticIndex, sizeof(element.SemanticIndex));
				mixBytes(&element.Format, sizeof(element.Format));
				mixBytes(&element.InputSlot, sizeof(element.InputSlot));
				mixBytes(&element.AlignedByteOffset, sizeof(element.AlignedByteOffset));
				mixBytes(&element.InputSlotClass, sizeof(element.InputSlotClass));
				mixBytes(&element.InstanceDataStepRate, sizeof(element.InstanceDataStepRate));
			}

			mixBytes(&psoDesc.RasterizerState, sizeof(psoDesc.RasterizerState));
			mixBytes(&psoDesc.DepthStencilState, sizeof(psoDesc.DepthStencilState));
			mixBytes(&psoDesc.BlendState, sizeof(psoDesc.BlendState));
			mixBytes(&psoDesc.RTVFormats, sizeof(psoDesc.RTVFormats));
			mixBytes(&psoDesc.NumRenderTargets, sizeof(psoDesc.NumRenderTargets));
			mixBytes(&psoDesc.DSVFormat, sizeof(psoDesc.DSVFormat));
			mixBytes(&psoDesc.SampleDesc, sizeof(psoDesc.SampleDesc));
			mixBytes(&psoDesc.SampleMask, sizeof(psoDesc.SampleMask));
			mixBytes(&psoDesc.PrimitiveTopologyType, sizeof(psoDesc.PrimitiveTopologyType));
			mixBytes(&psoDesc.IBStripCutValue, sizeof(psoDesc.IBStripCutValue));
			mixBytes(&desc.layout, sizeof(desc.layout));
			azo::array<wchar_t, 3 + std::numeric_limits<std::uint64_t>::digits10 + 2> name{};
			std::format_to(name.begin(), L"gfx{}", h);
			if (FAILED(library->LoadGraphicsPipeline(name.data(), &psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()))))
			{
				hr = device->device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()));
				if (SUCCEEDED(hr))
				{
					library->StorePipeline(name.data(), pipeline.Get());
				}
			}
		}
		else
		{
			hr = device->device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()));
		}

		if (FAILED(hr))
		{
			return fail_value_native<graphics_pipeline_handle>(error, hr, "ID3D12Device::CreateGraphicsPipelineState failed");
		}

		const flags<dynamic_state> dynamic = desc.dynamicStates;

		azo::array<std::uint32_t, D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT> vertexStrides{};
		for (const vertex_binding_desc & binding : vertexInput.bindings)
		{
			if (binding.binding < vertexStrides.size())
			{
				// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access)
				vertexStrides[binding.binding] = binding.stride;
				// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access)
			}
		}

		return return_value(device->graphicsPipelineSlots.store(graphics_pipeline_slot{
								.pipeline			   = std::move(pipeline),
								.rootSignature		   = layout->rootSignature,
								.topology			   = map_primitive_topology(vertexInput.topology),
								.vertexStrides		   = vertexStrides,
								.bakeBlendConstants	   = !dynamic.contains(dynamic_state::eBlendConstants),
								.blendConstants		   = desc.blend.blendConstants,
								.bakeStencilReference  = !dynamic.contains(dynamic_state::eStencilReference),
								.stencilReference	   = desc.depthStencil.front.reference,
								.depthBoundsTestEnable = desc.depthStencil.depthBoundsTestEnable,
								.minDepthBounds		   = desc.depthStencil.minDepthBounds,
								.maxDepthBounds		   = desc.depthStencil.maxDepthBounds,
							}),
			error);
	}

	compute_pipeline_handle d3d12_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createComputePipeline");

		if (!desc.shader.threadgroupSize.is_stated())
		{
			return fail_value<compute_pipeline_handle>(error,
				error_code::eInvalidArgument,
				"compute pipeline needs a non-zero threadgroupSize on its shader, which no backend can recover from the binary");
		}

		auto * device				  = static_cast<d3d12_device *>(impl);
		pipeline_layout_slot * layout = resolve_pipeline_layout(device, desc.layout);
		if (layout == nullptr)
		{
			return fail_value<compute_pipeline_handle>(error, error_code::eInvalidHandle, "compute pipeline references an invalid pipeline layout");
		}

		const azo::array stages{ desc.shader };
		if (!binding_maps_agree(device, *layout, stages, error))
		{
			return {};
		}

		D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = layout->rootSignature.Get();

		if (!shader_bytes_usable(desc.shader, error))
		{
			return {};
		}

		psoDesc.CS = D3D12_SHADER_BYTECODE{ desc.shader.data, desc.shader.size };

		ComPtr<ID3D12PipelineState> pipeline;
		ID3D12PipelineLibrary * library = resolve_pipeline_library(device, desc.pipelineCache);
		HRESULT hr						= S_OK;
		if (library != nullptr)
		{
			azo::array<wchar_t, 3 + std::numeric_limits<std::uint64_t>::digits10 + 2> name{};
			std::format_to(name.begin(), L"cmp{}", reinterpret_cast<std::uintptr_t>(&desc) ^ device->computePipelineSlots.live_count());
			if (FAILED(library->LoadComputePipeline(name.data(), &psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()))))
			{
				hr = device->device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()));
				if (SUCCEEDED(hr))
				{
					library->StorePipeline(name.data(), pipeline.Get());
				}
			}
		}
		else
		{
			hr = device->device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(pipeline.GetAddressOf()));
		}

		if (FAILED(hr))
		{
			return fail_value_native<compute_pipeline_handle>(error, hr, "ID3D12Device::CreateComputePipelineState failed");
		}

		return return_value(device->computePipelineSlots.store(compute_pipeline_slot{
								.pipeline	   = std::move(pipeline),
								.rootSignature = layout->rootSignature,
							}),
			error);
	}

	pipeline_cache_handle d3d12_create_pipeline_cache(void * impl, const pipeline_cache_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createPipelineCache");

		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Device1> device1;
		if (FAILED(device->device.As(&device1)))
		{
			return fail_value<pipeline_cache_handle>(error, error_code::eUnsupportedFeature, "pipeline cache requires ID3D12Device1");
		}

		ComPtr<ID3D12PipelineLibrary> library;
		HRESULT hr = device1->CreatePipelineLibrary(desc.initialData, desc.initialSize, IID_PPV_ARGS(library.GetAddressOf()));
		if (FAILED(hr) && desc.initialData != nullptr)
		{
			hr = device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(library.GetAddressOf()));
		}

		if (FAILED(hr))
		{
			return fail_value_native<pipeline_cache_handle>(error, hr, "ID3D12Device1::CreatePipelineLibrary failed");
		}

		return return_value(device->pipelineCacheSlots.store(pipeline_cache_slot{ .library = std::move(library) }), error);
	}

	bool d3d12_get_pipeline_cache_data(void * impl, pipeline_cache_handle cache, pipeline_cache_data * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getPipelineCacheData");

		auto * device			   = static_cast<d3d12_device *>(impl);
		pipeline_cache_slot * slot = device->pipelineCacheSlots.resolve(cache, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getPipelineCacheData with an invalid or stale cache handle");
		}

		const SIZE_T size = slot->library->GetSerializedSize();
		slot->data.resize(size);
		if (size != 0)
		{
			const HRESULT hr = slot->library->Serialize(slot->data.data(), size);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12PipelineLibrary::Serialize failed");
			}
		}

		if (out != nullptr)
		{
			out->data = slot->data.data();
			out->size = slot->data.size();
		}

		return succeed(error);
	}

	bool d3d12_destroy_graphics_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyGraphicsPipeline");
		const graphics_pipeline_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		graphics_pipeline_slot * slot = device->graphicsPipelineSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid graphics pipeline handle");
		}

		slot->pipeline.Reset();
		slot->rootSignature.Reset();
		AZO_DISCARD(device->graphicsPipelineSlots.retire(slotHandle, true));

		return succeed(error);
	}

	bool d3d12_destroy_compute_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyComputePipeline");
		const compute_pipeline_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		compute_pipeline_slot * slot = device->computePipelineSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid compute pipeline handle");
		}

		slot->pipeline.Reset();
		slot->rootSignature.Reset();
		AZO_DISCARD(device->computePipelineSlots.retire(slotHandle, true));

		return succeed(error);
	}

	bool d3d12_destroy_pipeline_cache(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyPipelineCache");
		const pipeline_cache_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		pipeline_cache_slot * slot = device->pipelineCacheSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid pipeline cache handle");
		}

		slot->library.Reset();
		slot->data.clear();
		slot->data.shrink_to_fit();
		AZO_DISCARD(device->pipelineCacheSlots.retire(slotHandle, true));

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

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

#include "azoth/rhi/resources/pipeline.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/blend_state.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSArray.hpp>
#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTL4Compiler.hpp>
#include <Metal/MTL4ComputePipeline.hpp>
#include <Metal/MTL4LibraryFunctionDescriptor.hpp>
#include <Metal/MTL4PipelineState.hpp>
#include <Metal/MTL4RenderPipeline.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLComputePipeline.hpp>
#include <Metal/MTLLibrary.hpp>
#include <Metal/MTLRenderPipeline.hpp>
#include <Metal/MTLTexture.hpp>
#include <Metal/MTLVertexDescriptor.hpp>

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>

namespace azo::rhi::metal4
{
	[[nodiscard]] MTL::Texture * resolve_texture_view(metal4_device * device, texture_view_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->textureViews.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->texture.get() : nullptr;
	}

	namespace
	{
		[[nodiscard]] bool binding_maps_agree_impl(
			metal4_device * device, const pipeline_layout_handle layoutHandle, const std::span<const shader_binary> shaders, rhi::error * error) AZO_NOEXCEPT
		{
			if (std::ranges::none_of(shaders,
					[](const shader_binary & shader) AZO_NOEXCEPT
					{
						return shader.bindingMap != nullptr;
					}))
			{
				return true;
			}

			const metal4_pipeline_layout * const layout = device->pipelineLayouts.resolve(layoutHandle, HandleAlreadyChecked);
			if (layout == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "pipeline references an invalid pipeline layout");
			}

			azo::vector<descriptor_set_layout_desc> abiSets;
			abiSets.reserve(layout->sets.size());
			for (const descriptor_set_layout_handle setHandle : layout->sets)
			{
				const metal4_descriptor_set_layout * const setLayout = device->descriptorSetLayouts.resolve(setHandle, HandleAlreadyChecked);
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

				const shader_binding_disagreement bad = check_shader_binding_map(metal4_api::Id, device->caps.bindingTier, abiLayout, *shader.bindingMap);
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
					return fail(error, error_code::eInvalidArgument, "a shader binary claims a binding this backend does not bind for that pipeline layout");
				}

				return fail(
					error, error_code::eInvalidArgument, "a shader binary put a binding at a different argument-table index than this backend binds it at");
			}

			return true;
		}

		[[nodiscard]] bool function_buffers_are_bound_impl(
			metal4_device * device, const pipeline_layout_handle layoutHandle, const NS::Array * bindings, rhi::error * error) AZO_NOEXCEPT
		{
			const metal4_pipeline_layout * const layout = device->pipelineLayouts.resolve(layoutHandle, HandleAlreadyChecked);
			if (layout == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "pipeline references an invalid pipeline layout");
			}

			if (bindings == nullptr)
			{
				return true;
			}

			for (NS::UInteger entry = 0; entry < bindings->count(); ++entry)
			{
				const auto * binding = bindings->object<MTL::Binding>(entry);

				if (binding == nullptr || binding->type() != MTL::BindingTypeBuffer || !binding->isUsed())
				{
					continue;
				}

				const auto index = static_cast<std::uint32_t>(binding->index());
				if (index >= MetalVertexBufferBase)
				{
					continue;
				}

				if (index == MetalPushConstantIndex && layout->hasPushConstants)
				{
					continue;
				}

				bool bound = false;
				for (std::uint32_t set = 0; set < layout->sets.size() && !bound; ++set)
				{
					bound = metal_argument_buffer_index_for_set(set) == index;
				}

				if (!bound)
				{
					return fail(error,
						error_code::eInvalidArgument,
						"a shader wants a buffer at an index this pipeline layout never binds one to, which on a Slang shader usually means it declares no "
						"push constant and so numbers its sets one below where this ABI reserves buffer 0 for one");
				}
			}

			return true;
		}
	} // namespace

	bool binding_maps_agree(
		metal4_device * device, const pipeline_layout_handle layout, const std::span<const shader_binary> shaders, rhi::error * error) AZO_NOEXCEPT
	{
		return binding_maps_agree_impl(device, layout, shaders, error);
	}

	bool function_buffers_are_bound(metal4_device * device, const pipeline_layout_handle layout, const NS::Array * bindings, rhi::error * error) AZO_NOEXCEPT
	{
		return function_buffers_are_bound_impl(device, layout, bindings, error);
	}

	pipeline_layout_handle metal4_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createPipelineLayout");

		auto * device = static_cast<metal4_device *>(impl);
		for (const descriptor_set_layout_handle set : desc.sets)
		{
			if (!resolves(device, set))
			{
				return fail_value<pipeline_layout_handle>(error, error_code::eInvalidHandle, "pipeline layout with an invalid descriptor set layout handle");
			}
		}

		metal4_pipeline_layout slot;
		slot.sets.assign(desc.sets.begin(), desc.sets.end());
		slot.hasPushConstants = !desc.pushConstants.empty();

		const pipeline_layout_handle handle = device->pipelineLayouts.store(std::move(slot));
		if (!handle.is_valid())
		{
			return fail_value<pipeline_layout_handle>(error, error_code::eOutOfHostMemory, "Metal pipeline layout handle tracking failed");
		}

		return return_value(handle, error);
	}

	namespace
	{
		[[nodiscard]] NS::SharedPtr<MTL4::LibraryFunctionDescriptor> function_descriptor_for(
			metal4_device * device, const shader_binary & shader, rhi::error * error)
		{
			NS::SharedPtr<MTL::Library> library = metal_compile_library(device->device.get(), shader, error);
			if (library.get() == nullptr)
			{
				return {};
			}

			const NS::SharedPtr<NS::String> name = NS::TransferPtr(NS::String::alloc()->init(shader.entryPoint, NS::UTF8StringEncoding));

			NS::SharedPtr<MTL4::LibraryFunctionDescriptor> descriptor = NS::TransferPtr(MTL4::LibraryFunctionDescriptor::alloc()->init());
			descriptor->setLibrary(library.get());
			descriptor->setName(name.get());

			return descriptor;
		}
	} // namespace

	compute_pipeline_handle metal4_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createComputePipeline");

		if (!desc.shader.threadgroupSize.is_stated())
		{
			return fail_value<compute_pipeline_handle>(error,
				error_code::eInvalidArgument,
				"compute pipeline needs a non-zero threadgroupSize on its shader, which no backend can recover from the binary");
		}

		auto * device = static_cast<metal4_device *>(impl);

		const azo::array stages{ desc.shader };
		if (!binding_maps_agree(device, desc.layout, stages, error))
		{
			return {};
		}

		MTL4::Compiler * compiler = device->compiler.get();

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		const NS::SharedPtr<MTL4::LibraryFunctionDescriptor> function = function_descriptor_for(device, desc.shader, error);
		if (function.get() == nullptr)
		{
			return {};
		}

		const NS::SharedPtr<MTL4::ComputePipelineDescriptor> pipelineDesc = NS::TransferPtr(MTL4::ComputePipelineDescriptor::alloc()->init());
		pipelineDesc->setComputeFunctionDescriptor(function.get());

		const NS::SharedPtr<MTL4::PipelineOptions> options = NS::TransferPtr(MTL4::PipelineOptions::alloc()->init());
		options->setShaderReflection(MTL4::ShaderReflectionBindingInfo);
		pipelineDesc->setOptions(options.get());

		NS::Error * pipelineError			 = nullptr;
		MTL::ComputePipelineState * rawState = compiler->newComputePipelineState(pipelineDesc.get(), nullptr, &pipelineError);
		if (rawState == nullptr)
		{
			return fail_value<compute_pipeline_handle>(error, error_code::eNativeApiError, "Metal 4 compute pipeline creation failed");
		}

		if (MTL::ComputePipelineReflection * info = rawState->reflection();
			info != nullptr && !function_buffers_are_bound(device, desc.layout, info->bindings(), error))
		{
			rawState->release();
			return {};
		}

		metal4_compute_pipeline pipeline{};
		pipeline.state				   = NS::TransferPtr(rawState);
		pipeline.threadsPerThreadgroup = MTL::Size::Make(desc.shader.threadgroupSize.x, desc.shader.threadgroupSize.y, desc.shader.threadgroupSize.z);

		const compute_pipeline_handle handle = device->computePipelines.store(std::move(pipeline));
		if (!handle.is_valid())
		{
			return fail_value<compute_pipeline_handle>(error, error_code::eOutOfHostMemory, "Metal 4 compute pipeline tracking failed");
		}

		return return_value(handle, error);
	}

	graphics_pipeline_handle metal4_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createGraphicsPipeline");

		if (desc.vertexInput == nullptr)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFeature, "graphics pipeline without vertex input needs a mesh or task stage, which this backend does not have");
		}

		const vertex_input_desc & vertexInput = *desc.vertexInput;

		if (desc.raster.conservativeRasterEnable)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFeature, "Metal has no conservative rasterization, which conservativeRasterTier reports as eNone");
		}

		if (vertexInput.topology == primitive_topology::ePatchList)
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eUnsupportedFeature, "Metal tessellates through a compute pre-pass, which this backend does not build");
		}

		if (desc.renderTarget.colorFormatCount > desc.renderTarget.colorFormats.size() || desc.blend.attachmentCount > desc.blend.attachments.size())
		{
			return fail_value<graphics_pipeline_handle>(
				error, error_code::eInvalidArgument, "graphics pipeline names more color attachments than a render target can hold");
		}

		auto * device = static_cast<metal4_device *>(impl);

		if (!binding_maps_agree(device, desc.layout, desc.shaders, error))
		{
			return {};
		}

		MTL4::Compiler * compiler = device->compiler.get();

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		NS::SharedPtr<MTL4::LibraryFunctionDescriptor> vertex;
		NS::SharedPtr<MTL4::LibraryFunctionDescriptor> fragment;

		const NS::SharedPtr<MTL4::RenderPipelineDescriptor> descriptor = NS::TransferPtr(MTL4::RenderPipelineDescriptor::alloc()->init());

		const NS::SharedPtr<MTL4::PipelineOptions> options = NS::TransferPtr(MTL4::PipelineOptions::alloc()->init());
		options->setShaderReflection(MTL4::ShaderReflectionBindingInfo);
		descriptor->setOptions(options.get());

		for (const shader_binary & shader : desc.shaders)
		{
			if (!metal_refuse_unbuildable_graphics_stage(shader.stage, error))
			{
				return {};
			}

			if (shader.stage == shader_stage::eVertex)
			{
				vertex = function_descriptor_for(device, shader, error);
				if (vertex.get() == nullptr)
				{
					return {};
				}

				descriptor->setVertexFunctionDescriptor(vertex.get());
			}
			else if (shader.stage == shader_stage::eFragment)
			{
				fragment = function_descriptor_for(device, shader, error);
				if (fragment.get() == nullptr)
				{
					return {};
				}

				descriptor->setFragmentFunctionDescriptor(fragment.get());
			}
		}

		if (vertex.get() == nullptr)
		{
			return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "graphics pipeline requires a vertex shader");
		}

		if (!vertexInput.attributes.empty())
		{
			const NS::SharedPtr<MTL::VertexDescriptor> vertexDescriptor = NS::TransferPtr(MTL::VertexDescriptor::alloc()->init());
			for (const vertex_attribute_desc & attribute : vertexInput.attributes)
			{
				const MTL::VertexFormat vertexFormat = metal_vertex_format(attribute.format);
				if (vertexFormat == MTL::VertexFormatInvalid)
				{
					return fail_value<graphics_pipeline_handle>(
						error, error_code::eUnsupportedFeature, "a vertex attribute names a format this backend has no Metal vertex format for");
				}

				MTL::VertexAttributeDescriptor * attr = vertexDescriptor->attributes()->object(attribute.location);
				attr->setFormat(vertexFormat);
				attr->setOffset(attribute.offset);
				attr->setBufferIndex(MetalVertexBufferBase + attribute.binding);
			}

			for (const vertex_binding_desc & binding : vertexInput.bindings)
			{
				MTL::VertexBufferLayoutDescriptor * layout = vertexDescriptor->layouts()->object(MetalVertexBufferBase + binding.binding);
				layout->setStride(binding.stride);
				layout->setStepFunction(binding.perInstance ? MTL::VertexStepFunctionPerInstance : MTL::VertexStepFunctionPerVertex);
				layout->setStepRate(1);
			}

			descriptor->setVertexDescriptor(vertexDescriptor.get());
		}

		for (std::uint32_t i = 0; i < desc.renderTarget.colorFormatCount; ++i)
		{
			MTL4::RenderPipelineColorAttachmentDescriptor * attachment = descriptor->colorAttachments()->object(i);

			// Creation refuses a count past these arrays.
			// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
			if (!metal_refuse_unrenderable_attachment(desc.renderTarget.colorFormats[i], error))
			{
				return {};
			}

			attachment->setPixelFormat(metal_pixel_format(desc.renderTarget.colorFormats[i]));
			const color_blend_attachment_desc blend = detail_rhi::blend_attachment_for(desc.blend, i);
			if (blend.blendEnable && !metal_refuse_unblendable_attachment(desc.renderTarget.colorFormats[i], error))
			{
				return {};
			}

			// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
			attachment->setBlendingState(blend.blendEnable ? MTL4::BlendStateEnabled : MTL4::BlendStateDisabled);
			attachment->setSourceRGBBlendFactor(metal_blend_factor(blend.srcColorBlendFactor));
			attachment->setDestinationRGBBlendFactor(metal_blend_factor(blend.dstColorBlendFactor));
			attachment->setRgbBlendOperation(metal_blend_op(blend.colorBlendOp));
			attachment->setSourceAlphaBlendFactor(metal_blend_factor(blend.srcAlphaBlendFactor));
			attachment->setDestinationAlphaBlendFactor(metal_blend_factor(blend.dstAlphaBlendFactor));
			attachment->setAlphaBlendOperation(metal_blend_op(blend.alphaBlendOp));
			attachment->setWriteMask(metal_color_write_mask(blend.colorWriteMask));
		}

		descriptor->setRasterSampleCount(static_cast<NS::UInteger>(std::to_underlying(desc.renderTarget.samples)));
		descriptor->setAlphaToCoverageState(desc.renderTarget.alphaToCoverageEnable ? MTL4::AlphaToCoverageStateEnabled : MTL4::AlphaToCoverageStateDisabled);

		NS::Error * pipelineError			= nullptr;
		MTL::RenderPipelineState * rawState = compiler->newRenderPipelineState(descriptor.get(), nullptr, &pipelineError);
		if (rawState == nullptr)
		{
			return fail_value<graphics_pipeline_handle>(error, error_code::eNativeApiError, "Metal 4 render pipeline creation failed");
		}

		if (MTL::RenderPipelineReflection * info = rawState->reflection();
			info != nullptr && !(function_buffers_are_bound(device, desc.layout, info->vertexBindings(), error) &&
								   function_buffers_are_bound(device, desc.layout, info->fragmentBindings(), error)))
		{
			rawState->release();
			return {};
		}

		metal4_graphics_pipeline pipeline{};
		pipeline.state			   = NS::TransferPtr(rawState);
		pipeline.depthStencil	   = build_depth_stencil_state(device->device.get(), desc.depthStencil);
		pipeline.primitive		   = metal_primitive_type(vertexInput.topology);
		pipeline.cull			   = metal_cull_mode(desc.raster.cullMode);
		pipeline.winding		   = metal_winding(desc.raster.frontFace);
		pipeline.fill			   = metal_fill_mode(desc.raster.fillMode);
		pipeline.depthBiasEnable   = desc.raster.depthBiasEnable;
		pipeline.depthBiasConstant = desc.raster.depthBiasConstantFactor;
		pipeline.depthBiasSlope	   = desc.raster.depthBiasSlopeFactor;
		pipeline.depthBiasClamp	   = desc.raster.depthBiasClamp;

		const graphics_pipeline_handle handle = device->graphicsPipelines.store(std::move(pipeline));
		if (!handle.is_valid())
		{
			return fail_value<graphics_pipeline_handle>(error, error_code::eOutOfHostMemory, "Metal 4 graphics pipeline tracking failed");
		}

		return return_value(handle, error);
	}

} // namespace azo::rhi::metal4

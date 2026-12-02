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

#include "azoth/base/pp/discard.hpp"
#include "azoth/core/platform/tsc_clock.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/metal_native.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/native_slot.hpp"

#include "native_delta/native/backend_arms.hpp"
#include "shared/options.hpp"
#include "shared/shapes.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTL4ArgumentTable.hpp>
#include <Metal/MTL4CommandEncoder.hpp>
#include <Metal/MTL4Compiler.hpp>
#include <Metal/MTL4LibraryFunctionDescriptor.hpp>
#include <Metal/MTL4RenderCommandEncoder.hpp>
#include <Metal/MTL4RenderPipeline.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLCommandEncoder.hpp>
#include <Metal/MTLGPUAddress.hpp>
#include <Metal/MTLLibrary.hpp>
#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPipeline.hpp>
#include <Metal/MTLResource.hpp>

#include <cstddef>
#include <cstdint> // NOLINT
#include <cstring>
#include <print>
#include <string>
#include <string_view>

namespace rhi = azo::rhi;

namespace bench::native
{

	namespace
	{

		struct arm final
		{
			MTL::Buffer * buffer				= nullptr;
			MTL::RenderPipelineState * pipeline = nullptr;
			bool hasPipeline					= false;

			bool four					= false;
			MTL4::Compiler * compiler	= nullptr;
			MTL::Buffer * pushConstants = nullptr;
		};

		arm g_Arm;

		[[nodiscard]] MTL::RenderPipelineState * build_metal_pipeline(MTL::Device * device)
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			const std::string text{ MetalSource };
			NS::SharedPtr<NS::String> source	= NS::TransferPtr(NS::String::alloc()->init(text.c_str(), NS::UTF8StringEncoding));
			NS::Error * compileError			= nullptr;
			NS::SharedPtr<MTL::Library> library = NS::TransferPtr(device->newLibrary(source.get(), nullptr, &compileError));
			if (library.get() == nullptr)
			{
				return nullptr;
			}

			NS::SharedPtr<NS::String> vertexName	= NS::TransferPtr(NS::String::alloc()->init("vertexMain", NS::UTF8StringEncoding));
			NS::SharedPtr<NS::String> fragmentName	= NS::TransferPtr(NS::String::alloc()->init("fragmentMain", NS::UTF8StringEncoding));
			NS::SharedPtr<MTL::Function> vertexFn	= NS::TransferPtr(library->newFunction(vertexName.get()));
			NS::SharedPtr<MTL::Function> fragmentFn = NS::TransferPtr(library->newFunction(fragmentName.get()));
			if (vertexFn.get() == nullptr || fragmentFn.get() == nullptr)
			{
				return nullptr;
			}

			NS::SharedPtr<MTL::RenderPipelineDescriptor> descriptor = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());
			descriptor->setVertexFunction(vertexFn.get());
			descriptor->setFragmentFunction(fragmentFn.get());
			descriptor->colorAttachments()->object(0)->setPixelFormat(MTL::PixelFormatRGBA8Unorm);

			NS::Error * pipelineError = nullptr;

			return device->newRenderPipelineState(descriptor.get(), &pipelineError);
		}

		[[nodiscard]] MTL::RenderPipelineState * build_metal4_pipeline(MTL::Device * device, MTL4::Compiler *& outCompiler)
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			const std::string text{ MetalSource };
			const NS::SharedPtr<NS::String> source	  = NS::TransferPtr(NS::String::alloc()->init(text.c_str(), NS::UTF8StringEncoding));
			NS::Error * compileError				  = nullptr;
			const NS::SharedPtr<MTL::Library> library = NS::TransferPtr(device->newLibrary(source.get(), nullptr, &compileError));
			if (library.get() == nullptr)
			{
				return nullptr;
			}

			const NS::SharedPtr<MTL4::CompilerDescriptor> compilerDesc = NS::TransferPtr(MTL4::CompilerDescriptor::alloc()->init());

			NS::Error * compilerError = nullptr;
			outCompiler				  = device->newCompiler(compilerDesc.get(), &compilerError);
			if (outCompiler == nullptr)
			{
				return nullptr;
			}

			const auto functionFor = [&library](const char * name)
			{
				const NS::SharedPtr<NS::String> text			  = NS::TransferPtr(NS::String::alloc()->init(name, NS::UTF8StringEncoding));
				NS::SharedPtr<MTL4::LibraryFunctionDescriptor> fn = NS::TransferPtr(MTL4::LibraryFunctionDescriptor::alloc()->init());
				fn->setLibrary(library.get());
				fn->setName(text.get());
				return fn;
			};

			const NS::SharedPtr<MTL4::LibraryFunctionDescriptor> vertexFn	= functionFor("vertexMain");
			const NS::SharedPtr<MTL4::LibraryFunctionDescriptor> fragmentFn = functionFor("fragmentMain");

			const NS::SharedPtr<MTL4::RenderPipelineDescriptor> descriptor = NS::TransferPtr(MTL4::RenderPipelineDescriptor::alloc()->init());
			descriptor->setVertexFunctionDescriptor(vertexFn.get());
			descriptor->setFragmentFunctionDescriptor(fragmentFn.get());
			descriptor->colorAttachments()->object(0)->setPixelFormat(MTL::PixelFormatRGBA8Unorm);

			NS::Error * pipelineError = nullptr;

			return outCompiler->newRenderPipelineState(descriptor.get(), nullptr, &pipelineError);
		}

		[[nodiscard]] bool prepare_arm(rhi::device device, const workload & work)
		{
			g_Arm.four = device.get_graphics_api_id() == rhi::metal4_api::Id;

			rhi::error error{};
			if (g_Arm.four)
			{
#ifdef AZOTH_RHI_BENCH_METAL4
				rhi::native_buffer<rhi::metal4_api> buffer{};
				if (!device.get_native_buffer<rhi::metal4_api>(work.scratch, buffer, error))
				{
					report_error("failed to reach the MTLBuffer behind the scratch buffer", error);
					return false;
				}

				g_Arm.buffer = buffer.buffer;
#endif
			}
			else
			{
#ifdef AZOTH_RHI_BENCH_METAL3
				rhi::native_buffer<rhi::metal_api> buffer{};
				if (!device.get_native_buffer<rhi::metal_api>(work.scratch, buffer, error))
				{
					report_error("failed to reach the MTLBuffer behind the scratch buffer", error);
					return false;
				}

				g_Arm.buffer = buffer.buffer;
#endif
			}

			if (g_Arm.buffer == nullptr)
			{
				return false;
			}

			if (work.pipeline.is_valid())
			{
				g_Arm.pipeline	  = g_Arm.four ? build_metal4_pipeline(g_Arm.buffer->device(), g_Arm.compiler) : build_metal_pipeline(g_Arm.buffer->device());
				g_Arm.hasPipeline = g_Arm.pipeline != nullptr;
			}

			if (g_Arm.four)
			{
				g_Arm.pushConstants = g_Arm.buffer->device()->newBuffer(PushConstantBytes, MTL::ResourceStorageModeShared);
				if (g_Arm.pushConstants == nullptr)
				{
					return false;
				}
			}

			return true;
		}

		void release_arm()
		{
			if (g_Arm.pipeline != nullptr)
			{
				g_Arm.pipeline->release();
				g_Arm.pipeline = nullptr;
			}

			if (g_Arm.pushConstants != nullptr)
			{
				g_Arm.pushConstants->release();
				g_Arm.pushConstants = nullptr;
			}

			if (g_Arm.compiler != nullptr)
			{
				g_Arm.compiler->release();
				g_Arm.compiler = nullptr;
			}
		}

		[[nodiscard]] std::uint64_t record_three(const bench::kind kind, MTL::RenderCommandEncoder * encoder, const workload & work, const std::size_t commands)
		{
			const MTL::Viewport viewport
			{
				.originX = work.viewport.x,
				.originY = work.viewport.y,
				.width	 = work.viewport.width,
				.height	 = work.viewport.height,
				.znear	 = work.viewport.minDepth,
				.zfar	 = work.viewport.maxDepth,
			};

			const MTL::ScissorRect scissor
			{
				.x		= static_cast<NS::UInteger>(work.scissor.x),
				.y		= static_cast<NS::UInteger>(work.scissor.y),
				.width	= work.scissor.width,
				.height = work.scissor.height,
			};
			const std::uint32_t argumentIndex = rhi::metal_argument_buffer_index_for_set(0);

			const auto started = azo::read_high_performance_tsc();

			switch (kind)
			{
			case bench::kind::eSetViewport:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setViewport(viewport);
				}

				break;

			case bench::kind::eSetScissor:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setScissorRect(scissor);
				}

				break;

			case bench::kind::ePushConstants:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setVertexBytes(work.pushConstants.data(), PushConstantBytes, 0);
					encoder->setFragmentBytes(work.pushConstants.data(), PushConstantBytes, 0);
				}

				break;

			case bench::kind::eBindDescriptorSet:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setVertexBuffer(g_Arm.buffer, 0, argumentIndex);
					encoder->setFragmentBuffer(g_Arm.buffer, 0, argumentIndex);
					encoder->useResource(g_Arm.buffer, MTL::ResourceUsageRead | MTL::ResourceUsageWrite, MTL::RenderStageVertex | MTL::RenderStageFragment);
				}

				break;

			case bench::kind::eSetGraphicsPipeline:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setRenderPipelineState(g_Arm.pipeline);
					encoder->setCullMode(MTL::CullModeNone);
					encoder->setFrontFacingWinding(MTL::WindingCounterClockwise);
					encoder->setTriangleFillMode(MTL::TriangleFillModeFill);
				}

				break;

			case bench::kind::eDraw:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->drawPrimitives(MTL::PrimitiveTypeTriangle, NS::UInteger{ 0 }, NS::UInteger{ 3 }, NS::UInteger{ 1 }, NS::UInteger{ 0 });
				}

				break;

			case bench::kind::eDrawIndexed:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->drawIndexedPrimitives(
						MTL::PrimitiveTypeTriangle, NS::UInteger{ 3 }, MTL::IndexTypeUInt16, g_Arm.buffer, 0, NS::UInteger{ 1 }, 0, 0);
				}

				break;

			case bench::kind::eBarrier: break;
			}

			const auto finished = azo::read_high_performance_tsc();

			return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
		}

		[[nodiscard]] std::uint64_t record_four(
			const bench::kind kind, MTL4::RenderCommandEncoder * encoder, MTL4::ArgumentTable * table, const workload & work, const std::size_t commands)
		{
			const MTL::Viewport viewport
			{
				.originX = work.viewport.x,
				.originY = work.viewport.y,
				.width	 = work.viewport.width,
				.height	 = work.viewport.height,
				.znear	 = work.viewport.minDepth,
				.zfar	 = work.viewport.maxDepth,
			};

			const MTL::ScissorRect scissor
			{
				.x		= static_cast<NS::UInteger>(work.scissor.x),
				.y		= static_cast<NS::UInteger>(work.scissor.y),
				.width	= work.scissor.width,
				.height = work.scissor.height,
			};

			const std::uint32_t argumentIndex	  = rhi::metal_argument_buffer_index_for_set(0);
			const MTL::GPUAddress bufferAddress	  = g_Arm.buffer->gpuAddress();
			const MTL::GPUAddress constantAddress = g_Arm.pushConstants->gpuAddress();
			void * constantContents				  = g_Arm.pushConstants->contents();

			const auto started = azo::read_high_performance_tsc();

			switch (kind)
			{
			case bench::kind::eSetViewport:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setViewport(viewport);
				}

				break;

			case bench::kind::eSetScissor:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setScissorRect(scissor);
				}

				break;

			case bench::kind::ePushConstants:
				for (std::size_t index = 0; index < commands; ++index)
				{
					std::memcpy(constantContents, work.pushConstants.data(), PushConstantBytes);
					table->setAddress(constantAddress, rhi::MetalPushConstantBufferIndex);
				}

				break;

			case bench::kind::eBindDescriptorSet:
				for (std::size_t index = 0; index < commands; ++index)
				{
					table->setAddress(bufferAddress, argumentIndex);
				}

				break;

			case bench::kind::eSetGraphicsPipeline:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->setRenderPipelineState(g_Arm.pipeline);
					encoder->setCullMode(MTL::CullModeNone);
					encoder->setFrontFacingWinding(MTL::WindingCounterClockwise);
					encoder->setTriangleFillMode(MTL::TriangleFillModeFill);
				}

				break;

			case bench::kind::eDraw:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->drawPrimitives(MTL::PrimitiveTypeTriangle, NS::UInteger{ 0 }, NS::UInteger{ 3 }, NS::UInteger{ 1 }, NS::UInteger{ 0 });
				}

				break;

			case bench::kind::eDrawIndexed:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->drawIndexedPrimitives(
						MTL::PrimitiveTypeTriangle, NS::UInteger{ 3 }, MTL::IndexTypeUInt16, bufferAddress, g_Arm.buffer->length(), NS::UInteger{ 1 }, 0, 0);
				}

				break;

			case bench::kind::eBarrier:
				for (std::size_t index = 0; index < commands; ++index)
				{
					encoder->barrierAfterEncoderStages(MTL::StageFragment, MTL::StageFragment, MTL4::VisibilityOptionDevice);
					encoder->barrierAfterQueueStages(MTL::StageFragment, MTL::StageFragment, MTL4::VisibilityOptionDevice);
				}

				break;
			}

			const auto finished = azo::read_high_performance_tsc();

			return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
		}

	} // namespace

	bool prepare_metal(rhi::device device, const workload & work)
	{
		return prepare_arm(device, work);
	}

	void release_metal()
	{
		release_arm();
	}

	std::string_view metal_gap(const bench::kind kind)
	{
		if (needs_pipeline(kind) && !g_Arm.hasPipeline)
		{
			return "no pipeline: this device takes compiled binaries and the only shader here is Metal source";
		}

		return {};
	}

	bool metal_records_nothing(const bench::kind kind)
	{
		return !g_Arm.four && kind == bench::kind::eBarrier;
	}

	bool record_metal(const bench::kind kind, rhi::command_list & list, const rhi::native_mutation_desc & mutation, const workload & work,
		const std::size_t commands, std::uint64_t & elapsed)
	{
#ifdef AZOTH_RHI_BENCH_METAL4
		if (g_Arm.four)
		{
			MTL4::RenderCommandEncoder * fourEncoder = rhi::get_metal4_render_command_encoder(list);
			MTL4::ArgumentTable * table				 = rhi::get_metal4_argument_table(list);

			if (fourEncoder == nullptr && needs_rendering_scope(kind))
			{
				std::println("the Metal 4 command list has no open render encoder");
				return false;
			}

			rhi::error fourError{};
			const bool recordedFour = list.modify_native<rhi::metal4_api>(mutation,
				[&](const rhi::native::metal4_command_list_view &)
				{
					elapsed = record_four(kind, fourEncoder, table, work, commands);
				},
				fourError);
			if (!recordedFour)
			{
				report_error("the native mutation scope was refused", fourError);
			}

			return recordedFour;
		}
#endif

#ifndef AZOTH_RHI_BENCH_METAL3
		AZO_DISCARD(mutation);
		AZO_DISCARD(work);
		AZO_DISCARD(commands);
		std::println("this build has no Metal 3 backend, so there is no native arm for it");
		return false;
#else
		MTL::RenderCommandEncoder * encoder = rhi::get_metal_render_command_encoder(list);
		if (encoder == nullptr && needs_rendering_scope(kind))
		{
			std::println("the Metal command list has no open render encoder");
			return false;
		}

		rhi::error error{};
		const bool recorded = list.modify_native<rhi::metal_api>(mutation,
			[&](const rhi::native::metal_command_list_view &)
			{
				elapsed = record_three(kind, encoder, work, commands);
			},
			error);
		if (!recorded)
		{
			report_error("the native mutation scope was refused", error);
		}

		return recorded;
#endif
	}

} // namespace bench::native

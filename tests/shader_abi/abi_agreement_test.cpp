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
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include <gtest/gtest.h>
#include <slang-com-ptr.h>
#include <slang.h>

#include <cstdint> // NOLINT
#include <span>
#include <string>

namespace rhi = azo::rhi;

namespace
{

	constexpr const char * ShaderSource = R"SLANG(
struct Push { float4 tint; };
[[vk::push_constant]] ConstantBuffer<Push> gPush;

struct FrameSet
{
    ConstantBuffer<float4> frame;
    Texture2D<float4> albedo;
    SamplerState samp;
};

struct MaterialSet
{
    ConstantBuffer<float4> material;
    Texture2D<float4> normal;
};

ParameterBlock<FrameSet> gFrameSet;
ParameterBlock<MaterialSet> gMaterialSet;

[shader("fragment")]
float4 fragmentMain() : SV_Target
{
    return gPush.tint * gFrameSet.frame * gMaterialSet.material
         + gFrameSet.albedo.Sample(gFrameSet.samp, float2(0, 0))
         + gMaterialSet.normal.Load(int3(0, 0, 0));
}
)SLANG";

	constexpr const char * VertexSource = R"SLANG(
struct VertexInput
{
    float3 position : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float2 uv       : TEXCOORD2;
};

[shader("vertex")]
float4 vertexMain(VertexInput input) : SV_Position
{
    return float4(input.position + input.normal, input.uv.x);
}

[shader("fragment")]
float4 fragmentMain() : SV_Target
{
    return float4(1, 1, 1, 1);
}
)SLANG";

	constexpr const char * ComputeBlockSource = R"SLANG(
struct Params { uint size; };

[[vk::push_constant]]
ConstantBuffer<Params> gParams;

struct WorkSet
{
    RWTexture2DArray<float4> output;
    TextureCube environment;
    SamplerState samp;
};

ParameterBlock<WorkSet> gWork;

[shader("compute")]
[numthreads(8, 8, 1)]
void skyMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= gParams.size) { return; }
    gWork.output[id] = gWork.environment.SampleLevel(gWork.samp, float3(1, 0, 0), 0.0);
}
)SLANG";

	struct layout final
	{
		azo::array<rhi::push_constant_range, 1> pushConstants
		{
			rhi::push_constant_range{
				.stages = rhi::shader_stage::eFragment,
				.offset = 0,
				.size	= 16,
			},
		};

		azo::array<rhi::descriptor_binding, 3> set0
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eTextureSRV,
			},
			rhi::descriptor_binding{
				.binding = 2,
				.type	 = rhi::descriptor_type::eSampler,
			},
		};

		azo::array<rhi::descriptor_binding, 2> set1
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eTextureSRV,
			},
		};

		azo::array<rhi::descriptor_set_layout_desc, 2> sets
		{
			rhi::descriptor_set_layout_desc{ .bindings = set0 },
			rhi::descriptor_set_layout_desc{ .bindings = set1 },
		};

		[[nodiscard]] rhi::shader_abi_layout abi() const AZO_NOEXCEPT
		{
			return rhi::shader_abi_layout{
				.sets		   = sets,
				.pushConstants = pushConstants,
			};
		}
	};

	struct reflected final
	{
		std::uint32_t space = 0;
		std::uint32_t index = 0;
		bool found			= false;
	};

	class slang_session final
	{
	public:
		[[nodiscard]] bool open(const SlangCompileTarget target, const char * profile, std::string & error)
		{
			if (SLANG_FAILED(slang::createGlobalSession(m_global.writeRef())))
			{
				error = "could not start Slang";
				return false;
			}

			slang::TargetDesc targetDesc{};
			targetDesc.format  = target;
			targetDesc.profile = m_global->findProfile(profile);

			slang::SessionDesc sessionDesc{};
			sessionDesc.targets		= &targetDesc;
			sessionDesc.targetCount = 1;

			if (SLANG_FAILED(m_global->createSession(sessionDesc, m_session.writeRef())))
			{
				error = std::string("could not open a Slang session for ") + profile;
				return false;
			}

			return true;
		}

		[[nodiscard]] reflected locate(const std::uint32_t blockIndex, const std::uint32_t memberIndex, std::string & error)
		{
			Slang::ComPtr<slang::IBlob> diagnostics;
			slang::IModule * module = m_session->loadModuleFromSourceString("abi", "abi", ShaderSource, diagnostics.writeRef());
			if (module == nullptr)
			{
				error = diagnostics != nullptr ? static_cast<const char *>(diagnostics->getBufferPointer()) : "the shader did not compile";
				return {};
			}

			Slang::ComPtr<slang::IEntryPoint> entry;
			if (SLANG_FAILED(module->findEntryPointByName("fragmentMain", entry.writeRef())))
			{
				error = "the shader has no fragmentMain";
				return {};
			}

			const azo::array<slang::IComponentType *, 2> parts{ module, entry.get() };

			Slang::ComPtr<slang::IComponentType> composed;
			Slang::ComPtr<slang::IComponentType> linked;
			if (SLANG_FAILED(
					m_session->createCompositeComponentType(parts.data(), static_cast<SlangInt>(parts.size()), composed.writeRef(), diagnostics.writeRef())) ||
				SLANG_FAILED(composed->link(linked.writeRef(), diagnostics.writeRef())))
			{
				error = "the shader did not link";
				return {};
			}

			slang::ProgramLayout * layout = linked->getLayout(0, diagnostics.writeRef());
			if (layout == nullptr)
			{
				error = "no reflection came back";
				return {};
			}

			if (blockIndex >= layout->getParameterCount())
			{
				error = "the shader declared fewer parameters than the test expects";
				return {};
			}

			slang::VariableLayoutReflection * block = layout->getParameterByIndex(blockIndex);
			slang::TypeLayoutReflection * blockType = block->getTypeLayout();
			slang::TypeLayoutReflection * inner		= blockType->getElementTypeLayout();
			if (inner == nullptr || memberIndex >= inner->getFieldCount())
			{
				error = "the block has no such member";
				return {};
			}

			slang::VariableLayoutReflection * member = inner->getFieldByIndex(memberIndex);

			return reflected{
				.space = static_cast<std::uint32_t>(block->getBindingIndex()),
				.index = static_cast<std::uint32_t>(member->getBindingIndex()),
				.found = true,
			};
		}

		[[nodiscard]] bool locate_vertex_semantic(const std::uint32_t inputIndex, std::string & name, std::uint32_t & index, std::string & error)
		{
			Slang::ComPtr<slang::IBlob> diagnostics;
			slang::IModule * module = m_session->loadModuleFromSourceString("vertexAbi", "vertexAbi", VertexSource, diagnostics.writeRef());
			if (module == nullptr)
			{
				error = diagnostics != nullptr ? static_cast<const char *>(diagnostics->getBufferPointer()) : "the shader did not compile";
				return false;
			}

			Slang::ComPtr<slang::IEntryPoint> entry;
			if (SLANG_FAILED(module->findEntryPointByName("vertexMain", entry.writeRef())))
			{
				error = "the shader has no vertexMain";
				return false;
			}

			const azo::array<slang::IComponentType *, 2> parts{ module, entry.get() };

			Slang::ComPtr<slang::IComponentType> composed;
			Slang::ComPtr<slang::IComponentType> linked;
			if (SLANG_FAILED(
					m_session->createCompositeComponentType(parts.data(), static_cast<SlangInt>(parts.size()), composed.writeRef(), diagnostics.writeRef())) ||
				SLANG_FAILED(composed->link(linked.writeRef(), diagnostics.writeRef())))
			{
				error = "the shader did not link";
				return false;
			}

			slang::ProgramLayout * layout = linked->getLayout(0, diagnostics.writeRef());
			if (layout == nullptr)
			{
				error = "no reflection came back";
				return false;
			}

			slang::EntryPointReflection * reflected = layout->getEntryPointByIndex(0);
			if (reflected == nullptr || reflected->getParameterCount() == 0)
			{
				error = "the entry point reflected no parameters";
				return false;
			}

			slang::TypeLayoutReflection * inputs = reflected->getParameterByIndex(0)->getTypeLayout();
			if (inputs == nullptr || inputIndex >= inputs->getFieldCount())
			{
				error = "the vertex input struct has no such field";
				return false;
			}

			slang::VariableLayoutReflection * field = inputs->getFieldByIndex(inputIndex);
			const char * semantic					= field->getSemanticName();
			if (semantic == nullptr)
			{
				error = "the field carries no semantic";
				return false;
			}

			name  = semantic;
			index = static_cast<std::uint32_t>(field->getSemanticIndex());

			return true;
		}

		[[nodiscard]] bool compile_entry_point(
			const char * source, const char * moduleName, const char * entryPointName, azo::vector<std::uint8_t> & out, std::string & error)
		{
			Slang::ComPtr<slang::IBlob> diagnostics;
			slang::IModule * module = m_session->loadModuleFromSourceString(moduleName, moduleName, source, diagnostics.writeRef());
			if (module == nullptr)
			{
				error = diagnostics != nullptr ? static_cast<const char *>(diagnostics->getBufferPointer()) : "the shader did not compile";
				return false;
			}

			Slang::ComPtr<slang::IEntryPoint> entry;
			if (SLANG_FAILED(module->findEntryPointByName(entryPointName, entry.writeRef())))
			{
				error = std::string("the shader has no ") + entryPointName;
				return false;
			}

			const azo::array<slang::IComponentType *, 2> parts{ module, entry.get() };

			Slang::ComPtr<slang::IComponentType> composed;
			Slang::ComPtr<slang::IComponentType> linked;
			Slang::ComPtr<slang::IBlob> code;
			if (SLANG_FAILED(
					m_session->createCompositeComponentType(parts.data(), static_cast<SlangInt>(parts.size()), composed.writeRef(), diagnostics.writeRef())) ||
				SLANG_FAILED(composed->link(linked.writeRef(), diagnostics.writeRef())) ||
				SLANG_FAILED(linked->getEntryPointCode(0, 0, code.writeRef(), diagnostics.writeRef())))
			{
				error = diagnostics != nullptr ? static_cast<const char *>(diagnostics->getBufferPointer()) : "the shader did not compile";
				return false;
			}

			const std::span<const std::uint8_t> bytes(static_cast<const std::uint8_t *>(code->getBufferPointer()), code->getBufferSize());
			out.assign(bytes.begin(), bytes.end());

			return true;
		}

	private:
		Slang::ComPtr<slang::IGlobalSession> m_global;
		Slang::ComPtr<slang::ISession> m_session;
	};

	constexpr std::uint32_t FrameBlock	  = 1;
	constexpr std::uint32_t MaterialBlock = 2;

	struct Case final
	{
		const char * what			= "";
		std::uint32_t block			= 0;
		std::uint32_t member		= 0;
		std::uint32_t set			= 0;
		std::uint32_t binding		= 0;
		bool wantSamplerSlotInstead = false;
	};

	constexpr azo::array Cases
	{
		Case{
			.what	 = "set 0 uniform buffer",
			.block	 = FrameBlock,
			.member	 = 0,
			.set	 = 0,
			.binding = 0,
		},
		Case{
			.what	 = "set 0 texture",
			.block	 = FrameBlock,
			.member	 = 1,
			.set	 = 0,
			.binding = 1,
		},
		Case{
			.what	 = "set 0 sampler",
			.block	 = FrameBlock,
			.member	 = 2,
			.set	 = 0,
			.binding = 2,
		},
		Case{
			.what	 = "set 1 uniform buffer",
			.block	 = MaterialBlock,
			.member	 = 0,
			.set	 = 1,
			.binding = 0,
		},
		Case{
			.what	 = "set 1 texture",
			.block	 = MaterialBlock,
			.member	 = 1,
			.set	 = 1,
			.binding = 1,
		},
	};

	TEST(ShaderAbiAgreement, Direct3D12RegistersMatchWhatSlangEmits)
	{
		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(SLANG_DXIL, "sm_6_0", error)) << error;

		const ::layout layout;
		for (const Case & entry : Cases)
		{
			const reflected actual = session.locate(entry.block, entry.member, error);
			ASSERT_TRUE(actual.found) << entry.what << ": " << error;

			const rhi::native_binding expected = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, layout.abi(), entry.set, entry.binding);
			ASSERT_TRUE(expected.exists) << entry.what;

			EXPECT_EQ(actual.space, expected.resource.space) << entry.what << ": Slang and the published ABI disagree on the register space";
			EXPECT_EQ(actual.index, expected.resource.index) << entry.what << ": Slang and the published ABI disagree on the register";
		}
	}

	TEST(ShaderAbiAgreement, VulkanSetsAndBindingsMatchWhatSlangEmits)
	{
		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(SLANG_SPIRV, "spirv_1_5", error)) << error;

		const ::layout layout;
		for (const Case & entry : Cases)
		{
			const reflected actual = session.locate(entry.block, entry.member, error);
			ASSERT_TRUE(actual.found) << entry.what << ": " << error;

			const rhi::native_binding expected =
				rhi::native_binding_for(rhi::vulkan_api::Id, rhi::binding_tier::eBasic, layout.abi(), entry.set, entry.binding);
			ASSERT_TRUE(expected.exists) << entry.what;

			EXPECT_EQ(actual.space, expected.resource.space) << entry.what << ": Slang and the published ABI disagree on the descriptor set";
			EXPECT_EQ(actual.index, expected.resource.index) << entry.what << ": Slang and the published ABI disagree on the binding";
		}
	}

	TEST(ShaderAbiAgreement, AParameterBlockComputeShaderCompilesToMetal)
	{
		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(SLANG_METAL_LIB, "metallib_2_4", error)) << error;

		constexpr const char * controlSource = R"SLANG(
[[vk::binding(0, 0)]]
RWTexture2DArray<float4> gOutput;

[shader("compute")]
[numthreads(8, 8, 1)]
void skyMain(uint3 id : SV_DispatchThreadID)
{
    gOutput[id] = float4(1, 0, 0, 1);
}
)SLANG";

		azo::vector<std::uint8_t> control;
		if (!session.compile_entry_point(controlSource, "computeControl", "skyMain", control, error))
		{
			GTEST_SKIP() << "this host has no Metal compiler for Slang to hand a metallib off to: " << error;
		}

		azo::vector<std::uint8_t> code;
		ASSERT_TRUE(session.compile_entry_point(ComputeBlockSource, "computeBlock", "skyMain", code, error))
			<< "a ParameterBlock compute shader did not build: " << error;
		EXPECT_FALSE(code.empty()) << "the metallib came back empty";
	}

	TEST(ShaderAbiAgreement, MetalArgumentBufferMembersMatchWhatSlangEmits)
	{
		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(SLANG_METAL_LIB, "metallib_2_4", error)) << error;

		const ::layout layout;
		for (const Case & entry : Cases)
		{
			const reflected actual = session.locate(entry.block, entry.member, error);
			ASSERT_TRUE(actual.found) << entry.what << ": " << error;

			const rhi::native_binding expected =
				rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eUnbounded, layout.abi(), entry.set, entry.binding);
			ASSERT_TRUE(expected.exists) << entry.what << ": the ABI has no answer for a set argument buffers can address";

			EXPECT_EQ(actual.space, expected.resource.space) << entry.what << ": Slang and the published ABI disagree on the buffer index the set binds at";
			EXPECT_EQ(actual.index, expected.resource.index) << entry.what << ": Slang and the published ABI disagree on the member's place in the struct";
		}
	}

	TEST(ShaderAbiAgreement, VertexSemanticsFollowTheLocationTheAbiNames)
	{
		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(SLANG_DXIL, "sm_6_0", error)) << error;

		for (std::uint32_t location = 0; location < 3; ++location)
		{
			std::string name;
			std::uint32_t index = 0;
			ASSERT_TRUE(session.locate_vertex_semantic(location, name, index, error)) << "location " << location << ": " << error;

			EXPECT_EQ(name, std::string(rhi::VertexSemanticName)) << "location " << location << " does not carry the semantic the ABI names";
			EXPECT_EQ(index, location) << "the semantic index has to be the attribute location, which is the whole of the convention";
		}
	}

	[[nodiscard]] SlangCompileTarget target_for(const rhi::graphics_api_id api, const char *& profile, rhi::shader_binary_format & format)
	{
		if (api == rhi::vulkan_api::Id)
		{
			profile = "spirv_1_5";
			format	= rhi::shader_binary_format::eSpirV;
			return SLANG_SPIRV;
		}

		if (api == rhi::d3d12_api::Id)
		{
			profile = "sm_6_0";
			format	= rhi::shader_binary_format::eDxil;
			return SLANG_DXIL;
		}

		profile = "metallib_2_4";
		format	= rhi::shader_binary_format::eBackendNative;

		return SLANG_METAL_LIB;
	}

	struct drawable final
	{
		rhi::result<rhi::unique_device> owner = rhi::error{};
		rhi::device device;
		azo::vector<std::uint8_t> vertexCode;
		azo::vector<std::uint8_t> fragmentCode;
		azo::array<rhi::shader_binary, 2> shaders{};
		std::string skip;
	};

	[[nodiscard]] drawable bring_up_drawable(const char * debugName)
	{
		drawable out;

		rhi::backend_selection backends{ rhi::backend_preference{ .includeNull = false } };
		if (backends.preferred_apis().empty())
		{
			out.skip = "this build has no backend that draws";
			return out;
		}

		out.owner = rhi::device_builder().debug_name(debugName).graphics_queue().build(backends.registry(), backends.preferred_apis().first(1));
		if (!out.owner)
		{
			out.skip = "no driver here for the backend this build prefers";
			return out;
		}

		out.device					   = out.owner.value().get();
		const rhi::graphics_api_id api = out.device.get_graphics_api_id();

		const char * profile = "";
		rhi::shader_binary_format format{};
		const SlangCompileTarget target = target_for(api, profile, format);

		slang_session session;
		std::string error;
		if (!session.open(target, profile, error))
		{
			out.skip = "the Slang session would not open: " + error;
			return out;
		}

		if (!session.compile_entry_point(VertexSource, "vertexAbi", "vertexMain", out.vertexCode, error) ||
			!session.compile_entry_point(VertexSource, "vertexAbi", "fragmentMain", out.fragmentCode, error))
		{
			out.skip = "the vertex ABI shader would not compile: " + error;
			return out;
		}

		const bool keepsName = target == SLANG_METAL_LIB;

		out.shaders = {
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eVertex,
				.format		= format,
				.data		= out.vertexCode.data(),
				.size		= out.vertexCode.size(),
				.entryPoint = keepsName ? "vertexMain" : "main",
			},
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eFragment,
				.format		= format,
				.data		= out.fragmentCode.data(),
				.size		= out.fragmentCode.size(),
				.entryPoint = keepsName ? "fragmentMain" : "main",
			},
		};

		return out;
	}

	constexpr azo::array<rhi::vertex_attribute_desc, 3> VertexAbiAttributes
	{
		rhi::vertex_attribute_desc{
			.location = 0,
			.binding  = 0,
			.format	  = rhi::format::eRGB32Float,
			.offset	  = 0,
		},
		rhi::vertex_attribute_desc{
			.location = 1,
			.binding  = 0,
			.format	  = rhi::format::eRGB32Float,
			.offset	  = 12,
		},
		rhi::vertex_attribute_desc{
			.location = 2,
			.binding  = 0,
			.format	  = rhi::format::eRG32Float,
			.offset	  = 24,
		},
	};
	constexpr azo::array<rhi::vertex_binding_desc, 1> VertexAbiBindings
	{
		rhi::vertex_binding_desc{
			.binding = 0,
			.stride	 = 32,
		},
	};

	TEST(ShaderAbiAgreement, APipelineWithVertexAttributesCreatesAgainstTheDeclaredSemantics)
	{
		::drawable drawable = bring_up_drawable("shader_abi.vertexSemantics");
		if (!drawable.skip.empty())
		{
			GTEST_SKIP() << drawable.skip;
		}

		rhi::device device								  = drawable.device;
		const azo::array<rhi::shader_binary, 2> & shaders = drawable.shaders;

		rhi::error rhiError{};
		const rhi::pipeline_layout_handle layout = device.create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "shader_abi.layout" }, rhiError);
		ASSERT_TRUE(layout.is_valid()) << (rhiError.message != nullptr ? rhiError.message : "no diagnostic");

		rhi::vertex_input_desc vertexInput{};
		vertexInput.bindings   = VertexAbiBindings;
		vertexInput.attributes = VertexAbiAttributes;

		rhi::graphics_pipeline_desc pipelineDesc{};
		pipelineDesc.layout							 = layout;
		pipelineDesc.shaders						 = shaders;
		pipelineDesc.vertexInput					 = &vertexInput;
		pipelineDesc.raster.cullMode				 = rhi::cull_mode::eNone;
		pipelineDesc.renderTarget.colorFormats.at(0) = rhi::format::eRGBA8UNorm;
		pipelineDesc.renderTarget.colorFormatCount	 = 1;
		pipelineDesc.blend.attachmentCount			 = 1;
		pipelineDesc.debugName						 = "shader_abi.vertexSemantics";

		const rhi::graphics_pipeline_handle pipeline = device.create_graphics_pipeline(pipelineDesc, rhiError);
		EXPECT_TRUE(pipeline.is_valid()) << "a pipeline whose shader follows the vertex ABI was refused: "
										 << (rhiError.message != nullptr ? rhiError.message : "no diagnostic");

		if (pipeline.is_valid())
		{
			AZO_DISCARD(device.destroy(pipeline, {}, &rhiError));
		}

		AZO_DISCARD(device.destroy(layout, {}, &rhiError));
	}

	TEST(ShaderAbiAgreement, ViewportAndScissorAreDynamicWhetherOrNotThePipelineSaysSo)
	{
		::drawable drawable = bring_up_drawable("shader_abi.dynamicViewport");
		if (!drawable.skip.empty())
		{
			GTEST_SKIP() << drawable.skip;
		}

		rhi::device device = drawable.device;
		rhi::error rhiError{};

		const rhi::pipeline_layout_handle layout =
			device.create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "shader_abi.dynamicLayout" }, rhiError);
		ASSERT_TRUE(layout.is_valid()) << (rhiError.message != nullptr ? rhiError.message : "no diagnostic");

		rhi::vertex_input_desc vertexInput{};
		vertexInput.bindings   = VertexAbiBindings;
		vertexInput.attributes = VertexAbiAttributes;

		const auto build = [&](const rhi::flags<rhi::dynamic_state> states, const char * what)
		{
			rhi::graphics_pipeline_desc desc{};
			desc.layout							 = layout;
			desc.shaders						 = drawable.shaders;
			desc.vertexInput					 = &vertexInput;
			desc.raster.cullMode				 = rhi::cull_mode::eNone;
			desc.renderTarget.colorFormats.at(0) = rhi::format::eRGBA8UNorm;
			desc.renderTarget.colorFormatCount	 = 1;
			desc.blend.attachmentCount			 = 1;
			desc.dynamicStates					 = states;
			desc.debugName						 = what;

			rhi::error buildError{};
			const rhi::graphics_pipeline_handle pipeline = device.create_graphics_pipeline(desc, buildError);
			EXPECT_TRUE(pipeline.is_valid()) << what << " was refused: " << (buildError.message != nullptr ? buildError.message : "no diagnostic");

			if (pipeline.is_valid())
			{
				AZO_DISCARD(device.destroy(pipeline, {}, &buildError));
			}
		};

		build({}, "a pipeline naming no dynamic state");
		build(rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eViewport) | rhi::dynamic_state::eScissor, "a pipeline naming viewport and scissor");

		AZO_DISCARD(device.destroy(layout, {}, &rhiError));
	}

	TEST(ShaderAbiAgreement, AShaderNumberingItsSetsElsewhereIsRefusedRatherThanBoundWrong)
	{
		constexpr const char * noPushConstant = R"SLANG(
struct WorkSet
{
    RWStructuredBuffer<float> values;
};

ParameterBlock<WorkSet> gWork;

[shader("compute")]
[numthreads(32, 1, 1)]
void computeMain(uint3 thread : SV_DispatchThreadID)
{
    gWork.values[thread.x] = 1.0;
}
)SLANG";

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested	 = "metal",
				.includeNull = false,
			},
		};
		if (backends.preferred_apis().empty())
		{
			GTEST_SKIP() << "this build has no Metal backend";
		}

		const rhi::result<rhi::unique_device> owner =
			rhi::device_builder().debug_name("shader_abi.setNumbering").graphics_queue().build(backends.registry(), backends.preferred_apis().first(1));
		if (!owner)
		{
			GTEST_SKIP() << "no Metal driver here";
		}

		rhi::device device			   = owner.value().get();
		const rhi::graphics_api_id api = device.get_graphics_api_id();
		if (api != rhi::metal_api::Id)
		{
			GTEST_SKIP() << "the preferred backend is not Metal";
		}

		const char * profile = "";
		rhi::shader_binary_format format{};
		const SlangCompileTarget target = target_for(api, profile, format);

		slang_session session;
		std::string error;
		ASSERT_TRUE(session.open(target, profile, error)) << error;

		azo::vector<std::uint8_t> code;
		if (!session.compile_entry_point(noPushConstant, "setNumbering", "computeMain", code, error))
		{
			GTEST_SKIP() << "this host has no Metal compiler for Slang to hand a metallib off to: " << error;
		}

		rhi::error rhiError{};
		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.stages	 = rhi::shader_stage::eCompute,
			},
		};

		const rhi::descriptor_set_layout_handle setLayout = device.create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "abi.setNumbering.set",
			},
			rhiError);
		ASSERT_TRUE(setLayout.is_valid());

		const azo::array setLayouts{ setLayout };
		const rhi::pipeline_layout_handle layout = device.create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets	   = setLayouts,
				.debugName = "abi.setNumbering.layout",
			},
			rhiError);
		ASSERT_TRUE(layout.is_valid());

		const rhi::shader_binary shader
		{
			.stage			 = rhi::shader_stage::eCompute,
			.format			 = format,
			.data			 = code.data(),
			.size			 = code.size(),
			.entryPoint		 = "computeMain",
			.threadgroupSize = {
				.x = 32,
				.y = 1,
				.z = 1,
			},
		};

		rhi::error buildError{};
		const rhi::compute_pipeline_handle pipeline = device.create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout	   = layout,
				.shader	   = shader,
				.debugName = "abi.setNumbering.pipeline",
			},
			buildError);

		EXPECT_FALSE(pipeline.is_valid()) << "a shader wanting its set at an index this layout never binds was accepted, which dispatches and reads zeros";
		EXPECT_TRUE(buildError.message != nullptr) << "the refusal carried no diagnostic";

		if (pipeline.is_valid())
		{
			AZO_DISCARD(device.destroy(pipeline, {}, &rhiError));
		}

		AZO_DISCARD(device.destroy(layout, {}, &rhiError));
		AZO_DISCARD(device.destroy(setLayout, {}, &rhiError));
	}

} // namespace

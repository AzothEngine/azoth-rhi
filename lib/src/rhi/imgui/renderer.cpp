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

#include "azoth/rhi/imgui/renderer.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/debug/bounds.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/bits.hpp"
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "imgui.h"

#include <cstddef>
#include <cstdint>

#ifdef AZOTH_RHI_IMGUI_HAVE_SPIRV
	#include "azoth/rhi/imgui/imgui_fragment_spirv.hpp"
	#include "azoth/rhi/imgui/imgui_vertex_spirv.hpp"
#endif

#ifdef AZOTH_RHI_IMGUI_HAVE_DXIL
	#include "azoth/rhi/imgui/imgui_fragment_dxil.hpp"
	#include "azoth/rhi/imgui/imgui_vertex_dxil.hpp"
#endif

#ifdef AZOTH_RHI_IMGUI_HAVE_METALLIB
	#include "azoth/rhi/imgui/imgui_fragment_metallib.hpp"
	#include "azoth/rhi/imgui/imgui_vertex_metallib.hpp"
#endif

#include <algorithm>
#include <cstring>
#include <utility>

namespace azo::rhi::imgui
{
	namespace
	{
		constexpr std::uint32_t TextureSet	   = 0;
		constexpr std::uint32_t ImageBinding   = 0;
		constexpr std::uint32_t SamplerBinding = 1;

		constexpr std::uint64_t FallbackCopyAlignment = 4;

		struct transform final
		{
			azo::array<float, 2> scale{};
			azo::array<float, 2> translate{};
			std::uint32_t srgbTarget = 0;
		};

		constexpr flags<shader_stage> TransformStages = flags(shader_stage::eVertex) | shader_stage::eFragment;

		[[nodiscard]] bool is_srgb(const rhi::format format) AZO_NOEXCEPT
		{
			switch (format)
			{
			case format::eRGBA8Srgb:
			case format::eBGRA8Srgb:
			case format::eBC1RGBASrgb:
			case format::eBC3Srgb:	   return true;
			default:				   return false;
			}
		}

		static_assert(sizeof(ImDrawIdx) == sizeof(std::uint16_t) || sizeof(ImDrawIdx) == sizeof(std::uint32_t),
			"Dear ImGui's index type has to be one of the two widths a draw can use");

		[[nodiscard]] ImTextureID pack_set(const descriptor_set_handle set) AZO_NOEXCEPT
		{
			return (static_cast<ImTextureID>(set.generation) << 32u) | static_cast<ImTextureID>(set.index + 1u);
		}

		[[nodiscard]] descriptor_set_handle unpack_set(const ImTextureID id) AZO_NOEXCEPT
		{
			if (id == ImTextureID_Invalid)
			{
				return {};
			}

			return descriptor_set_handle{
				.index		= static_cast<std::uint32_t>(id & 0xffffffffu) - 1u,
				.generation = static_cast<std::uint32_t>(id >> 32u),
			};
		}

		[[nodiscard]] azo::array<shader_binary, 2> shaders_for([[maybe_unused]] const graphics_api_id api) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.imgui.shadersFor");
			azo::array<shader_binary, 2> stages{};
			azo::at(stages, 0).stage = shader_stage::eVertex;
			azo::at(stages, 1).stage = shader_stage::eFragment;

#ifdef AZOTH_RHI_IMGUI_HAVE_SPIRV
			if (api == vulkan_api::Id)
			{
				azo::at(stages, 0).format = shader_binary_format::eSpirV;
				azo::at(stages, 0).data	  = shaders::ImguiVertexSpirv.data();
				azo::at(stages, 0).size	  = shaders::ImguiVertexSpirvSize;
				azo::at(stages, 1).format = shader_binary_format::eSpirV;
				azo::at(stages, 1).data	  = shaders::ImguiFragmentSpirv.data();
				azo::at(stages, 1).size	  = shaders::ImguiFragmentSpirvSize;

				azo::at(stages, 0).entryPoint = AZOTH_RHI_IMGUI_SPIRV_VERTEX_ENTRY;
				azo::at(stages, 1).entryPoint = AZOTH_RHI_IMGUI_SPIRV_FRAGMENT_ENTRY;
			}
#endif

#ifdef AZOTH_RHI_IMGUI_HAVE_DXIL
			if (api == d3d12_api::Id)
			{
				stages[0].format	 = shader_binary_format::eDxil;
				stages[0].data		 = shaders::ImguiVertexDxil.data();
				stages[0].size		 = shaders::ImguiVertexDxilSize;
				stages[1].format	 = shader_binary_format::eDxil;
				stages[1].data		 = shaders::ImguiFragmentDxil.data();
				stages[1].size		 = shaders::ImguiFragmentDxilSize;
				stages[0].entryPoint = AZOTH_RHI_IMGUI_DXIL_VERTEX_ENTRY;
				stages[1].entryPoint = AZOTH_RHI_IMGUI_DXIL_FRAGMENT_ENTRY;
			}
#endif

#ifdef AZOTH_RHI_IMGUI_HAVE_METALLIB
			if (is_metal_family(api))
			{
				azo::at(stages, 0).format = shader_binary_format::eBackendNative;
				azo::at(stages, 0).data	  = shaders::ImguiVertexMetallib.data();
				azo::at(stages, 0).size	  = shaders::ImguiVertexMetallibSize;
				azo::at(stages, 1).format = shader_binary_format::eBackendNative;
				azo::at(stages, 1).data	  = shaders::ImguiFragmentMetallib.data();
				azo::at(stages, 1).size	  = shaders::ImguiFragmentMetallibSize;

				azo::at(stages, 0).entryPoint = AZOTH_RHI_IMGUI_METALLIB_VERTEX_ENTRY;
				azo::at(stages, 1).entryPoint = AZOTH_RHI_IMGUI_METALLIB_FRAGMENT_ENTRY;
			}
#endif

			return stages;
		}
	} // namespace

	rhi::result<renderer> renderer::create(rhi::device & device, const renderer_desc & desc) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.create");

		if (!device.is_valid())
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the ImGui renderer needs a valid device",
			};
		}

		if (desc.arena == nullptr || !desc.arena->is_valid())
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the ImGui renderer needs a descriptor arena to allocate its sets from",
			};
		}

		if (desc.colorFormat == format::eUndefined)
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the ImGui renderer needs the format of the attachment it draws over",
			};
		}

		imgui::renderer renderer;
		renderer.m_device = device;
		renderer.m_arena  = desc.arena;
		renderer.m_frames.resize(std::max(desc.framesInFlight, 1u));

		const std::uint64_t reported = device.get_caps().optimalBufferCopyOffsetAlignment;
		renderer.m_copyAlignment	 = reported != 0 ? reported : FallbackCopyAlignment;
		renderer.m_srgbTarget		 = is_srgb(desc.colorFormat);

		rhi::error error{};
		if (!renderer.createPipeline(desc, error))
		{
			renderer.release();
			return error;
		}

		// NOLINTNEXTLINE(*-signed-bitwise): ImGui's flag enums are signed.
		ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

		return renderer;
	}

	renderer::renderer(renderer && other) AZO_NOEXCEPT
		: m_device(other.m_device),
		  m_arena(other.m_arena),
		  m_copyAlignment(other.m_copyAlignment),
		  m_srgbTarget(other.m_srgbTarget),
		  m_sampler(other.m_sampler),
		  m_setLayout(other.m_setLayout),
		  m_pipelineLayout(other.m_pipelineLayout),
		  m_pipeline(other.m_pipeline),
		  m_frames(std::move(other.m_frames)),
		  m_registered(std::move(other.m_registered)),
		  m_pending(std::move(other.m_pending))
	{
		other.clear();
	}

	renderer & renderer::operator=(renderer && other) AZO_NOEXCEPT
	{
		if (this != &other)
		{
			release();

			m_device		 = other.m_device;
			m_arena			 = other.m_arena;
			m_copyAlignment	 = other.m_copyAlignment;
			m_srgbTarget	 = other.m_srgbTarget;
			m_sampler		 = other.m_sampler;
			m_setLayout		 = other.m_setLayout;
			m_pipelineLayout = other.m_pipelineLayout;
			m_pipeline		 = other.m_pipeline;
			m_frames		 = std::move(other.m_frames);
			m_registered	 = std::move(other.m_registered);
			m_pending		 = std::move(other.m_pending);

			other.clear();
		}

		return *this;
	}

	renderer::~renderer()
	{
		release();
	}

	void renderer::clear() AZO_NOEXCEPT
	{
		m_device		 = {};
		m_arena			 = nullptr;
		m_copyAlignment	 = 1;
		m_srgbTarget	 = false;
		m_sampler		 = {};
		m_setLayout		 = {};
		m_pipelineLayout = {};
		m_pipeline		 = {};
		m_frames.clear();
		m_registered.clear();
		m_pending.clear();
	}

	void renderer::release() AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.release");

		if (!m_device.is_valid())
		{
			clear();
			return;
		}

		for (const renderer::texture & texture : m_registered)
		{
			if (texture.owned)
			{
				AZO_DISCARD(m_device.destroy(texture.view));
				AZO_DISCARD(m_device.destroy(texture.texture));
			}
		}

		for (const renderer::texture & texture : m_pending)
		{
			if (texture.owned)
			{
				AZO_DISCARD(m_device.destroy(texture.view));
				AZO_DISCARD(m_device.destroy(texture.texture));
			}
		}

		for (const renderer::frame & frame : m_frames)
		{
			if (frame.vertexData != nullptr)
			{
				AZO_DISCARD(m_device.unmap(frame.vertices));
			}

			if (frame.indexData != nullptr)
			{
				AZO_DISCARD(m_device.unmap(frame.indices));
			}

			if (frame.staging.data != nullptr)
			{
				AZO_DISCARD(m_device.unmap(frame.staging.buffer));
			}

			AZO_DISCARD(m_device.destroy(frame.vertices));
			AZO_DISCARD(m_device.destroy(frame.indices));
			AZO_DISCARD(m_device.destroy(frame.staging.buffer));
		}

		AZO_DISCARD(m_device.destroy(m_pipeline));
		AZO_DISCARD(m_device.destroy(m_pipelineLayout));
		AZO_DISCARD(m_device.destroy(m_setLayout));
		AZO_DISCARD(m_device.destroy(m_sampler));

		clear();
	}

	bool renderer::createPipeline(const renderer_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.createPipeline");

		const azo::array stages = shaders_for(m_device.get_graphics_api_id());
		if (azo::at(stages, 0).data == nullptr || azo::at(stages, 1).data == nullptr)
		{
			error = rhi::error{
				.code	 = error_code::eUnsupportedFeature,
				.message = "azoth::rhi-imgui was not compiled with a shader for this backend",
			};

			return false;
		}

		m_sampler = m_device.create_sampler(
			sampler_desc{
				.addressU  = address_mode::eClampToEdge,
				.addressV  = address_mode::eClampToEdge,
				.addressW  = address_mode::eClampToEdge,
				.debugName = desc.debugName,
			},
			error);

		const azo::array bindings
		{
			descriptor_binding{
				.binding = ImageBinding,
				.type	 = descriptor_type::eTextureSRV,
				.stages	 = shader_stage::eFragment,
			},
			descriptor_binding{
				.binding = SamplerBinding,
				.type	 = descriptor_type::eSampler,
				.stages	 = shader_stage::eFragment,
			},
		};

		m_setLayout = m_device.create_descriptor_set_layout(
			descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = desc.debugName,
			},
			error);

		const azo::array sets{ m_setLayout };
		const azo::array pushConstants
		{
			push_constant_range{
				.stages = TransformStages,
				.offset = 0,
				.size	= sizeof(transform),
			},
		};

		m_pipelineLayout = m_device.create_pipeline_layout(
			pipeline_layout_desc{
				.sets		   = sets,
				.pushConstants = pushConstants,
				.debugName	   = desc.debugName,
			},
			error);

		const azo::array vertexBindings
		{
			vertex_binding_desc{
				.binding = 0,
				.stride	 = sizeof(ImDrawVert),
			},
		};

		const azo::array vertexAttributes
		{
			vertex_attribute_desc{
				.location = 0,
				.binding  = 0,
				.format	  = format::eRG32Float,
				.offset	  = offsetof(ImDrawVert, pos),
			},
			vertex_attribute_desc{
				.location = 1,
				.binding  = 0,
				.format	  = format::eRG32Float,
				.offset	  = offsetof(ImDrawVert, uv),
			},
			vertex_attribute_desc{
				.location = 2,
				.binding  = 0,
				.format	  = format::eRGBA8UNorm,
				.offset	  = offsetof(ImDrawVert, col),
			},
		};

		const vertex_input_desc vertexInput
		{
			.bindings	= vertexBindings,
			.attributes = vertexAttributes,
		};

		blend_state_desc blend{};
		blend.attachmentCount		  = 1;
		azo::at(blend.attachments, 0) = color_blend_attachment_desc{
			.blendEnable		 = true,
			.srcColorBlendFactor = blend_factor::eSrcAlpha,
			.dstColorBlendFactor = blend_factor::eOneMinusSrcAlpha,
			.colorBlendOp		 = blend_op::eAdd,
			.srcAlphaBlendFactor = blend_factor::eOne,
			.dstAlphaBlendFactor = blend_factor::eOneMinusSrcAlpha,
			.alphaBlendOp		 = blend_op::eAdd,
		};

		render_target_desc renderTarget{};
		azo::at(renderTarget.colorFormats, 0) = desc.colorFormat;
		renderTarget.colorFormatCount		  = 1;

		m_pipeline = m_device.create_graphics_pipeline(
			graphics_pipeline_desc{
				.layout		  = m_pipelineLayout,
				.shaders	  = stages,
				.vertexInput  = &vertexInput,
				.raster		  = { .cullMode = cull_mode::eNone },
				.depthStencil = {
					.depthTestEnable  = false,
					.depthWriteEnable = false,
				},
				.blend		   = blend,
				.renderTarget  = renderTarget,
				.pipelineCache = desc.cache,
				.dynamicStates = flags(dynamic_state::eViewport) | dynamic_state::eScissor,
				.debugName	   = desc.debugName,
			},
			error);

		return m_sampler.is_valid() && m_setLayout.is_valid() && m_pipelineLayout.is_valid() && m_pipeline.is_valid();
	}

	descriptor_set_handle renderer::allocateSet(const texture_view_handle view, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.allocateSet");
		const descriptor_set_handle set = m_arena->allocate(descriptor_set_alloc_desc{ .layout = m_setLayout }, error);
		if (!set.is_valid())
		{
			return {};
		}

		const azo::array textureWrites
		{
			descriptor_write_texture{
				.set	 = set,
				.binding = ImageBinding,
				.type	 = descriptor_type::eTextureSRV,
				.view	 = view,
			},
		};

		const azo::array samplerWrites
		{
			descriptor_write_sampler{
				.set	 = set,
				.binding = SamplerBinding,
				.sampler = m_sampler,
			},
		};

		if (!m_device.update_descriptors(std::span{ textureWrites }, error) || !m_device.update_descriptors(std::span{ samplerWrites }, error))
		{
			return {};
		}

		return set;
	}

	ImTextureID renderer::register_texture(const texture_view_handle view, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.registerTexture");

		error = {};

		if (!view.is_valid() || !is_valid())
		{
			error = rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "register_texture needs a valid view and a created renderer",
			};

			return ImTextureID_Invalid;
		}

		const auto found = std::ranges::find(m_registered, view, &texture::view);
		if (found != m_registered.end())
		{
			return pack_set(found->set);
		}

		const descriptor_set_handle set = allocateSet(view, error);
		if (!set.is_valid())
		{
			return ImTextureID_Invalid;
		}

		m_registered.push_back(texture{
			.view  = view,
			.set   = set,
			.owned = false,
		});

		return pack_set(set);
	}

	void renderer::unregister_texture(const ImTextureID id) AZO_NOEXCEPT
	{
		const descriptor_set_handle set = unpack_set(id);

		const auto found = std::ranges::find(m_registered, set, &texture::set);
		if (found == m_registered.end())
		{
			return;
		}

		m_pending.push_back(*found);
		m_registered.erase(found);
	}

	bool renderer::is_valid() const AZO_NOEXCEPT
	{
		return m_pipeline.is_valid();
	}

	bool renderer::retire(const retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.retire");

		error = {};

		if (!m_device.is_valid())
		{
			return true;
		}

		const destroy_desc destroy
		{
			.policy	   = destroy_policy::eDeferUntilSafe,
			.safeAfter = safeAfter,
		};

		bool ok = true;
		for (const renderer::texture & texture : m_pending)
		{
			if (texture.owned)
			{
				ok = m_device.destroy(texture.view, destroy, &error) && ok;
				ok = m_device.destroy(texture.texture, destroy, &error) && ok;
			}
		}

		m_pending.clear();

		return ok;
	}

	std::uint8_t * renderer::stageBytes(const std::uint32_t frameSlot, const std::uint64_t bytes, std::uint64_t & outOffset, rhi::error & error) AZO_NOEXCEPT
	{
		renderer::staging & staging = azo::at(m_frames, frameSlot % m_frames.size()).staging;

		const std::uint64_t offset = align_up(staging.used, m_copyAlignment);
		if (offset > staging.size || bytes > staging.size - offset)
		{
			error = rhi::error{
				.code	 = error_code::eOutOfDeviceMemory,
				.message = "the ImGui staging buffer was sized for less than this frame asked for",
			};

			return nullptr;
		}

		staging.used = offset + bytes;
		outOffset	 = offset;

		return staging.data + offset; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
	}

	bool renderer::update_textures(command_list & list, const ImDrawData & drawData, const std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.updateTextures");
		AZO_RHI_PROFILE_GPU_ZONE(list, "rhi.imgui.updateTextures");

		error = {};

		if (!is_valid())
		{
			error = rhi::error{
				.code	 = error_code::eInvalidState,
				.message = "update_textures on a renderer that was never created",
			};

			return false;
		}

		if (drawData.Textures == nullptr)
		{
			return true;
		}

		std::uint64_t required = 0;
		for (const ImTextureData * data : *drawData.Textures)
		{
			if (data->Status == ImTextureStatus_WantCreate)
			{
				required = align_up(required, m_copyAlignment) + (static_cast<std::uint64_t>(data->Width) * data->Height * data->BytesPerPixel);
			}
			else if (data->Status == ImTextureStatus_WantUpdates)
			{
				const ImTextureRect & box = data->UpdateRect;
				required				  = align_up(required, m_copyAlignment) + (static_cast<std::uint64_t>(box.w) * box.h * data->BytesPerPixel);
			}
		}

		renderer::frame & frame = azo::at(m_frames, frameSlot % m_frames.size());
		frame.staging.used		= 0;

		if (required > frame.staging.size)
		{
			if (frame.staging.data != nullptr)
			{
				AZO_DISCARD(m_device.unmap(frame.staging.buffer));
			}

			AZO_DISCARD(m_device.destroy(frame.staging.buffer));
			frame.staging = staging{};

			const std::uint64_t want = required + (required / 2);

			frame.staging.buffer = m_device.create_buffer(
				buffer_desc{
					.size	   = want,
					.usage	   = buffer_usage::eCopySrc,
					.memory	   = memory_usage::eCpuToGpu,
					.debugName = "imgui.textureStaging",
				},
				error);

			const mapped_memory mapped =
				frame.staging.buffer.is_valid() ? m_device.map(frame.staging.buffer, map_desc{ .mode = map_mode::eWrite }, error) : mapped_memory{};

			if (mapped.data == nullptr)
			{
				return false;
			}

			frame.staging.data = static_cast<std::uint8_t *>(mapped.data);
			frame.staging.size = want;
		}

		for (ImTextureData * data : *drawData.Textures)
		{
			bool ok = true;
			switch (data->Status)
			{
			case ImTextureStatus_WantCreate:  ok = createTexture(list, *data, frameSlot, error); break;
			case ImTextureStatus_WantUpdates: ok = updateTexture(list, *data, frameSlot, error); break;
			case ImTextureStatus_WantDestroy: destroyTexture(*data); break;
			case ImTextureStatus_OK:
			case ImTextureStatus_Destroyed:	  break;
			}

			if (!ok)
			{
				return false;
			}
		}

		return true;
	}

	bool renderer::createTexture(command_list & list, ImTextureData & data, const std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.createTexture");
		const auto width  = static_cast<std::uint32_t>(data.Width);
		const auto height = static_cast<std::uint32_t>(data.Height);

		renderer::texture texture{ .owned = true };

		texture.texture = m_device.create_texture(
			texture_desc{
				.format	   = format::eRGBA8UNorm,
				.width	   = width,
				.height	   = height,
				.usage	   = flags(texture_usage::eSampled) | texture_usage::eCopyDst,
				.debugName = "imgui.texture",
			},
			error);

		texture.view = m_device.create_texture_view(texture.texture, texture_view_desc{ .debugName = "imgui.textureView" }, error);
		if (!texture.texture.is_valid() || !texture.view.is_valid())
		{
			AZO_DISCARD(m_device.destroy(texture.view));
			AZO_DISCARD(m_device.destroy(texture.texture));
			return false;
		}

		texture.set = allocateSet(texture.view, error);
		if (!texture.set.is_valid())
		{
			AZO_DISCARD(m_device.destroy(texture.view));
			AZO_DISCARD(m_device.destroy(texture.texture));
			return false;
		}

		const std::uint64_t bytes = static_cast<std::uint64_t>(width) * height * 4;

		std::uint64_t offset  = 0;
		std::uint8_t * staged = stageBytes(frameSlot, bytes, offset, error);
		if (staged == nullptr)
		{
			AZO_DISCARD(m_device.destroy(texture.view));
			AZO_DISCARD(m_device.destroy(texture.texture));
			return false;
		}

		if (data.Format == ImTextureFormat_RGBA32)
		{
			std::memcpy(staged, data.GetPixels(), bytes);
		}
		else
		{
			const auto * source = static_cast<const std::uint8_t *>(data.GetPixels());
			for (std::uint64_t texel = 0; texel < static_cast<std::uint64_t>(width) * height; ++texel)
			{
				azo::unchecked_access(staged, (texel * 4) + 0) = 0xff;
				azo::unchecked_access(staged, (texel * 4) + 1) = 0xff;
				azo::unchecked_access(staged, (texel * 4) + 2) = 0xff;
				azo::unchecked_access(staged, (texel * 4) + 3) = azo::unchecked_access(source, texel);
			}
		}

		const azo::array toCopyDst
		{
			texture_barrier{
				.texture = texture.texture,
				.before	 = { .use = resource_use::eDiscard },
				.after	 = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
			},
		};

		const azo::array toSample
		{
			texture_barrier{
				.texture = texture.texture,
				.before	 = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
				.after = {
					.use	= resource_use::eSampledRead,
					.stages = stage::eFragmentShading,
				},
			},
		};

		const azo::array regions
		{
			buffer_texture_copy{
				.bufferOffset  = offset,
				.textureExtent = {
					.width	= width,
					.height = height,
				},
			},
		};

		if (!list.barriers(barrier_batch{ .textures = toCopyDst }, error) ||
			!list.copy_buffer_to_texture(texture.texture, azo::at(m_frames, frameSlot % m_frames.size()).staging.buffer, regions, error) ||
			!list.barriers(barrier_batch{ .textures = toSample }, error))
		{
			AZO_DISCARD(m_device.destroy(texture.view));
			AZO_DISCARD(m_device.destroy(texture.texture));
			return false;
		}

		data.SetTexID(pack_set(texture.set));
		data.SetStatus(ImTextureStatus_OK);

		m_registered.push_back(texture);

		return true;
	}

	bool renderer::updateTexture(command_list & list, ImTextureData & data, const std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.updateTexture");
		const descriptor_set_handle set = unpack_set(data.GetTexID());

		const auto found = std::ranges::find(m_registered, set, &texture::set);
		if (found == m_registered.end())
		{
			data.SetStatus(ImTextureStatus_WantCreate);
			return true;
		}

		const ImTextureRect & box = data.UpdateRect;
		if (box.w == 0 || box.h == 0)
		{
			data.SetStatus(ImTextureStatus_OK);
			return true;
		}

		const std::uint64_t bytes = static_cast<std::uint64_t>(box.w) * box.h * 4;

		std::uint64_t offset  = 0;
		std::uint8_t * staged = stageBytes(frameSlot, bytes, offset, error);
		if (staged == nullptr)
		{
			return false;
		}

		for (unsigned short row = 0; row < box.h; ++row)
		{
			const auto * source	  = static_cast<const std::uint8_t *>(data.GetPixelsAt(box.x, box.y + row));
			std::uint8_t * target = staged + (static_cast<std::uint64_t>(row) * box.w * 4); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)

			if (data.Format == ImTextureFormat_RGBA32)
			{
				std::memcpy(target, source, static_cast<std::uint64_t>(box.w) * 4);
			}
			else
			{
				for (unsigned short column = 0; column < box.w; ++column)
				{
					const std::size_t texel = static_cast<std::size_t>(column) * 4;

					azo::unchecked_access(target, texel + 0) = 0xff;
					azo::unchecked_access(target, texel + 1) = 0xff;
					azo::unchecked_access(target, texel + 2) = 0xff;
					azo::unchecked_access(target, texel + 3) = azo::unchecked_access(source, column);
				}
			}
		}

		const azo::array toCopyDst
		{
			texture_barrier{
				.texture = found->texture,
				.before	 = {
					.use	= resource_use::eSampledRead,
					.stages = stage::eFragmentShading,
				},
				.after = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
			},
		};

		const azo::array toSample
		{
			texture_barrier{
				.texture = found->texture,
				.before	 = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
				.after = {
					.use	= resource_use::eSampledRead,
					.stages = stage::eFragmentShading,
				},
			},
		};

		const azo::array regions
		{
			buffer_texture_copy{
				.bufferOffset  = offset,
				.textureOffset = {
					.x = box.x,
					.y = box.y,
				},
				.textureExtent = {
					.width	= box.w,
					.height = box.h,
				},
			},
		};

		if (!list.barriers(barrier_batch{ .textures = toCopyDst }, error) ||
			!list.copy_buffer_to_texture(found->texture, azo::at(m_frames, frameSlot % m_frames.size()).staging.buffer, regions, error) ||
			!list.barriers(barrier_batch{ .textures = toSample }, error))
		{
			return false;
		}

		data.SetStatus(ImTextureStatus_OK);

		return true;
	}

	void renderer::destroyTexture(ImTextureData & data) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.destroyTexture");
		const descriptor_set_handle set = unpack_set(data.GetTexID());

		if (const auto found = std::ranges::find(m_registered, set, &texture::set); found != m_registered.end())
		{
			m_pending.push_back(*found);
			m_registered.erase(found);
		}

		data.SetTexID(ImTextureID_Invalid);
		data.SetStatus(ImTextureStatus_Destroyed);
	}

	bool renderer::reserveGeometry(const std::uint32_t frameSlot, const std::uint64_t vertexBytes, const std::uint64_t indexBytes, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.reserveGeometry");

		renderer::frame & frame = azo::at(m_frames, frameSlot % m_frames.size());
		if (frame.vertexBytes >= vertexBytes && frame.indexBytes >= indexBytes)
		{
			return true;
		}

		const std::uint64_t wantVertices = std::max(vertexBytes + (vertexBytes / 2), frame.vertexBytes);
		const std::uint64_t wantIndices	 = std::max(indexBytes + (indexBytes / 2), frame.indexBytes);

		if (frame.vertexData != nullptr)
		{
			AZO_DISCARD(m_device.unmap(frame.vertices));
		}

		if (frame.indexData != nullptr)
		{
			AZO_DISCARD(m_device.unmap(frame.indices));
		}

		AZO_DISCARD(m_device.destroy(frame.vertices));
		AZO_DISCARD(m_device.destroy(frame.indices));

		frame.vertices	 = {};
		frame.indices	 = {};
		frame.vertexData = nullptr;
		frame.indexData	 = nullptr;

		frame.vertices = m_device.create_buffer(
			buffer_desc{
				.size	   = wantVertices,
				.stride	   = sizeof(ImDrawVert),
				.usage	   = buffer_usage::eVertex,
				.memory	   = memory_usage::eCpuToGpu,
				.debugName = "imgui.vertices",
			},
			error);

		frame.indices = m_device.create_buffer(
			buffer_desc{
				.size	   = wantIndices,
				.stride	   = sizeof(ImDrawIdx),
				.usage	   = buffer_usage::eIndex,
				.memory	   = memory_usage::eCpuToGpu,
				.debugName = "imgui.indices",
			},
			error);

		const mapped_memory vertexMap = frame.vertices.is_valid() ? m_device.map(frame.vertices, map_desc{ .mode = map_mode::eWrite }, error) : mapped_memory{};
		const mapped_memory indexMap  = frame.indices.is_valid() ? m_device.map(frame.indices, map_desc{ .mode = map_mode::eWrite }, error) : mapped_memory{};

		if (vertexMap.data == nullptr || indexMap.data == nullptr)
		{
			return false;
		}

		frame.vertexData  = static_cast<std::uint8_t *>(vertexMap.data);
		frame.indexData	  = static_cast<std::uint8_t *>(indexMap.data);
		frame.vertexBytes = wantVertices;
		frame.indexBytes  = wantIndices;

		return true;
	}

	bool renderer::record(command_list & list, const ImDrawData & drawData, const std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.imgui.record");
		AZO_RHI_PROFILE_GPU_ZONE(list, "rhi.imgui.record");

		error = {};

		if (!is_valid())
		{
			error = rhi::error{
				.code	 = error_code::eInvalidState,
				.message = "record on a renderer that was never created",
			};

			return false;
		}

		const int targetWidth  = static_cast<int>(drawData.DisplaySize.x * drawData.FramebufferScale.x);
		const int targetHeight = static_cast<int>(drawData.DisplaySize.y * drawData.FramebufferScale.y);
		if (targetWidth <= 0 || targetHeight <= 0 || drawData.TotalVtxCount == 0)
		{
			return true;
		}

		const auto vertexBytes = static_cast<std::uint64_t>(drawData.TotalVtxCount) * sizeof(ImDrawVert);
		const auto indexBytes  = static_cast<std::uint64_t>(drawData.TotalIdxCount) * sizeof(ImDrawIdx);

		if (!reserveGeometry(frameSlot, vertexBytes, indexBytes, error))
		{
			return false;
		}

		renderer::frame & frame = azo::at(m_frames, frameSlot % m_frames.size());

		std::uint64_t vertexOffset = 0;
		std::uint64_t indexOffset  = 0;
		for (const ImDrawList * cmdList : drawData.CmdLists)
		{
			const auto listVertexBytes = static_cast<std::uint64_t>(cmdList->VtxBuffer.Size) * sizeof(ImDrawVert);
			const auto listIndexBytes  = static_cast<std::uint64_t>(cmdList->IdxBuffer.Size) * sizeof(ImDrawIdx);

			// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
			std::memcpy(frame.vertexData + vertexOffset, cmdList->VtxBuffer.Data, listVertexBytes);
			std::memcpy(frame.indexData + indexOffset, cmdList->IdxBuffer.Data, listIndexBytes);
			// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)

			vertexOffset += listVertexBytes;
			indexOffset += listIndexBytes;
		}

		const float scaleX = 2.0f / drawData.DisplaySize.x;
		const float scaleY = 2.0f / drawData.DisplaySize.y;

		const imgui::transform transform
		{
			.scale		= { scaleX, -scaleY },
			.translate	= { -1.0f - (drawData.DisplayPos.x * scaleX), 1.0f + (drawData.DisplayPos.y * scaleY) },
			.srgbTarget = m_srgbTarget ? 1u : 0u,
		};

		const rhi::viewport viewport
		{
			.width	= static_cast<float>(targetWidth),
			.height = static_cast<float>(targetHeight),
		};

		bool recorded = list.set_graphics_pipeline(m_pipeline, error) && list.set_viewport(viewport, error) &&
						list.push_constants(m_pipelineLayout, TransformStages, 0, sizeof(transform), &transform, error) &&
						list.set_vertex_buffer(0, frame.vertices, 0, error) &&
						list.set_index_buffer(frame.indices, 0, sizeof(ImDrawIdx) == sizeof(std::uint32_t), error);

		descriptor_set_handle bound{};

		std::int32_t vertexBase = 0;
		std::uint32_t indexBase = 0;
		for (const ImDrawList * cmdList : drawData.CmdLists)
		{
			for (const ImDrawCmd & command : cmdList->CmdBuffer)
			{
				if (!recorded)
				{
					break;
				}

				if (command.UserCallback != nullptr)
				{
					continue;
				}

				const float left   = (command.ClipRect.x - drawData.DisplayPos.x) * drawData.FramebufferScale.x;
				const float top	   = (command.ClipRect.y - drawData.DisplayPos.y) * drawData.FramebufferScale.y;
				const float right  = (command.ClipRect.z - drawData.DisplayPos.x) * drawData.FramebufferScale.x;
				const float bottom = (command.ClipRect.w - drawData.DisplayPos.y) * drawData.FramebufferScale.y;

				const auto clipX	  = static_cast<std::int32_t>(std::clamp(left, 0.0f, static_cast<float>(targetWidth)));
				const auto clipY	  = static_cast<std::int32_t>(std::clamp(top, 0.0f, static_cast<float>(targetHeight)));
				const auto clipRight  = static_cast<std::int32_t>(std::clamp(right, 0.0f, static_cast<float>(targetWidth)));
				const auto clipBottom = static_cast<std::int32_t>(std::clamp(bottom, 0.0f, static_cast<float>(targetHeight)));

				if (clipRight <= clipX || clipBottom <= clipY)
				{
					continue;
				}

				if (const descriptor_set_handle set = unpack_set(command.GetTexID()); set.is_valid() && set != bound)
				{
					recorded = list.bind_descriptor_set(m_pipelineLayout, TextureSet, set, {}, error);
					bound	 = set;
				}

				const rect_2d scissor
				{
					.x		= clipX,
					.y		= clipY,
					.width	= static_cast<std::uint32_t>(clipRight - clipX),
					.height = static_cast<std::uint32_t>(clipBottom - clipY),
				};

				recorded =
					recorded && list.set_scissor(scissor, error) &&
					list.draw_indexed(command.ElemCount, 1, indexBase + command.IdxOffset, vertexBase + static_cast<std::int32_t>(command.VtxOffset), 0, error);
			}

			vertexBase += cmdList->VtxBuffer.Size;
			indexBase += static_cast<std::uint32_t>(cmdList->IdxBuffer.Size);
		}

		return recorded;
	}
} // namespace azo::rhi::imgui

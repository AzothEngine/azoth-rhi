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

#include "azoth/rhi/utils/resampler.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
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
#include "azoth/core/stl/array.hpp"

#include <cstdint>
#include <span>

#ifdef AZOTH_RHI_UTILS_HAVE_SPIRV
	#include "azoth/rhi/utils/resample_spirv.hpp"
#endif
#ifdef AZOTH_RHI_UTILS_HAVE_DXIL
	#include "azoth/rhi/utils/resample_dxil.hpp"
#endif
#ifdef AZOTH_RHI_UTILS_HAVE_METALLIB
	#include "azoth/rhi/utils/resample_metallib.hpp"
#endif

#include <utility>

namespace azo::rhi::utils
{
	namespace
	{
		constexpr std::uint32_t GroupSize = 8;

		constexpr std::uint32_t SourceBinding	   = 0;
		constexpr std::uint32_t SamplerBinding	   = 1;
		constexpr std::uint32_t DestinationBinding = 2;

		struct constants final
		{
			std::uint32_t dstWidth	 = 0;
			std::uint32_t dstHeight	 = 0;
			std::uint32_t layers	 = 1;
			std::uint32_t encodeSrgb = 0;
		};

		bool fail(rhi::error & error, const error_code code, const char * message) AZO_NOEXCEPT
		{
			error = rhi::error{
				.code	 = code,
				.message = message,
			};

			return false;
		}

		[[nodiscard]] std::uint32_t group_count(const std::uint32_t extent) AZO_NOEXCEPT
		{
			return ((extent + GroupSize) - 1) / GroupSize;
		}

		[[nodiscard]] rhi::format storage_twin_of(const rhi::format format) AZO_NOEXCEPT
		{
			switch (format)
			{
			case format::eRGBA8Srgb: return format::eRGBA8UNorm;
			case format::eBGRA8Srgb: return format::eBGRA8UNorm;
			default:				 return format::eUndefined;
			}
		}

		[[nodiscard]] bool is_srgb(const rhi::format format) AZO_NOEXCEPT
		{
			return storage_twin_of(format) != format::eUndefined;
		}

		[[nodiscard]] shader_binary shader_for(const graphics_api_id api) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.resampler.shaderFor");

			shader_binary binary{};
			binary.stage = shader_stage::eCompute;

			binary.threadgroupSize = {
				.x = GroupSize,
				.y = GroupSize,
				.z = 1,
			};

#ifdef AZOTH_RHI_UTILS_HAVE_SPIRV
			if (api == vulkan_api::Id)
			{
				binary.format	  = shader_binary_format::eSpirV;
				binary.data		  = shaders::ResampleSpirv.data();
				binary.size		  = shaders::ResampleSpirvSize;
				binary.entryPoint = "main";
				return binary;
			}
#endif
#ifdef AZOTH_RHI_UTILS_HAVE_DXIL
			if (api == d3d12_api::Id)
			{
				binary.format	  = shader_binary_format::eDxil;
				binary.data		  = shaders::ResampleDxil.data();
				binary.size		  = shaders::ResampleDxilSize;
				binary.entryPoint = "main";
				return binary;
			}
#endif
#ifdef AZOTH_RHI_UTILS_HAVE_METALLIB
			if (is_metal_family(api))
			{
				binary.format	  = shader_binary_format::eBackendNative;
				binary.data		  = shaders::ResampleMetallib.data();
				binary.size		  = shaders::ResampleMetallibSize;
				binary.entryPoint = "resampleMain";
				return binary;
			}
#endif
			AZO_DISCARD(api);
			return binary;
		}

		constexpr resource_state Sampled
		{
			.use	= resource_use::eSampledRead,
			.stages = stage::eCompute,
		};
		constexpr resource_state Written
		{
			.use	= resource_use::eStorageWrite,
			.stages = stage::eCompute,
		};

		constexpr resource_state Readable
		{
			.use	= resource_use::eSampledRead,
			.stages = stage::eFragmentShading,
		};
	} // namespace

	rhi::result<resampler> resampler::create(rhi::device & device, const resampler_desc & desc) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.resampler.create");

		if (desc.arena == nullptr || !desc.arena->is_valid())
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "a Resampler needs a descriptor arena to allocate its sets from",
			};
		}

		const shader_binary shader = shader_for(device.get_graphics_api_id());
		if (shader.data == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedFeature,
				.message = "this build of the rhi resampler carries no resample shader for the backend that came up",
			};
		}

		utils::resampler resampler;
		resampler.m_device = device;
		resampler.m_arena  = desc.arena;

		rhi::error error{};

		constexpr azo::array bindings
		{
			descriptor_binding{
				.binding = SourceBinding,
				.type	 = descriptor_type::eTextureSRV,
				.stages	 = shader_stage::eCompute,
			},
			descriptor_binding{
				.binding = SamplerBinding,
				.type	 = descriptor_type::eSampler,
				.stages	 = shader_stage::eCompute,
			},
			descriptor_binding{
				.binding = DestinationBinding,
				.type	 = descriptor_type::eTextureUAV,
				.stages	 = shader_stage::eCompute,
			},
		};

		resampler.m_setLayout = device.create_descriptor_set_layout(
			descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.utils.resample.set",
			},
			error);
		if (!resampler.m_setLayout.is_valid())
		{
			return error;
		}

		constexpr azo::array pushConstants
		{
			push_constant_range{
				.stages = shader_stage::eCompute,
				.size	= sizeof(constants),
			},
		};
		const azo::array setLayouts{ resampler.m_setLayout };

		resampler.m_layout = device.create_pipeline_layout(
			pipeline_layout_desc{
				.sets		   = setLayouts,
				.pushConstants = pushConstants,
				.debugName	   = "azoth.rhi.utils.resample.layout",
			},
			error);
		if (!resampler.m_layout.is_valid())
		{
			return error;
		}

		resampler.m_sampler = device.create_sampler(
			sampler_desc{
				.magFilter = filter::eLinear,
				.minFilter = filter::eLinear,
				.addressU  = address_mode::eClampToEdge,
				.addressV  = address_mode::eClampToEdge,
				.addressW  = address_mode::eClampToEdge,
				.debugName = "azoth.rhi.utils.resample.sampler",
			},
			error);
		if (!resampler.m_sampler.is_valid())
		{
			return error;
		}

		resampler.m_pipeline = device.create_compute_pipeline(
			compute_pipeline_desc{
				.layout		   = resampler.m_layout,
				.shader		   = shader,
				.pipelineCache = desc.cache,
				.debugName	   = desc.debugName != nullptr ? desc.debugName : "azoth.rhi.utils.resample.pipeline",
			},
			error);
		if (!resampler.m_pipeline.is_valid())
		{
			return error;
		}

		return resampler;
	}

	resampler::resampler(resampler && other) AZO_NOEXCEPT
		: m_device(other.m_device),
		  m_arena(other.m_arena),
		  m_pipeline(other.m_pipeline),
		  m_layout(other.m_layout),
		  m_setLayout(other.m_setLayout),
		  m_sampler(other.m_sampler),
		  m_transients(std::move(other.m_transients))
	{
		other.m_device	  = device{};
		other.m_arena	  = nullptr;
		other.m_pipeline  = {};
		other.m_layout	  = {};
		other.m_setLayout = {};
		other.m_sampler	  = {};
	}

	resampler & resampler::operator=(resampler && other) AZO_NOEXCEPT
	{
		if (this != &other)
		{
			this->~resampler();
			new (this) resampler(std::move(other));
		}

		return *this;
	}

	resampler::~resampler()
	{
		if (!m_device.is_valid())
		{
			return;
		}

		rhi::error error{};
		AZO_DISCARD(retire(retire_point{}, error));

		AZO_DISCARD(m_device.destroy(m_pipeline));
		AZO_DISCARD(m_device.destroy(m_layout));
		AZO_DISCARD(m_device.destroy(m_setLayout));
		AZO_DISCARD(m_device.destroy(m_sampler));
	}

	bool resampler::is_valid() const AZO_NOEXCEPT
	{
		return m_device.is_valid() && m_pipeline.is_valid();
	}

	bool resampler::retire(const retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.resampler.retire");

		const destroy_desc destroyDesc = safeAfter.timeline.is_valid() ? destroy_desc{
			.policy	   = destroy_policy::eDeferUntilSafe,
			.safeAfter = safeAfter,
		}
																	   : destroy_desc{};

		bool ok = true;
		for (const resampler::transient & transient : m_transients)
		{
			ok = m_device.destroy(transient.destination, destroyDesc, &error) && ok;
			ok = m_device.destroy(transient.source, destroyDesc, &error) && ok;
		}

		m_transients.clear();

		return ok;
	}

	bool resampler::generate_mips(command_list & list, const texture_handle texture, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.resampler.generateMips");
		AZO_RHI_PROFILE_GPU_ZONE(list, "rhi.resampler.generateMips");

		if (!is_valid())
		{
			return fail(error, error_code::eInvalidState, "generate_mips called on a Resampler that was never created");
		}

		texture_info info{};
		if (!m_device.get_texture_info(texture, info, error))
		{
			return false;
		}

		if (info.desc.mipLevels <= 1)
		{
			const azo::array only
			{
				texture_barrier{
					.texture = texture,
					.before	 = {
						.use	= resource_use::eCopyDst,
						.stages = stage::eCopy,
					},
					.after = Readable,
					.range = {
						.baseMip	= 0,
						.mipCount	= 1,
						.layerCount = info.desc.arrayLayers,
					},
				},
			};

			return list.barriers(barrier_batch{ .textures = only }, error);
		}

		const format_support support = m_device.get_format_support(info.desc.format);
		const bool hardware			 = m_device.get_caps().supportsScaledBlit && support.blitSrc && support.blitDst;

		const azo::array entry
		{
			texture_barrier{
				.texture = texture,
				.before	 = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
				.after = hardware ? resource_state{
										.use	= resource_use::eCopySrc,
										.stages = stage::eCopy,
									}
								  : Sampled,
				.range = {
					.baseMip	= 0,
					.mipCount	= 1,
					.layerCount = info.desc.arrayLayers,
				},
			},
		};

		if (!list.barriers(barrier_batch{ .textures = entry }, error))
		{
			return false;
		}

		if (hardware)
		{
			if (!list.generate_mips(texture, error))
			{
				return false;
			}
		}
		else
		{
			for (std::uint32_t mip = 1; mip < info.desc.mipLevels; ++mip)
			{
				if (!resampleLevel(list, texture, info, mip, error))
				{
					return false;
				}
			}
		}

		const std::uint32_t last	   = info.desc.mipLevels - 1;
		const resource_state above	   = hardware ? resource_state{
			.use	= resource_use::eCopySrc,
			.stages = stage::eCopy,
		}
												  : Sampled;

		const resource_state lastState = hardware ? resource_state{
			.use	= resource_use::eCopySrc,
			.stages = stage::eCopy,
		}
												  : Written;

		const azo::array exit
		{
			texture_barrier{
				.texture = texture,
				.before	 = above,
				.after	 = Readable,
				.range	 = {
					.baseMip	= 0,
					.mipCount	= last,
					.layerCount = info.desc.arrayLayers,
				},
			},
			texture_barrier{
				.texture = texture,
				.before	 = lastState,
				.after	 = Readable,
				.range	 = {
					.baseMip	= last,
					.mipCount	= 1,
					.layerCount = info.desc.arrayLayers,
				},
			},
		};

		return list.barriers(barrier_batch{ .textures = exit }, error);
	}

	bool resampler::resampleLevel(
		command_list & list, const texture_handle texture, const texture_info & info, const std::uint32_t dstMip, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.resampler.resampleLevel");
		const bool srgb				  = is_srgb(info.desc.format);
		const rhi::format storageForm = srgb ? storage_twin_of(info.desc.format) : info.desc.format;
		const std::uint32_t layers	  = info.desc.arrayLayers;

		if (srgb && !info.desc.allowFormatViews)
		{
			return fail(error,
				error_code::eInvalidArgument,
				"resampling an sRGB texture through compute needs texture_desc::allowFormatViews, no API permitting an sRGB storage image");
		}

		if (!info.desc.usage.contains(texture_usage::eStorage))
		{
			return fail(error, error_code::eInvalidArgument, "the compute resample path needs texture_usage::eStorage on the texture it writes");
		}

		if (!info.desc.usage.contains(texture_usage::eSampled))
		{
			return fail(error, error_code::eInvalidArgument, "the compute resample path needs texture_usage::eSampled on the texture it reads");
		}

		const texture_view_handle source = m_device.create_texture_view(texture,
			texture_view_desc{
				.type  = texture_view_type::eTex2DArray,
				.range = {
					.baseMip	= dstMip - 1,
					.mipCount	= 1,
					.layerCount = layers,
				},
				.usage	   = flags<texture_usage>(texture_usage::eSampled),
				.debugName = "azoth.rhi.utils.resample.source",
			},
			error);

		const texture_view_handle destination = m_device.create_texture_view(texture,
			texture_view_desc{
				.type	= texture_view_type::eTex2DArray,
				.format = storageForm,
				.range	= {
					.baseMip	= dstMip,
					.mipCount	= 1,
					.layerCount = layers,
				},
				.usage	   = flags<texture_usage>(texture_usage::eStorage),
				.debugName = "azoth.rhi.utils.resample.destination",
			},
			error);

		if (!source.is_valid() || !destination.is_valid())
		{
			return false;
		}

		m_transients.push_back(transient{
			.source		 = source,
			.destination = destination,
		});

		const descriptor_set_handle set = m_arena->allocate(
			descriptor_set_alloc_desc{
				.layout	   = m_setLayout,
				.debugName = "azoth.rhi.utils.resample",
			},
			error);
		if (!set.is_valid())
		{
			return false;
		}

		const azo::array sources
		{
			descriptor_write_texture{
				.set	 = set,
				.binding = SourceBinding,
				.type	 = descriptor_type::eTextureSRV,
				.view	 = source,
				.sampler = m_sampler,
			},
		};

		const azo::array destinations
		{
			descriptor_write_texture{
				.set		 = set,
				.binding	 = DestinationBinding,
				.type		 = descriptor_type::eTextureUAV,
				.view		 = destination,
				.sampler	 = m_sampler,
				.expectedUse = resource_use::eStorageWrite,
			},
		};

		const azo::array samplers
		{
			descriptor_write_sampler{
				.set	 = set,
				.binding = SamplerBinding,
				.sampler = m_sampler,
			},
		};

		if (!m_device.update_descriptors(std::span(sources), error) || !m_device.update_descriptors(std::span(destinations), error) ||
			!m_device.update_descriptors(std::span(samplers), error))
		{
			return false;
		}

		const azo::array toSampled
		{
			texture_barrier{
				.texture = texture,
				.before	 = dstMip == 1 ? Sampled : Written,
				.after	 = Sampled,
				.range	 = {
					.baseMip	= dstMip - 1,
					.mipCount	= 1,
					.layerCount = layers,
				},
			},
		};

		const azo::array toWritten
		{
			texture_barrier{
				.texture = texture,
				.before	 = {
					.use	= resource_use::eCopyDst,
					.stages = stage::eCopy,
				},
				.after = Written,
				.range = {
					.baseMip	= dstMip,
					.mipCount	= 1,
					.layerCount = layers,
				},
			},
		};

		const utils::constants constants
		{
			.dstWidth	= detail_rhi::mip_extent(info.desc.width, dstMip),
			.dstHeight	= detail_rhi::mip_extent(info.desc.height, dstMip),
			.layers		= layers,
			.encodeSrgb = srgb ? 1u : 0u,
		};

		return list.barriers(barrier_batch{ .textures = toSampled }, error) && list.barriers(barrier_batch{ .textures = toWritten }, error) &&
			   list.set_compute_pipeline(m_pipeline, error) && list.bind_descriptor_set(m_layout, 0, set, {}, error) &&
			   list.push_constants(m_layout, shader_stage::eCompute, 0, sizeof(constants), &constants, error) &&
			   list.dispatch(group_count(constants.dstWidth), group_count(constants.dstHeight), layers, error);
	}

	bool resampler::blit(command_list & list, const texture_handle dst, const texture_handle src, const std::span<const texture_blit> regions,
		const filter filter, rhi::error & error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.resampler.blit");
		AZO_RHI_PROFILE_GPU_ZONE(list, "rhi.resampler.blit");

		if (!is_valid())
		{
			return fail(error, error_code::eInvalidState, "blit called on a Resampler that was never created");
		}

		texture_info dstInfo{};
		texture_info srcInfo{};
		if (!m_device.get_texture_info(dst, dstInfo, error) || !m_device.get_texture_info(src, srcInfo, error))
		{
			return false;
		}

		const format_support dstSupport = m_device.get_format_support(dstInfo.desc.format);
		const format_support srcSupport = m_device.get_format_support(srcInfo.desc.format);
		if (m_device.get_caps().supportsScaledBlit && srcSupport.blitSrc && dstSupport.blitDst)
		{
			return list.blit(dst, src, regions, filter, error);
		}

		return fail(error,
			error_code::eUnsupportedFeature,
			"this device has no hardware scaled blit for these formats, and the compute path resamples whole levels, not regions");
	}
} // namespace azo::rhi::utils

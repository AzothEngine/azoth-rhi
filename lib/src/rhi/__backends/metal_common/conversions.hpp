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

#pragma once

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLDepthStencil.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLLibrary.hpp>
#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLRenderPipeline.hpp>
#include <Metal/MTLResource.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>
#include <Metal/MTLVertexDescriptor.hpp>

// ReSharper disable once CppUnusedIncludeDirective
#include <cstdint>
#include <tuple>
#include <utility>

namespace azo::rhi::metal_common
{

	inline constexpr std::uint32_t MetalMaxBufferArguments	= 31;
	inline constexpr std::uint32_t MetalMaxTextureArguments = 128;
	inline constexpr std::uint32_t MetalMaxSamplerArguments = 16;

	inline constexpr std::uint32_t MetalPushConstantIndex = 0;
	inline constexpr std::uint32_t MetalVertexBufferBase  = 16;

	bool succeed(rhi::error * error) AZO_NOEXCEPT;
	bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT;
	bool metal_wait_for_event(MTL::SharedEvent * event, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;

	template <typename... Args>
	[[nodiscard]] rhi::error * last_error(Args &&... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 0);
		auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

		return std::get<sizeof...(Args) - 1>(tuple);
	}

	template <typename T, typename... Args>
	[[nodiscard]] T * output_before_error(Args &&... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 1);
		auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

		return std::get<sizeof...(Args) - 2>(tuple);
	}

	template <typename T>
	[[nodiscard]] T return_value(T value, rhi::error * error) AZO_NOEXCEPT
	{
		succeed(error);

		return value;
	}

	template <typename T>
	[[nodiscard]] T fail_value(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
	{
		fail(error, code, message);

		return {};
	}

	template <typename T>
	[[nodiscard]] bool store(T * out, T value, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "backend output pointer is null");
		}

		*out = std::move(value);

		return succeed(error);
	}

	template <typename... Args>
	bool noop_void([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		return succeed(last_error(args...));
	}

	template <typename T, typename... Args>
	bool default_value([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		T * out = output_before_error<T>(args...);
		if (out == nullptr)
		{
			return fail(last_error(args...), error_code::eInvalidArgument, "operation called with a null output");
		}

		return store(out, T{}, last_error(args...));
	}

	template <typename HandleT>
	[[nodiscard]] constexpr HandleT typed(const raw_handle handle) AZO_NOEXCEPT
	{
		return HandleT{
			.index		= handle.index,
			.generation = handle.generation,
		};
	}

	[[nodiscard]] MTL::PixelFormat metal_pixel_format(rhi::format format) AZO_NOEXCEPT;

	[[nodiscard]] format_support metal_format_support(MTL::Device * device, rhi::format format) AZO_NOEXCEPT;

	[[nodiscard]] MTL::VertexFormat metal_vertex_format(rhi::format format) AZO_NOEXCEPT;

	[[nodiscard]] constexpr bool is_stencil_format(const rhi::format format) AZO_NOEXCEPT
	{
		return format == format::eD24UNormS8UInt || format == format::eD32FloatS8UInt;
	}

	[[nodiscard]] constexpr bool is_compressed_format(const rhi::format format) AZO_NOEXCEPT
	{
		return detail_rhi::is_compressed_format(format);
	}

	[[nodiscard]] constexpr bool is_integer_format(const rhi::format format) AZO_NOEXCEPT
	{
		return detail_rhi::is_integer_format(format);
	}

	[[nodiscard]] constexpr bool is_blendable_format(const rhi::format format) AZO_NOEXCEPT
	{
		return !is_depth_format(format) && !is_compressed_format(format) && !is_integer_format(format);
	}

	[[nodiscard]] constexpr bool is_color_renderable_format(const rhi::format format) AZO_NOEXCEPT
	{
		return !is_depth_format(format) && !is_compressed_format(format);
	}

	[[nodiscard]] bool metal_refuse_unblendable_attachment(rhi::format format, rhi::error * error);

	[[nodiscard]] bool metal_refuse_unrenderable_attachment(rhi::format format, rhi::error * error);

	[[nodiscard]] MTL::ResourceOptions metal_buffer_storage(memory_usage usage) AZO_NOEXCEPT;
	[[nodiscard]] MTL::StorageMode metal_heap_storage(heap_type type) AZO_NOEXCEPT;
	[[nodiscard]] MTL::ResourceOptions metal_resource_options(MTL::StorageMode mode) AZO_NOEXCEPT;

	[[nodiscard]] MTL::TextureType metal_view_type(texture_view_type type) AZO_NOEXCEPT;
	[[nodiscard]] MTL::TextureSwizzleChannels metal_swizzle_channels(component_mapping mapping) AZO_NOEXCEPT;
	[[nodiscard]] MTL::SamplerMinMagFilter metal_min_mag_filter(filter filter) AZO_NOEXCEPT;
	[[nodiscard]] MTL::SamplerMipFilter metal_mip_filter(mipmap_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] MTL::SamplerAddressMode metal_address_mode(address_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] MTL::CompareFunction metal_compare_function(compare_op op) AZO_NOEXCEPT;
	[[nodiscard]] MTL::StencilOperation metal_stencil_op(stencil_op op) AZO_NOEXCEPT;
	[[nodiscard]] MTL::SamplerBorderColor metal_border_color(border_color color) AZO_NOEXCEPT;

	[[nodiscard]] NS::SharedPtr<MTL::TextureDescriptor> build_texture_descriptor(const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;

	[[nodiscard]] bool view_range_fits_texture(const MTL::Texture * texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;

	[[nodiscard]] std::uint32_t texture_slices(const MTL::Texture * texture) AZO_NOEXCEPT;

	[[nodiscard]] NS::SharedPtr<MTL::SamplerDescriptor> build_sampler_descriptor(const sampler_desc & desc) AZO_NOEXCEPT;

	[[nodiscard]] MTL::PrimitiveType metal_primitive_type(primitive_topology topology) AZO_NOEXCEPT;
	[[nodiscard]] MTL::CullMode metal_cull_mode(cull_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] MTL::Winding metal_winding(front_face face) AZO_NOEXCEPT;
	[[nodiscard]] MTL::TriangleFillMode metal_fill_mode(fill_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] MTL::BlendFactor metal_blend_factor(blend_factor factor) AZO_NOEXCEPT;
	[[nodiscard]] MTL::BlendOperation metal_blend_op(blend_op op) AZO_NOEXCEPT;
	[[nodiscard]] MTL::ColorWriteMask metal_color_write_mask(flags<color_write> mask) AZO_NOEXCEPT;
	[[nodiscard]] MTL::LoadAction metal_load_action(load_op op) AZO_NOEXCEPT;
	[[nodiscard]] MTL::StoreAction metal_store_action(store_op op) AZO_NOEXCEPT;
	[[nodiscard]] MTL::FunctionType metal_function_type(shader_stage stage) AZO_NOEXCEPT;
	[[nodiscard]] MTL::IndexType metal_index_type(bool index32) AZO_NOEXCEPT;

	[[nodiscard]] NS::SharedPtr<MTL::Library> metal_compile_library(MTL::Device * device, const shader_binary & shader, rhi::error * error);

	[[nodiscard]] NS::SharedPtr<MTL::Function> compile_function(MTL::Device * device, const shader_binary & shader, rhi::error * error);

	[[nodiscard]] bool metal_refuse_unbuildable_graphics_stage(shader_stage stage, rhi::error * error);

	[[nodiscard]] NS::SharedPtr<MTL::DepthStencilState> build_depth_stencil_state(MTL::Device * device, const depth_stencil_state_desc & desc);

	void set_metal_label(MTL::Resource * resource, c_string debugName) AZO_NOEXCEPT;

} // namespace azo::rhi::metal_common

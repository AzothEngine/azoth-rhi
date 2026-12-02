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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/rhi/resources/pipeline.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{
	enum class binding_tier : std::uint8_t;

	struct shader_abi_layout final
	{
		std::span<const descriptor_set_layout_desc> sets;
		std::span<const push_constant_range> pushConstants;
	};

	namespace detail_rhi
	{
		[[nodiscard]] constexpr bool abi_uses_resource_heap(const descriptor_type type) AZO_NOEXCEPT
		{
			return type != descriptor_type::eSampler;
		}

		[[nodiscard]] constexpr bool abi_uses_sampler_heap(const descriptor_type type) AZO_NOEXCEPT
		{
			return type == descriptor_type::eSampler || type == descriptor_type::eCombinedImageSampler;
		}

		[[nodiscard]] constexpr native_slot_class abi_d3d12_class(const descriptor_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case descriptor_type::eSampler:				  return native_slot_class::eSampler;
			case descriptor_type::eUniformBuffer:
			case descriptor_type::eDynamicUniformBuffer:  return native_slot_class::eConstantBuffer;
			case descriptor_type::eTextureUAV:
			case descriptor_type::eBufferUAV:
			case descriptor_type::eStorageBuffer:
			case descriptor_type::eDynamicStorageBuffer:
			case descriptor_type::eTexelBufferUAV:		  return native_slot_class::eUnorderedAccess;
			case descriptor_type::eCombinedImageSampler:
			case descriptor_type::eTextureSRV:
			case descriptor_type::eBufferSRV:
			case descriptor_type::eTexelBufferSRV:
			case descriptor_type::eAccelerationStructure: return native_slot_class::eShaderResource;
			}

			return native_slot_class::eShaderResource;
		}

		[[nodiscard]] constexpr native_slot_class abi_metal_class(const descriptor_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case descriptor_type::eSampler:				  return native_slot_class::eSampler;
			case descriptor_type::eUniformBuffer:
			case descriptor_type::eDynamicUniformBuffer:
			case descriptor_type::eStorageBuffer:
			case descriptor_type::eDynamicStorageBuffer:
			case descriptor_type::eBufferSRV:
			case descriptor_type::eBufferUAV:			  return native_slot_class::eBuffer;
			case descriptor_type::eCombinedImageSampler:
			case descriptor_type::eTextureSRV:
			case descriptor_type::eTextureUAV:
			case descriptor_type::eTexelBufferSRV:
			case descriptor_type::eTexelBufferUAV:
			case descriptor_type::eAccelerationStructure: return native_slot_class::eTexture;
			}

			return native_slot_class::eTexture;
		}
	} // namespace detail_rhi

	[[nodiscard]] AZO_RHI_API native_binding native_binding_for(
		graphics_api_id api, binding_tier tier, const shader_abi_layout & layout, std::uint32_t set, std::uint32_t binding) AZO_NOEXCEPT;

	struct shader_binding_disagreement final
	{
		bool found = false;

		std::uint32_t set	  = 0;
		std::uint32_t binding = 0;

		native_slot declared{};

		native_slot expected{};

		bool unknownToLayout = false;

		bool wrongAbiVersion = false;
	};

	[[nodiscard]] AZO_RHI_API shader_binding_disagreement check_shader_binding_map(
		graphics_api_id api, binding_tier tier, const shader_abi_layout & layout, const shader_binding_map & map) AZO_NOEXCEPT;

} // namespace azo::rhi

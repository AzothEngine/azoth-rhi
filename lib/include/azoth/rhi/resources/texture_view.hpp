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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <cstdint>

namespace azo::rhi
{

	struct sampler_ycbcr_conversion_desc;

	enum class texture_view_type : std::uint8_t
	{
		eTex1D,
		eTex1DArray,
		eTex2D,
		eTex2DArray,
		eTex3D,
		eTexCube, //!< The view must cover exactly six layers.
		eTexCubeArray, //!< The view's layer count must be a multiple of six.
	};

	enum class component_swizzle : std::uint8_t
	{
		eIdentity,

		eZero,
		eOne,
		eR,
		eG,
		eB,
		eA,
	};

	struct component_mapping final
	{
		component_swizzle r = component_swizzle::eIdentity;
		component_swizzle g = component_swizzle::eIdentity;
		component_swizzle b = component_swizzle::eIdentity;
		component_swizzle a = component_swizzle::eIdentity;

		[[nodiscard]] constexpr bool is_identity() const AZO_NOEXCEPT
		{
			const auto channelIsIdentity = [](const component_swizzle swizzle, const component_swizzle self) AZO_NOEXCEPT
			{
				return swizzle == component_swizzle::eIdentity || swizzle == self;
			};

			return channelIsIdentity(r, component_swizzle::eR) && channelIsIdentity(g, component_swizzle::eG) && channelIsIdentity(b, component_swizzle::eB) &&
				   channelIsIdentity(a, component_swizzle::eA);
		}

		[[nodiscard]] friend constexpr bool operator==(component_mapping lhs, component_mapping rhs) AZO_NOEXCEPT = default;
	};

	[[nodiscard]] constexpr bool usage_forbids_swizzle(const flags<texture_usage> usage) AZO_NOEXCEPT
	{
		return usage.contains(texture_usage::eStorage) || usage.contains(texture_usage::eColorAttachment) ||
			   usage.contains(texture_usage::eDepthStencilAttachment) || usage.contains(texture_usage::eTransientAttachment);
	}

	[[nodiscard]] constexpr flags<texture_usage> resolve_view_usage(const flags<texture_usage> viewUsage, const flags<texture_usage> textureUsage) AZO_NOEXCEPT
	{
		return viewUsage.empty() ? textureUsage : viewUsage;
	}

	struct texture_view_desc final
	{
		texture_view_type type = texture_view_type::eTex2D;

		rhi::format format = format::eUndefined;

		texture_subresource_range range{};

		component_mapping swizzle{};

		const sampler_ycbcr_conversion_desc * ycbcrConversion = nullptr;

		flags<texture_usage> usage;

		const char * debugName = nullptr;
	};

	enum class filter : std::uint8_t
	{
		eNearest,
		eLinear,
	};

	enum class mipmap_mode : std::uint8_t
	{
		eNearest,
		eLinear,
	};

	enum class address_mode : std::uint8_t
	{
		eRepeat,

		eMirroredRepeat,

		eClampToEdge,

		eClampToBorder,

		eMirrorClampToEdge,
	};

	enum class border_color : std::uint8_t
	{
		eTransparentBlackFloat,
		eTransparentBlackInt,
		eOpaqueBlackFloat,
		eOpaqueBlackInt,
		eOpaqueWhiteFloat,
		eOpaqueWhiteInt,
	};

	enum class ycbcr_model : std::uint8_t
	{
		eRgbIdentity,

		eYcbcrIdentity,

		eYcbcr709,
		eYcbcr601,
		eYcbcr2020,
	};

	enum class ycbcr_range : std::uint8_t
	{
		eFull,

		eNarrow,
	};

	enum class chroma_location : std::uint8_t
	{
		eCositedEven,

		eMidpoint,
	};

	struct sampler_ycbcr_conversion_desc final
	{
		rhi::format format = format::eUndefined;

		ycbcr_model model = ycbcr_model::eYcbcr601;
		ycbcr_range range = ycbcr_range::eNarrow;

		component_mapping components{};

		chroma_location xChromaOffset = chroma_location::eMidpoint;
		chroma_location yChromaOffset = chroma_location::eMidpoint;

		filter chromaFilter = filter::eLinear;

		[[nodiscard]] friend constexpr bool operator==(const sampler_ycbcr_conversion_desc & lhs, const sampler_ycbcr_conversion_desc & rhs) AZO_NOEXCEPT = default;
	};

	struct sampler_desc final
	{
		filter magFilter	   = filter::eLinear;
		filter minFilter	   = filter::eLinear;
		mipmap_mode mipmapMode = mipmap_mode::eLinear;

		address_mode addressU = address_mode::eRepeat;
		address_mode addressV = address_mode::eRepeat;
		address_mode addressW = address_mode::eRepeat;

		float mipLodBias = 0.0f;

		bool anisotropyEnable = false;

		float maxAnisotropy = 1.0f;

		bool compareEnable = false;

		compare_op compareOp = compare_op::eAlways;

		float minLod = 0.0f;
		float maxLod = 1000.0f;

		border_color borderColor = border_color::eOpaqueBlackFloat;

		const sampler_ycbcr_conversion_desc * ycbcrConversion = nullptr;

		const char * debugName = nullptr;
	};

} // namespace azo::rhi

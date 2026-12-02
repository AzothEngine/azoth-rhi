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

#include "azoth/rhi/builders/texture_view_builders.hpp"

#include <cstdint>
#include <string_view>

namespace azo::rhi
{
	texture_view_builder & texture_view_builder::type(texture_view_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	texture_view_builder & texture_view_builder::format(rhi::format format) AZO_NOEXCEPT
	{
		m_desc.format = format;

		return *this;
	}

	texture_view_builder & texture_view_builder::range(texture_subresource_range range) AZO_NOEXCEPT
	{
		m_desc.range = range;

		return *this;
	}

	texture_view_builder & texture_view_builder::mips(std::uint32_t baseMip, std::uint32_t mipCount) AZO_NOEXCEPT
	{
		m_desc.range.baseMip  = baseMip;
		m_desc.range.mipCount = mipCount;

		return *this;
	}

	texture_view_builder & texture_view_builder::layers(std::uint32_t baseLayer, std::uint32_t layerCount) AZO_NOEXCEPT
	{
		m_desc.range.baseLayer	= baseLayer;
		m_desc.range.layerCount = layerCount;

		return *this;
	}

	texture_view_builder & texture_view_builder::aspects(flags<texture_aspect> aspects) AZO_NOEXCEPT
	{
		m_desc.range.aspects = aspects;

		return *this;
	}

	texture_view_builder & texture_view_builder::swizzle(component_mapping swizzle) AZO_NOEXCEPT
	{
		m_desc.swizzle = swizzle;

		return *this;
	}

	texture_view_builder & texture_view_builder::swizzle(component_swizzle r, component_swizzle g, component_swizzle b, component_swizzle a) AZO_NOEXCEPT
	{
		m_desc.swizzle = component_mapping{
			.r = r,
			.g = g,
			.b = b,
			.a = a,
		};

		return *this;
	}

	texture_view_builder & texture_view_builder::usage(flags<texture_usage> usage) AZO_NOEXCEPT
	{
		m_desc.usage = usage;

		return *this;
	}

	texture_view_builder & texture_view_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	texture_view_desc texture_view_builder::build() const AZO_NOEXCEPT
	{
		texture_view_desc desc = m_desc;
		desc.debugName		   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	sampler_builder & sampler_builder::filter(rhi::filter mag, rhi::filter min) AZO_NOEXCEPT
	{
		m_desc.magFilter = mag;
		m_desc.minFilter = min;

		return *this;
	}

	sampler_builder & sampler_builder::linear() AZO_NOEXCEPT
	{
		return filter(rhi::filter::eLinear, rhi::filter::eLinear).mipmap(mipmap_mode::eLinear);
	}

	sampler_builder & sampler_builder::nearest() AZO_NOEXCEPT
	{
		return filter(rhi::filter::eNearest, rhi::filter::eNearest).mipmap(mipmap_mode::eNearest);
	}

	sampler_builder & sampler_builder::mipmap(mipmap_mode mode) AZO_NOEXCEPT
	{
		m_desc.mipmapMode = mode;

		return *this;
	}

	sampler_builder & sampler_builder::address(address_mode u, address_mode v, address_mode w) AZO_NOEXCEPT
	{
		m_desc.addressU = u;
		m_desc.addressV = v;
		m_desc.addressW = w;

		return *this;
	}

	sampler_builder & sampler_builder::address_all(address_mode mode) AZO_NOEXCEPT
	{
		return address(mode, mode, mode);
	}

	sampler_builder & sampler_builder::lod(float minLod, float maxLod, float bias) AZO_NOEXCEPT
	{
		m_desc.minLod	  = minLod;
		m_desc.maxLod	  = maxLod;
		m_desc.mipLodBias = bias;

		return *this;
	}

	sampler_builder & sampler_builder::anisotropy(float maxAnisotropy, bool enabled) AZO_NOEXCEPT
	{
		m_desc.anisotropyEnable = enabled;
		m_desc.maxAnisotropy	= maxAnisotropy;

		return *this;
	}

	sampler_builder & sampler_builder::compare(compare_op op, bool enabled) AZO_NOEXCEPT
	{
		m_desc.compareEnable = enabled;
		m_desc.compareOp	 = op;

		return *this;
	}

	sampler_builder & sampler_builder::border(border_color color) AZO_NOEXCEPT
	{
		m_desc.borderColor = color;

		return *this;
	}

	sampler_builder & sampler_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	sampler_desc sampler_builder::build() const AZO_NOEXCEPT
	{
		sampler_desc desc = m_desc;
		desc.debugName	  = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}
} // namespace azo::rhi

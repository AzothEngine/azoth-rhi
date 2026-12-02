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
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <cstdint>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API texture_view_builder final
	{
	public:
		texture_view_builder & type(texture_view_type type) AZO_NOEXCEPT;
		texture_view_builder & format(rhi::format format) AZO_NOEXCEPT;
		texture_view_builder & range(texture_subresource_range range) AZO_NOEXCEPT;
		texture_view_builder & mips(std::uint32_t baseMip, std::uint32_t mipCount) AZO_NOEXCEPT;
		texture_view_builder & layers(std::uint32_t baseLayer, std::uint32_t layerCount) AZO_NOEXCEPT;
		texture_view_builder & aspects(flags<texture_aspect> aspects) AZO_NOEXCEPT;
		texture_view_builder & swizzle(component_mapping swizzle) AZO_NOEXCEPT;
		texture_view_builder & swizzle(component_swizzle r, component_swizzle g, component_swizzle b, component_swizzle a) AZO_NOEXCEPT;
		texture_view_builder & usage(flags<texture_usage> usage) AZO_NOEXCEPT;
		texture_view_builder & debug_name(std::string_view name);

		[[nodiscard]] texture_view_desc build() const AZO_NOEXCEPT;

	private:
		texture_view_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API sampler_builder final
	{
	public:
		sampler_builder & filter(rhi::filter mag, rhi::filter min) AZO_NOEXCEPT;
		sampler_builder & linear() AZO_NOEXCEPT;
		sampler_builder & nearest() AZO_NOEXCEPT;
		sampler_builder & mipmap(mipmap_mode mode) AZO_NOEXCEPT;
		sampler_builder & address(address_mode u, address_mode v, address_mode w) AZO_NOEXCEPT;
		sampler_builder & address_all(address_mode mode) AZO_NOEXCEPT;
		sampler_builder & lod(float minLod, float maxLod, float bias = 0.0f) AZO_NOEXCEPT;
		sampler_builder & anisotropy(float maxAnisotropy, bool enabled = true) AZO_NOEXCEPT;
		sampler_builder & compare(compare_op op, bool enabled = true) AZO_NOEXCEPT;
		sampler_builder & border(border_color color) AZO_NOEXCEPT;
		sampler_builder & debug_name(std::string_view name);

		[[nodiscard]] sampler_desc build() const AZO_NOEXCEPT;

	private:
		sampler_desc m_desc{};
		azo::string m_debugName;
	};
} // namespace azo::rhi

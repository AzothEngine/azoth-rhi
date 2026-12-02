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
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{
	class AZO_RHI_API rendering_attachment_builder final
	{
	public:
		rendering_attachment_builder & view(texture_view_handle view) AZO_NOEXCEPT;
		rendering_attachment_builder & state(resource_state state) AZO_NOEXCEPT;
		rendering_attachment_builder & load(load_op op) AZO_NOEXCEPT;
		rendering_attachment_builder & store(store_op op) AZO_NOEXCEPT;
		rendering_attachment_builder & clear_color(float r, float g, float b, float a) AZO_NOEXCEPT;
		rendering_attachment_builder & clear_depth_stencil(float depth, std::uint32_t stencil = 0) AZO_NOEXCEPT;

		[[nodiscard]] constexpr rendering_attachment build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		rendering_attachment m_desc{};
	};

	class AZO_RHI_API begin_rendering_builder final
	{
	public:
		begin_rendering_builder & color(rendering_attachment attachment);
		begin_rendering_builder & colors(std::span<const rendering_attachment> attachments);
		begin_rendering_builder & depth_stencil(rendering_attachment attachment) AZO_NOEXCEPT;
		begin_rendering_builder & no_depth_stencil() AZO_NOEXCEPT;
		begin_rendering_builder & render_area(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT;
		begin_rendering_builder & extent(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT;
		begin_rendering_builder & layers(std::uint32_t layers) AZO_NOEXCEPT;

		[[nodiscard]] begin_rendering_desc build() const AZO_NOEXCEPT;

	private:
		azo::small_vector<rendering_attachment, 8> m_colors;
		rendering_attachment m_depthStencil{};
		bool m_hasDepthStencil = false;
		std::uint32_t m_x	   = 0;
		std::uint32_t m_y	   = 0;
		std::uint32_t m_width  = 0;
		std::uint32_t m_height = 0;
		std::uint32_t m_layers = 1;
	};
} // namespace azo::rhi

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

#include "azoth/rhi/builders/render_builders.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{
	rendering_attachment_builder & rendering_attachment_builder::view(texture_view_handle view) AZO_NOEXCEPT
	{
		m_desc.view = view;

		return *this;
	}

	rendering_attachment_builder & rendering_attachment_builder::state(resource_state state) AZO_NOEXCEPT
	{
		m_desc.state = state;

		return *this;
	}

	rendering_attachment_builder & rendering_attachment_builder::load(load_op op) AZO_NOEXCEPT
	{
		m_desc.load = op;

		return *this;
	}

	rendering_attachment_builder & rendering_attachment_builder::store(store_op op) AZO_NOEXCEPT
	{
		m_desc.store = op;

		return *this;
	}

	rendering_attachment_builder & rendering_attachment_builder::clear_color(float r, float g, float b, float a) AZO_NOEXCEPT
	{
		m_desc.load		  = load_op::eClear;
		m_desc.clearColor = azo::rhi::clear_color{
			.r = r,
			.g = g,
			.b = b,
			.a = a,
		};

		return *this;
	}

	rendering_attachment_builder & rendering_attachment_builder::clear_depth_stencil(float depth, std::uint32_t stencil) AZO_NOEXCEPT
	{
		m_desc.load				 = load_op::eClear;
		m_desc.clearDepthStencil = azo::rhi::clear_depth_stencil{
			.depth	 = depth,
			.stencil = stencil,
		};

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::color(rendering_attachment attachment)
	{
		m_colors.push_back(attachment);

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::colors(std::span<const rendering_attachment> attachments)
	{
		m_colors.assign(attachments.begin(), attachments.end());

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::depth_stencil(rendering_attachment attachment) AZO_NOEXCEPT
	{
		m_depthStencil	  = attachment;
		m_hasDepthStencil = true;

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::no_depth_stencil() AZO_NOEXCEPT
	{
		m_hasDepthStencil = false;

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::render_area(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT
	{
		m_x		 = x;
		m_y		 = y;
		m_width	 = width;
		m_height = height;

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::extent(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT
	{
		m_width	 = width;
		m_height = height;

		return *this;
	}

	begin_rendering_builder & begin_rendering_builder::layers(std::uint32_t layers) AZO_NOEXCEPT
	{
		m_layers = layers;

		return *this;
	}

	begin_rendering_desc begin_rendering_builder::build() const AZO_NOEXCEPT
	{
		return begin_rendering_desc{
			.colors		  = std::span<const rendering_attachment>{ m_colors.data(), m_colors.size() },
			.depthStencil = m_hasDepthStencil ? &m_depthStencil : nullptr,
			.x			  = m_x,
			.y			  = m_y,
			.width		  = m_width,
			.height		  = m_height,
			.layers		  = m_layers,
		};
	}
} // namespace azo::rhi

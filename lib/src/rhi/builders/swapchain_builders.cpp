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

#include "azoth/rhi/builders/swapchain_builders.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	swapchain_builder & swapchain_builder::surface(surface_handle surface) AZO_NOEXCEPT
	{
		m_desc.surface = surface;

		return *this;
	}

	swapchain_builder & swapchain_builder::extent(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT
	{
		m_desc.width  = width;
		m_desc.height = height;

		return *this;
	}

	swapchain_builder & swapchain_builder::preferred_format(rhi::format format) AZO_NOEXCEPT
	{
		m_desc.preferredFormat = format;

		return *this;
	}

	swapchain_builder & swapchain_builder::fallback_format(rhi::format format) AZO_NOEXCEPT
	{
		if (m_formatFallbackCount < m_formatFallbacks.size())
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			m_formatFallbacks[m_formatFallbackCount] = format;
			++m_formatFallbackCount;
		}

		return *this;
	}

	swapchain_builder & swapchain_builder::preferred_formats(std::span<const rhi::format> formats) AZO_NOEXCEPT
	{
		m_formatFallbackCount = 0;

		if (formats.empty())
		{
			return *this;
		}

		m_desc.preferredFormat = formats.front();
		for (const rhi::format format : formats.subspan(1))
		{
			fallback_format(format);
		}

		return *this;
	}

	swapchain_builder & swapchain_builder::present_mode(rhi::present_mode presentMode) AZO_NOEXCEPT
	{
		m_desc.presentMode = presentMode;

		return *this;
	}

	swapchain_builder & swapchain_builder::fallback_present_mode(azo::rhi::present_mode presentMode) AZO_NOEXCEPT
	{
		if (m_presentModeFallbackCount < m_presentModeFallbacks.size())
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			m_presentModeFallbacks[m_presentModeFallbackCount] = presentMode;
			++m_presentModeFallbackCount;
		}

		return *this;
	}

	swapchain_builder & swapchain_builder::preferred_present_modes(std::span<const azo::rhi::present_mode> presentModes) AZO_NOEXCEPT
	{
		m_presentModeFallbackCount = 0;

		if (presentModes.empty())
		{
			return *this;
		}

		m_desc.presentMode = presentModes.front();
		for (const azo::rhi::present_mode presentMode : presentModes.subspan(1))
		{
			fallback_present_mode(presentMode);
		}

		return *this;
	}

	swapchain_builder & swapchain_builder::image_count(std::uint32_t imageCount) AZO_NOEXCEPT
	{
		m_desc.imageCount = imageCount;

		return *this;
	}

	swapchain_builder & swapchain_builder::allow_tearing(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowTearing = enabled;

		return *this;
	}

	swapchain_builder & swapchain_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	swapchain_desc swapchain_builder::build() const AZO_NOEXCEPT
	{
		swapchain_desc desc		  = m_desc;
		desc.debugName			  = m_debugName.empty() ? nullptr : m_debugName.c_str();
		desc.formatFallbacks	  = std::span{ m_formatFallbacks.data(), m_formatFallbackCount };
		desc.presentModeFallbacks = std::span{ m_presentModeFallbacks.data(), m_presentModeFallbackCount };

		return desc;
	}
} // namespace azo::rhi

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
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API swapchain_builder final
	{
	public:
		static constexpr std::size_t MaxFormatFallbacks		 = 8;
		static constexpr std::size_t MaxPresentModeFallbacks = 3;

		swapchain_builder & surface(surface_handle surface) AZO_NOEXCEPT;
		swapchain_builder & extent(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT;
		swapchain_builder & preferred_format(rhi::format format) AZO_NOEXCEPT;
		swapchain_builder & fallback_format(rhi::format format) AZO_NOEXCEPT;
		swapchain_builder & preferred_formats(std::span<const rhi::format> formats) AZO_NOEXCEPT;
		swapchain_builder & present_mode(rhi::present_mode presentMode) AZO_NOEXCEPT;
		swapchain_builder & fallback_present_mode(azo::rhi::present_mode presentMode) AZO_NOEXCEPT;
		swapchain_builder & preferred_present_modes(std::span<const azo::rhi::present_mode> presentModes) AZO_NOEXCEPT;
		swapchain_builder & image_count(std::uint32_t imageCount) AZO_NOEXCEPT;
		swapchain_builder & allow_tearing(bool enabled = true) AZO_NOEXCEPT;
		swapchain_builder & debug_name(std::string_view name);

		[[nodiscard]] swapchain_desc build() const AZO_NOEXCEPT;

	private:
		swapchain_desc m_desc{};
		azo::array<rhi::format, MaxFormatFallbacks> m_formatFallbacks{};
		std::size_t m_formatFallbackCount = 0;
		azo::array<rhi::present_mode, MaxPresentModeFallbacks> m_presentModeFallbacks{};
		std::size_t m_presentModeFallbackCount = 0;
		azo::string m_debugName;
	};
} // namespace azo::rhi

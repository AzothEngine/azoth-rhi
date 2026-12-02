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
#include "azoth/rhi/core/flags.hpp"

#include <vulkan/vulkan.hpp>

namespace azo::rhi::vulkan
{

	[[nodiscard]] constexpr vk::ImageLayout layout_for_use(const flags<resource_use> use, const bool unifiedLayouts) AZO_NOEXCEPT
	{
		if (use.contains(resource_use::eDiscard))
		{
			return vk::ImageLayout::eUndefined;
		}

		if (use.contains(resource_use::ePresent))
		{
			return vk::ImageLayout::ePresentSrcKHR;
		}

		if (unifiedLayouts)
		{
			return vk::ImageLayout::eGeneral;
		}

		if (use.contains(resource_use::eStorageRead) || use.contains(resource_use::eStorageWrite))
		{
			return vk::ImageLayout::eGeneral;
		}

		if (use.contains(resource_use::eDepthStencilRead) && use.contains(resource_use::eSampledRead))
		{
			return vk::ImageLayout::eDepthStencilReadOnlyOptimal;
		}

		vk::ImageLayout chosen = vk::ImageLayout::eUndefined;
		bool conflict		   = false;

		const auto want = [&](const vk::ImageLayout layout)
		{
			conflict = conflict || (chosen != vk::ImageLayout::eUndefined && chosen != layout);
			chosen	 = layout;
		};

		if (use.contains(resource_use::eColorTarget))
		{
			want(vk::ImageLayout::eColorAttachmentOptimal);
		}

		if (use.contains(resource_use::eDepthStencilTarget))
		{
			want(vk::ImageLayout::eDepthStencilAttachmentOptimal);
		}

		if (use.contains(resource_use::eDepthStencilRead))
		{
			want(vk::ImageLayout::eDepthStencilReadOnlyOptimal);
		}

		if (use.contains(resource_use::eSampledRead))
		{
			want(vk::ImageLayout::eShaderReadOnlyOptimal);
		}

		if (use.contains(resource_use::eCopySrc))
		{
			want(vk::ImageLayout::eTransferSrcOptimal);
		}

		if (use.contains(resource_use::eCopyDst))
		{
			want(vk::ImageLayout::eTransferDstOptimal);
		}

		if (use.contains(resource_use::eResolveSrc))
		{
			want(vk::ImageLayout::eTransferSrcOptimal);
		}

		if (use.contains(resource_use::eResolveDst))
		{
			want(vk::ImageLayout::eTransferDstOptimal);
		}

		return conflict ? vk::ImageLayout::eGeneral : chosen;
	}

	static_assert(layout_for_use(resource_use::eSampledRead, false) == vk::ImageLayout::eShaderReadOnlyOptimal &&
					  layout_for_use(resource_use::eColorTarget, false) == vk::ImageLayout::eColorAttachmentOptimal &&
					  layout_for_use(resource_use::eDepthStencilTarget, false) == vk::ImageLayout::eDepthStencilAttachmentOptimal &&
					  layout_for_use(resource_use::eDepthStencilRead, false) == vk::ImageLayout::eDepthStencilReadOnlyOptimal,
		"the attachment and sampled uses each have one optimal layout");

	static_assert(layout_for_use(resource_use::eCopySrc, false) == vk::ImageLayout::eTransferSrcOptimal &&
					  layout_for_use(resource_use::eCopyDst, false) == vk::ImageLayout::eTransferDstOptimal &&
					  layout_for_use(resource_use::eResolveSrc, false) == vk::ImageLayout::eTransferSrcOptimal &&
					  layout_for_use(resource_use::eResolveDst, false) == vk::ImageLayout::eTransferDstOptimal,
		"Vulkan has no resolve layout, so a resolve uses the transfer layouts");

	static_assert(layout_for_use(resource_use::eStorageRead, false) == vk::ImageLayout::eGeneral &&
					  layout_for_use(resource_use::eStorageWrite, false) == vk::ImageLayout::eGeneral,
		"a storage use always takes GENERAL");

	static_assert(layout_for_use(flags<resource_use>(resource_use::eDepthStencilRead) | resource_use::eSampledRead, false) ==
					  vk::ImageLayout::eDepthStencilReadOnlyOptimal,
		"testing depth while sampling it uses the depth read-only layout");

	static_assert(layout_for_use(flags<resource_use>(resource_use::eSampledRead) | resource_use::eColorTarget, false) == vk::ImageLayout::eGeneral,
		"uses wanting different layouts meet at GENERAL");

	static_assert(layout_for_use(flags<resource_use>(resource_use::eCopySrc) | resource_use::eResolveSrc, false) == vk::ImageLayout::eTransferSrcOptimal,
		"two uses wanting the same layout take that layout");

	static_assert(layout_for_use(resource_use::eSampledRead, true) == vk::ImageLayout::eGeneral &&
					  layout_for_use(resource_use::eColorTarget, true) == vk::ImageLayout::eGeneral &&
					  layout_for_use(resource_use::eCopyDst, true) == vk::ImageLayout::eGeneral &&
					  layout_for_use(flags<resource_use>(resource_use::eDepthStencilRead) | resource_use::eSampledRead, true) == vk::ImageLayout::eGeneral,
		"under VK_KHR_unified_image_layouts the GPU access layouts collapse to GENERAL");

	static_assert(layout_for_use(resource_use::eDiscard, true) == vk::ImageLayout::eUndefined &&
					  layout_for_use(resource_use::ePresent, true) == vk::ImageLayout::ePresentSrcKHR,
		"discard and present keep their own layouts under VK_KHR_unified_image_layouts");

	static_assert(layout_for_use(flags<resource_use>(resource_use::eDiscard) | resource_use::eCopyDst, false) == vk::ImageLayout::eUndefined,
		"discard wins over whatever it is paired with");

	static_assert(layout_for_use(flags<resource_use>(resource_use::eDepthStencilTarget) | resource_use::eDepthStencilRead, false) == vk::ImageLayout::eGeneral,
		"a depth attachment both read and written takes GENERAL");

	static_assert(layout_for_use(flags<resource_use>(), false) == vk::ImageLayout::eUndefined, "a use naming nothing has no layout");

} // namespace azo::rhi::vulkan

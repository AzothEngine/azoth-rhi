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

#include "azoth/rhi/commands/sync.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstdint>

namespace azo::rhi
{

	struct offset_3d final
	{
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::int32_t z = 0;
	};

	struct extent_3d final
	{
		std::uint32_t width	 = 1;
		std::uint32_t height = 1;
		std::uint32_t depth	 = 1;
	};

	struct buffer_texture_copy final
	{
		std::uint64_t bufferOffset		= 0;
		std::uint32_t bufferRowLength	= 0;
		std::uint32_t bufferImageHeight = 0;
		texture_subresource subresource{};
		offset_3d textureOffset{};
		extent_3d textureExtent{};
	};

	struct texture_copy final
	{
		texture_subresource srcSubresource{};
		offset_3d srcOffset{};
		texture_subresource dstSubresource{};
		offset_3d dstOffset{};
		extent_3d extent{};
	};

	struct texture_resolve final
	{
		texture_subresource srcSubresource{};
		offset_3d srcOffset{};
		texture_subresource dstSubresource{};
		offset_3d dstOffset{};
		extent_3d extent{};
	};

	// Each box is two corners in its mip. A destination flat in a dimension it has is skipped. A dimension the texture lacks must span 0 to 1.
	struct texture_blit final
	{
		texture_subresource srcSubresource{};
		azo::array<offset_3d, 2> srcOffsets{};
		texture_subresource dstSubresource{};
		azo::array<offset_3d, 2> dstOffsets{};
	};

} // namespace azo::rhi

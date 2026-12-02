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
#include "azoth/rhi/core/enums.hpp"

#include <cstdint>

namespace azo::rhi::detail_rhi
{
	struct format_block_info final
	{
		std::uint32_t blockWidth	= 1;
		std::uint32_t blockHeight	= 1;
		std::uint32_t bytesPerBlock = 0;
	};

	[[nodiscard]] constexpr format_block_info block_info_of(rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR8UNorm:
		case format::eR8UInt:
		case format::eR8SInt:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 1,
			};

		case format::eRG8UNorm:
		case format::eR16UInt:
		case format::eR16SInt:
		case format::eR16Float:
		case format::eD16UNorm:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 2,
			};

		case format::eRGBA8UNorm:
		case format::eRGBA8Srgb:
		case format::eBGRA8UNorm:
		case format::eBGRA8Srgb:
		case format::eR32UInt:
		case format::eR32SInt:
		case format::eR32Float:
		case format::eRG16Float:
		case format::eR11G11B10Float:
		case format::eRGB10A2UNorm:
		case format::eRGB9E5Float:
		case format::eD32Float:
		case format::eX8D24UNorm:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 4,
			};

		case format::eRGBA16Float:
		case format::eRG32Float:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 8,
			};

		case format::eRGB32Float:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 12,
			};

		case format::eRGBA32Float:
			return {
				.blockWidth	   = 1,
				.blockHeight   = 1,
				.bytesPerBlock = 16,
			};

		case format::eBC1RGBAUNorm:
		case format::eBC1RGBASrgb:
			return {
				.blockWidth	   = 4,
				.blockHeight   = 4,
				.bytesPerBlock = 8,
			};

		case format::eBC3UNorm:
		case format::eBC3Srgb:
		case format::eBC5UNorm:
		case format::eBC5SNorm:
		case format::eBC7UNorm:
		case format::eBC7Srgb:
		case format::eBC6HUFloat:
		case format::eBC6HSFloat:
			return {
				.blockWidth	   = 4,
				.blockHeight   = 4,
				.bytesPerBlock = 16,
			};

		case format::eD24UNormS8UInt:
		case format::eD32FloatS8UInt:
		case format::eG8B8R8Biplanar420UNorm:
		case format::eG8B8R8Triplanar420UNorm:
		case format::eG10B10R10Biplanar420UNorm:
		case format::eUndefined:				 return {};
		}

		return {};
	}

	[[nodiscard]] constexpr bool is_compressed_format(rhi::format format) AZO_NOEXCEPT
	{
		return block_info_of(format).blockWidth > 1;
	}

	[[nodiscard]] constexpr bool is_integer_format(rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR8UInt:
		case format::eR8SInt:
		case format::eR16UInt:
		case format::eR16SInt:
		case format::eR32UInt:
		case format::eR32SInt: return true;
		default:			   return false;
		}
	}

	[[nodiscard]] constexpr bool has_linear_layout(rhi::format format) AZO_NOEXCEPT
	{
		return block_info_of(format).bytesPerBlock != 0;
	}

	[[nodiscard]] constexpr std::uint32_t block_columns(rhi::format format, std::uint32_t widthTexels) AZO_NOEXCEPT
	{
		const std::uint32_t blockWidth = block_info_of(format).blockWidth;

		return (widthTexels + blockWidth - 1) / blockWidth;
	}

	[[nodiscard]] constexpr std::uint32_t block_rows(rhi::format format, std::uint32_t heightTexels) AZO_NOEXCEPT
	{
		const std::uint32_t blockHeight = block_info_of(format).blockHeight;

		return (heightTexels + blockHeight - 1) / blockHeight;
	}

	[[nodiscard]] constexpr std::uint64_t tight_row_pitch(rhi::format format, std::uint32_t widthTexels) AZO_NOEXCEPT
	{
		return static_cast<std::uint64_t>(block_columns(format, widthTexels)) * block_info_of(format).bytesPerBlock;
	}

	[[nodiscard]] constexpr std::uint64_t tight_slice_pitch(rhi::format format, std::uint32_t widthTexels, std::uint32_t heightTexels) AZO_NOEXCEPT
	{
		return tight_row_pitch(format, widthTexels) * block_rows(format, heightTexels);
	}
} // namespace azo::rhi::detail_rhi

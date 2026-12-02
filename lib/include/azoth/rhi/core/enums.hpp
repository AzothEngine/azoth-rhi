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

#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi
{

	enum class queue_type : std::uint8_t
	{
		eGraphics,
		eCompute,
		eCopy,
	};

	enum class format : std::uint16_t // NOLINT(performance-enum-size)
	{
		eUndefined, //!< A texture view inherits the format of its source texture or plane.

		eR8UNorm,
		eR8UInt,
		eR8SInt,

		eRG8UNorm,

		eRGBA8UNorm,
		eRGBA8Srgb,
		eBGRA8UNorm,
		eBGRA8Srgb,

		eR16UInt,
		eR16SInt,
		eR16Float,
		eRG16Float,
		eRGBA16Float,

		eR11G11B10Float,

		eRGB10A2UNorm,

		eRGB9E5Float,

		eR32UInt,
		eR32SInt,
		eR32Float,
		eRG32Float,
		eRGB32Float,
		eRGBA32Float,

		eD16UNorm,

		eD24UNormS8UInt,

		eD32Float,

		eD32FloatS8UInt,

		eX8D24UNorm,

		eBC1RGBAUNorm,

		eBC1RGBASrgb,

		eBC3UNorm,

		eBC3Srgb,

		eBC5UNorm,

		eBC5SNorm,

		eBC7UNorm,

		eBC7Srgb,

		eBC6HUFloat,

		eBC6HSFloat,

		eG8B8R8Biplanar420UNorm,

		eG8B8R8Triplanar420UNorm,

		eG10B10R10Biplanar420UNorm,
	};

	inline constexpr std::size_t FormatCount = static_cast<std::size_t>(std::to_underlying(format::eG10B10R10Biplanar420UNorm)) + 1;

	[[nodiscard]] constexpr std::uint32_t plane_count_of(const rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eG8B8R8Biplanar420UNorm:
		case format::eG10B10R10Biplanar420UNorm: return 2;
		case format::eG8B8R8Triplanar420UNorm:	 return 3;
		default:								 return 1;
		}
	}

	[[nodiscard]] constexpr bool is_multi_planar_format(const rhi::format format) AZO_NOEXCEPT
	{
		return plane_count_of(format) > 1;
	}

	[[nodiscard]] constexpr rhi::format plane_format_of(const rhi::format format, const std::uint32_t plane) AZO_NOEXCEPT
	{
		if (plane >= plane_count_of(format))
		{
			return format::eUndefined;
		}

		switch (format)
		{
		case format::eG8B8R8Biplanar420UNorm:	 return plane == 0 ? format::eR8UNorm : format::eRG8UNorm;
		case format::eG8B8R8Triplanar420UNorm:	 return format::eR8UNorm;
		case format::eG10B10R10Biplanar420UNorm: return plane == 0 ? format::eR16UInt : format::eRG16Float;
		default:								 return format;
		}
	}

	[[nodiscard]] constexpr std::uint32_t plane_extent_divisor_of(const rhi::format format, const std::uint32_t plane) AZO_NOEXCEPT
	{
		if (plane == 0 || plane >= plane_count_of(format))
		{
			return 1;
		}

		switch (format)
		{
		case format::eG8B8R8Biplanar420UNorm:
		case format::eG8B8R8Triplanar420UNorm:
		case format::eG10B10R10Biplanar420UNorm: return 2;
		default:								 return 1;
		}
	}

	[[nodiscard]] constexpr bool is_depth_format(rhi::format format) AZO_NOEXCEPT
	{
		return format == format::eD16UNorm || format == format::eD24UNormS8UInt || format == format::eD32Float || format == format::eD32FloatS8UInt ||
			   format == format::eX8D24UNorm;
	}

	enum class texture_type : std::uint8_t
	{
		eTex1D,
		eTex2D,
		eTex3D,

		eTexCube,
	};

	enum class sample_count : std::uint8_t
	{
		e1	= 1,
		e2	= 2,
		e4	= 4,
		e8	= 8,
		e16 = 16,
	};

	enum class primitive_topology : std::uint8_t
	{
		ePointList,
		eLineList,
		eLineStrip,
		eTriangleList,
		eTriangleStrip,

		ePatchList,
	};

	enum class fill_mode : std::uint8_t
	{
		eSolid,
		eWireframe,
	};

	enum class cull_mode : std::uint8_t
	{
		eNone,
		eFront,
		eBack,
	};

	enum class front_face : std::uint8_t
	{
		eCounterClockwise,
		eClockwise,
	};

	enum class compare_op : std::uint8_t
	{
		eNever,
		eLess,
		eEqual,
		eLessOrEqual,
		eGreater,
		eNotEqual,
		eGreaterOrEqual,
		eAlways,
	};

	enum class stencil_op : std::uint8_t
	{
		eKeep,
		eZero,
		eReplace,
		eIncrementClamp,
		eDecrementClamp,
		eInvert,
		eIncrementWrap,
		eDecrementWrap,
	};

	enum class blend_factor : std::uint8_t
	{
		eZero,
		eOne,
		eSrcColor,
		eOneMinusSrcColor,
		eDstColor,
		eOneMinusDstColor,
		eSrcAlpha,
		eOneMinusSrcAlpha,
		eDstAlpha,
		eOneMinusDstAlpha,

		eConstantColor,

		eOneMinusConstantColor,

		eConstantAlpha,

		eOneMinusConstantAlpha,
	};

	enum class blend_op : std::uint8_t
	{
		eAdd,
		eSubtract,
		eReverseSubtract,
		eMin,
		eMax,
	};

	enum class load_op : std::uint8_t
	{
		eLoad,
		eClear,

		eDontCare, //!< The pass can discard the attachment's previous contents.
	};

	enum class store_op : std::uint8_t
	{
		eStore,

		eDontCare, //!< Later passes cannot rely on the attachment's contents.
	};

	enum class present_mode : std::uint8_t
	{
		eFifo,

		eFifoRelaxed,

		eMailbox,

		eImmediate,
	};

	struct extent_2d final
	{
		std::uint32_t width	 = 0;
		std::uint32_t height = 0;
	};

} // namespace azo::rhi

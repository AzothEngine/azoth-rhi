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
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>

namespace azo::rhi::detail_rhi
{
	[[nodiscard]] constexpr std::uint32_t max_mip_levels(const std::uint32_t width, const std::uint32_t height, const std::uint32_t depth = 0) AZO_NOEXCEPT
	{
		const std::uint32_t largest = (std::max)({ width, height, depth });

		return static_cast<std::uint32_t>(std::bit_width(largest));
	}

	struct resolved_subresource_range final
	{
		std::uint32_t baseMip	 = 0;
		std::uint32_t mipCount	 = 0;
		std::uint32_t baseLayer	 = 0;
		std::uint32_t layerCount = 0;

		[[nodiscard]] constexpr bool is_empty() const AZO_NOEXCEPT
		{
			return mipCount == 0 || layerCount == 0;
		}
	};

	[[nodiscard]] constexpr resolved_subresource_range resolve_subresource_range(
		const texture_subresource_range & range, std::uint32_t mipLevels, std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		resolved_subresource_range out{};
		out.baseMip	  = range.baseMip;
		out.baseLayer = range.baseLayer;

		if (range.baseMip >= mipLevels || range.baseLayer >= arrayLayers)
		{
			return out;
		}

		const std::uint32_t remainingMips	= mipLevels - range.baseMip;
		const std::uint32_t remainingLayers = arrayLayers - range.baseLayer;

		out.mipCount   = range.mipCount == AllMips ? remainingMips : range.mipCount;
		out.layerCount = range.layerCount == AllLayers ? remainingLayers : range.layerCount;

		out.mipCount   = out.mipCount < remainingMips ? out.mipCount : remainingMips;
		out.layerCount = out.layerCount < remainingLayers ? out.layerCount : remainingLayers;

		return out;
	}

	// Ordered so a list's verdict is the largest of its entries' verdicts.
	enum class work_verdict : std::uint8_t
	{
		eNothingToDo,
		eFits,
		eRefused,
	};

	[[nodiscard]] constexpr bool covers_whole_texture(const resolved_subresource_range & range, std::uint32_t mipLevels, std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		return range.baseMip == 0 && range.baseLayer == 0 && range.mipCount == mipLevels && range.layerCount == arrayLayers;
	}

	[[nodiscard]] constexpr bool is_empty(const extent_3d & extent) AZO_NOEXCEPT
	{
		return extent.width == 0 || extent.height == 0 || extent.depth == 0;
	}

	[[nodiscard]] constexpr bool is_empty(const texture_subresource & subresource) AZO_NOEXCEPT
	{
		return subresource.aspects.bits() == 0;
	}

	[[nodiscard]] constexpr bool is_empty(const buffer_texture_copy & region) AZO_NOEXCEPT
	{
		return is_empty(region.textureExtent) || is_empty(region.subresource);
	}

	[[nodiscard]] constexpr bool is_empty(const texture_copy & region) AZO_NOEXCEPT
	{
		return is_empty(region.extent) || is_empty(region.srcSubresource) || is_empty(region.dstSubresource);
	}

	[[nodiscard]] constexpr bool is_empty(const texture_resolve & region) AZO_NOEXCEPT
	{
		return is_empty(region.extent) || is_empty(region.srcSubresource) || is_empty(region.dstSubresource);
	}

	static_assert(!is_empty(buffer_texture_copy{}) && !is_empty(texture_copy{}) && !is_empty(texture_resolve{}));
	static_assert(is_empty(buffer_texture_copy{ .subresource = { .aspects = {} } }));
	static_assert(is_empty(texture_copy{ .srcSubresource = { .aspects = {} } }) && is_empty(texture_copy{ .dstSubresource = { .aspects = {} } }));
	static_assert(is_empty(texture_resolve{ .srcSubresource = { .aspects = {} } }) && is_empty(texture_resolve{ .dstSubresource = { .aspects = {} } }));

	[[nodiscard]] constexpr bool is_empty(const texture_subresource_range & range) AZO_NOEXCEPT
	{
		return range.mipCount == 0 || range.layerCount == 0 || range.aspects.bits() == 0;
	}

	static_assert(!is_empty(texture_subresource_range{ .mipCount = AllMips }) && !is_empty(texture_subresource_range{ .layerCount = AllLayers }));
	static_assert(is_empty(texture_subresource_range{ .aspects = {} }));

	template <class Region>
	[[nodiscard]] constexpr bool is_empty(const std::span<const Region> regions) AZO_NOEXCEPT
	{
		return std::ranges::all_of(regions,
			[](const Region & region)
			{
				return is_empty(region);
			});
	}

	inline constexpr const char * SubresourceRangeRule =
		"a non-empty subresource range starts inside the texture and an explicit mip or layer count stays inside it";

	[[nodiscard]] constexpr work_verdict judge_subresource_range(
		const texture_subresource_range & range, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		const bool sentinelPastTheEnd =
			(range.mipCount == AllMips && range.baseMip >= mipLevels) || (range.layerCount == AllLayers && range.baseLayer >= arrayLayers);
		if (is_empty(range) || sentinelPastTheEnd)
		{
			return work_verdict::eNothingToDo;
		}

		if (range.baseMip >= mipLevels || range.baseLayer >= arrayLayers)
		{
			return work_verdict::eRefused;
		}

		const bool mipsFit	 = range.mipCount == AllMips || range.mipCount <= mipLevels - range.baseMip;
		const bool layersFit = range.layerCount == AllLayers || range.layerCount <= arrayLayers - range.baseLayer;

		return mipsFit && layersFit ? work_verdict::eFits : work_verdict::eRefused;
	}

	[[nodiscard]] constexpr work_verdict judge_subresource_ranges(
		const std::span<const texture_subresource_range> ranges, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		work_verdict verdict = work_verdict::eNothingToDo;
		for (const texture_subresource_range & range : ranges)
		{
			verdict = (std::max)(verdict, judge_subresource_range(range, mipLevels, arrayLayers));
		}

		return verdict;
	}

	inline constexpr const char * ViewRangeRule =
		"a texture view takes at least one aspect, one mip and one layer and stays inside the source texture, and AllMips and "
		"AllLayers are barrier counts so a view has to name how many levels and layers it takes";

	[[nodiscard]] constexpr bool view_range_fits(
		const texture_subresource_range & range, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		if (range.mipCount == AllMips || range.layerCount == AllLayers || is_empty(range))
		{
			return false;
		}

		return judge_subresource_range(range, mipLevels, arrayLayers) == work_verdict::eFits;
	}

	static_assert(!view_range_fits(texture_subresource_range{ .mipCount = 0 }, 1, 1) && view_range_fits(texture_subresource_range{}, 1, 1));
	static_assert(!view_range_fits(texture_subresource_range{ .aspects = {} }, 1, 1));
	static_assert(judge_subresource_range(
					  texture_subresource_range{
						  .aspects = {},
						  .baseMip = 9,
					  },
					  1, 1) == work_verdict::eNothingToDo);

	inline constexpr const char * CubeViewRule = "a cube view takes exactly six layers and a cube array view takes a multiple of six";

	[[nodiscard]] constexpr const char * view_range_refusal(
		const texture_view_type type, const texture_subresource_range & range, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		if (!view_range_fits(range, mipLevels, arrayLayers))
		{
			return ViewRangeRule;
		}

		if ((type == texture_view_type::eTexCube && range.layerCount != 6) || (type == texture_view_type::eTexCubeArray && range.layerCount % 6 != 0))
		{
			return CubeViewRule;
		}

		return nullptr;
	}

	static_assert(view_range_refusal(texture_view_type::eTexCube, texture_subresource_range{ .layerCount = 6 }, 1, 6) == nullptr);
	static_assert(view_range_refusal(texture_view_type::eTexCube,
					  texture_subresource_range{
						  .baseLayer  = 6,
						  .layerCount = 6,
					  },
					  1, 12) == nullptr);
	static_assert(view_range_refusal(texture_view_type::eTexCube, texture_subresource_range{ .layerCount = 12 }, 1, 12) == CubeViewRule);
	static_assert(view_range_refusal(texture_view_type::eTexCubeArray, texture_subresource_range{ .layerCount = 12 }, 1, 12) == nullptr);
	static_assert(view_range_refusal(texture_view_type::eTexCubeArray, texture_subresource_range{ .layerCount = 7 }, 1, 12) == CubeViewRule);
	static_assert(view_range_refusal(texture_view_type::eTexCubeArray, texture_subresource_range{ .layerCount = 0 }, 1, 12) == ViewRangeRule);
	static_assert(view_range_refusal(texture_view_type::eTex2DArray, texture_subresource_range{ .layerCount = 7 }, 1, 12) == nullptr);

	inline constexpr const char * ClearFormatRule =
		"clearTexture clears color, so the texture cannot have a depth, stencil, block compressed or multi-planar format";

	[[nodiscard]] constexpr bool clears_as_color(const rhi::format format) AZO_NOEXCEPT
	{
		return !is_depth_format(format) && !is_compressed_format(format) && !is_multi_planar_format(format);
	}

	inline constexpr const char * ClearRangeRule =
		"a non-empty clearTexture range names the color aspect and no other, starts inside the texture and an explicit mip or layer count stays inside it";

	[[nodiscard]] constexpr work_verdict judge_clear_range(
		const texture_subresource_range & range, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		const work_verdict verdict = judge_subresource_range(range, mipLevels, arrayLayers);
		const bool colorOnly	   = range.aspects == flags<texture_aspect>(texture_aspect::eColor);

		return verdict == work_verdict::eFits && !colorOnly ? work_verdict::eRefused : verdict;
	}

	[[nodiscard]] constexpr work_verdict judge_clear_ranges(
		const std::span<const texture_subresource_range> ranges, const std::uint32_t mipLevels, const std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		work_verdict verdict = work_verdict::eNothingToDo;
		for (const texture_subresource_range & range : ranges)
		{
			verdict = (std::max)(verdict, judge_clear_range(range, mipLevels, arrayLayers));
		}

		return verdict;
	}

	static_assert(judge_clear_range(texture_subresource_range{ .aspects = texture_aspect::eDepth }, 1, 1) == work_verdict::eRefused);
	static_assert(judge_clear_range(texture_subresource_range{ .aspects = {} }, 1, 1) == work_verdict::eNothingToDo);
	static_assert(judge_clear_range(texture_subresource_range{ .aspects = texture_aspect::ePlane0 }, 1, 1) == work_verdict::eRefused);
	static_assert(judge_clear_range(texture_subresource_range{}, 1, 1) == work_verdict::eFits);
	static_assert(!clears_as_color(format::eD32Float) && !clears_as_color(format::eBC1RGBAUNorm) && clears_as_color(format::eRGBA8UNorm));
	static_assert(!clears_as_color(format::eG8B8R8Biplanar420UNorm));
	static_assert(judge_clear_range(
					  texture_subresource_range{
						  .aspects	= texture_aspect::eDepth,
						  .mipCount = 0,
					  },
					  1, 1) == work_verdict::eNothingToDo);

	static_assert(judge_subresource_ranges(
					  azo::array{
						  texture_subresource_range{
							  .baseMip	= 9,
							  .mipCount = 0,
						  },
						  texture_subresource_range{
							  .baseMip	= 1,
							  .mipCount = AllMips,
						  },
					  },
					  1, 1) == work_verdict::eNothingToDo);
	static_assert(judge_subresource_range(
					  texture_subresource_range{
						  .baseMip	= 1,
						  .mipCount = 1,
					  },
					  1, 1) == work_verdict::eRefused);

	inline constexpr const char * BlitBoxRule =
		"a non-empty blit box names a mip and layer its texture has and stays inside that mip, spanning z 0 to 1 on a 1D "
		"or 2D texture and also y 0 to 1 on a 1D texture";

	struct blit_texture final
	{
		texture_type type = texture_type::eTex2D;
		extent_3d extent{};
		std::uint32_t mipLevels	  = 1;
		std::uint32_t arrayLayers = 1;
	};

	[[nodiscard]] constexpr std::uint32_t mip_extent(const std::uint32_t base, const std::uint32_t mip) AZO_NOEXCEPT
	{
		return mip < 32 ? (std::max)(base >> mip, 1u) : 1u;
	}

	[[nodiscard]] constexpr bool blit_box_is_flat(const azo::array<offset_3d, 2> & box, const texture_type type) AZO_NOEXCEPT
	{
		const offset_3d & first	 = azo::get<0>(box);
		const offset_3d & second = azo::get<1>(box);
		if (first.x == second.x)
		{
			return true;
		}

		if (type == texture_type::eTex1D)
		{
			return false;
		}

		return first.y == second.y || (type == texture_type::eTex3D && first.z == second.z);
	}

	[[nodiscard]] constexpr bool blit_box_fits(
		const azo::array<offset_3d, 2> & box, const texture_subresource & subresource, const blit_texture & texture) AZO_NOEXCEPT
	{
		if (subresource.mip >= texture.mipLevels || subresource.layer >= texture.arrayLayers)
		{
			return false;
		}

		const offset_3d & first	 = azo::get<0>(box);
		const offset_3d & second = azo::get<1>(box);
		if (texture.type != texture_type::eTex3D && (first.z != 0 || second.z != 1))
		{
			return false;
		}

		if (texture.type == texture_type::eTex1D && (first.y != 0 || second.y != 1))
		{
			return false;
		}

		const std::uint32_t width  = mip_extent(texture.extent.width, subresource.mip);
		const std::uint32_t height = mip_extent(texture.extent.height, subresource.mip);
		const std::uint32_t depth  = mip_extent(texture.extent.depth, subresource.mip);
		const auto inside		   = [](const std::int32_t at, const std::uint32_t limit)
		{
			return at >= 0 && static_cast<std::uint32_t>(at) <= limit;
		};

		return std::ranges::all_of(box,
			[&](const offset_3d & corner)
			{
				return inside(corner.x, width) && inside(corner.y, height) && inside(corner.z, depth);
			});
	}

	[[nodiscard]] constexpr work_verdict judge_blit(const texture_blit & region, const blit_texture & source, const blit_texture & target) AZO_NOEXCEPT
	{
		if (blit_box_is_flat(region.dstOffsets, target.type) || is_empty(region.srcSubresource) || is_empty(region.dstSubresource))
		{
			return work_verdict::eNothingToDo;
		}

		const bool fits = blit_box_fits(region.srcOffsets, region.srcSubresource, source) && blit_box_fits(region.dstOffsets, region.dstSubresource, target);

		return fits ? work_verdict::eFits : work_verdict::eRefused;
	}

	[[nodiscard]] constexpr work_verdict judge_blits(
		const std::span<const texture_blit> regions, const blit_texture & source, const blit_texture & target) AZO_NOEXCEPT
	{
		work_verdict verdict = work_verdict::eNothingToDo;
		for (const texture_blit & region : regions)
		{
			verdict = (std::max)(verdict, judge_blit(region, source, target));
		}

		return verdict;
	}

	inline constexpr const char * BufferRangeRule = "a non-empty buffer range starts inside the buffer and an explicit size stays inside it";

	[[nodiscard]] constexpr work_verdict judge_buffer_range(const std::uint64_t offset, const std::uint64_t size, const std::uint64_t bufferSize) AZO_NOEXCEPT
	{
		// Adopted buffers with unknown size skip the bounds check.
		if (bufferSize == 0)
		{
			return size == 0 ? work_verdict::eNothingToDo : work_verdict::eFits;
		}

		if (size == 0 || (size == WholeSize && offset >= bufferSize))
		{
			return work_verdict::eNothingToDo;
		}

		if (offset >= bufferSize)
		{
			return work_verdict::eRefused;
		}

		return size == WholeSize || size <= bufferSize - offset ? work_verdict::eFits : work_verdict::eRefused;
	}

	static_assert(judge_buffer_range(0, WholeSize, 16) == work_verdict::eFits && judge_buffer_range(8, 8, 16) == work_verdict::eFits);
	static_assert(judge_buffer_range(0, 0, 16) == work_verdict::eNothingToDo && judge_buffer_range(32, 0, 16) == work_verdict::eNothingToDo);
	static_assert(judge_buffer_range(16, WholeSize, 16) == work_verdict::eNothingToDo);
	static_assert(judge_buffer_range(16, 4, 16) == work_verdict::eRefused && judge_buffer_range(8, 12, 16) == work_verdict::eRefused);
	static_assert(judge_buffer_range(0, WholeSize, 0) == work_verdict::eFits && judge_buffer_range(64, 16, 0) == work_verdict::eFits);
	static_assert(judge_buffer_range(0, 0, 0) == work_verdict::eNothingToDo);

	inline constexpr std::uint64_t BufferFillWord = 4;

	inline constexpr const char * BufferFillRule =
		"a non-empty clearBuffer needs an offset and size that are multiples of 4 and stay inside the buffer, or WholeSize";

	struct buffer_fill final
	{
		work_verdict verdict = work_verdict::eNothingToDo;
		std::uint64_t bytes	 = 0;
	};

	[[nodiscard]] constexpr buffer_fill resolve_buffer_fill(const std::uint64_t offset, const std::uint64_t size, const std::uint64_t bufferSize) AZO_NOEXCEPT
	{
		if (size == WholeSize)
		{
			const std::uint64_t bytes = offset < bufferSize ? (bufferSize - offset) / BufferFillWord * BufferFillWord : 0;
			if (bytes == 0)
			{
				return {};
			}

			return offset % BufferFillWord != 0 ? buffer_fill{ .verdict = work_verdict::eRefused }
												: buffer_fill{
													  .verdict = work_verdict::eFits,
													  .bytes   = bytes,
												  };
		}

		if (size == 0)
		{
			return {};
		}

		if (offset % BufferFillWord != 0 || size % BufferFillWord != 0 || offset > bufferSize || size > bufferSize - offset)
		{
			return buffer_fill{ .verdict = work_verdict::eRefused };
		}

		return buffer_fill{
			.verdict = work_verdict::eFits,
			.bytes	 = size,
		};
	}

	static_assert(resolve_buffer_fill(0, WholeSize, BufferFillWord).bytes == BufferFillWord);
	static_assert(resolve_buffer_fill(2, 0, BufferFillWord).verdict == work_verdict::eNothingToDo);
	static_assert(resolve_buffer_fill(BufferFillWord * 2, 0, BufferFillWord).verdict == work_verdict::eNothingToDo);
	static_assert(resolve_buffer_fill(BufferFillWord, WholeSize, BufferFillWord).verdict == work_verdict::eNothingToDo);
	static_assert(resolve_buffer_fill(2, BufferFillWord, BufferFillWord * 2).verdict == work_verdict::eRefused);
} // namespace azo::rhi::detail_rhi

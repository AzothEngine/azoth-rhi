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

#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace rhi = azo::rhi;

namespace
{

	TEST(FormatInfo, UncompressedFormatsAreOneTexelBlocks)
	{
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eR8UNorm).bytesPerBlock, 1u);
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eD16UNorm).bytesPerBlock, 2u);
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eRGBA8UNorm).bytesPerBlock, 4u);
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eRGBA16Float).bytesPerBlock, 8u);
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eRGBA32Float).bytesPerBlock, 16u);
		EXPECT_FALSE(rhi::detail_rhi::is_compressed_format(rhi::format::eRGBA8UNorm));
	}

	TEST(FormatInfo, ThreeChannelFloatIsTwelveBytesNotFour)
	{
		EXPECT_EQ(rhi::detail_rhi::block_info_of(rhi::format::eRGB32Float).bytesPerBlock, 12u);
	}

	TEST(FormatInfo, BlockCompressedFormatsCarryTheirBlockShape)
	{
		for (const rhi::format format : { rhi::format::eBC1RGBAUNorm, rhi::format::eBC3UNorm, rhi::format::eBC7Srgb, rhi::format::eBC6HSFloat })
		{
			const rhi::detail_rhi::format_block_info info = rhi::detail_rhi::block_info_of(format);
			EXPECT_EQ(info.blockWidth, 4u);
			EXPECT_EQ(info.blockHeight, 4u);
			EXPECT_TRUE(rhi::detail_rhi::is_compressed_format(format));
		}
	}

	TEST(FormatInfo, BC1IsHalfTheRowPitchOfTheOtherBlockFormats)
	{
		constexpr std::uint32_t width = 64;

		EXPECT_EQ(rhi::detail_rhi::tight_row_pitch(rhi::format::eBC1RGBAUNorm, width), 128u) << "16 blocks of 8 bytes";
		EXPECT_EQ(rhi::detail_rhi::tight_row_pitch(rhi::format::eBC7UNorm, width), 256u) << "16 blocks of 16 bytes";
		EXPECT_EQ(rhi::detail_rhi::tight_row_pitch(rhi::format::eRGBA8UNorm, width), 256u) << "the coincidence BC7 shares";
	}

	TEST(FormatInfo, PartialBlocksRoundUp)
	{
		EXPECT_EQ(rhi::detail_rhi::block_columns(rhi::format::eBC1RGBAUNorm, 1), 1u);
		EXPECT_EQ(rhi::detail_rhi::block_columns(rhi::format::eBC1RGBAUNorm, 5), 2u);
		EXPECT_EQ(rhi::detail_rhi::block_rows(rhi::format::eBC1RGBAUNorm, 5), 2u);
	}

	TEST(FormatInfo, SlicePitchCountsBlockRowsNotTexelRows)
	{
		EXPECT_EQ(rhi::detail_rhi::tight_slice_pitch(rhi::format::eBC1RGBAUNorm, 64, 64), 128u * 16u);
		EXPECT_EQ(rhi::detail_rhi::tight_slice_pitch(rhi::format::eRGBA8UNorm, 64, 64), 256u * 64u);
	}

	TEST(FormatInfo, CombinedDepthStencilHasNoSingleLinearLayout)
	{
		EXPECT_FALSE(rhi::detail_rhi::has_linear_layout(rhi::format::eD24UNormS8UInt));
		EXPECT_FALSE(rhi::detail_rhi::has_linear_layout(rhi::format::eD32FloatS8UInt));
		EXPECT_TRUE(rhi::detail_rhi::has_linear_layout(rhi::format::eD32Float)) << "depth only is a plain linear format";
	}

	TEST(Subresource, CountSentinelsResolveAgainstTheResource)
	{
		const rhi::texture_subresource_range range
		{
			.baseMip	= 0,
			.mipCount	= rhi::AllMips,
			.baseLayer	= 0,
			.layerCount = rhi::AllLayers,
		};
		const rhi::detail_rhi::resolved_subresource_range resolved = rhi::detail_rhi::resolve_subresource_range(range, 8, 6);

		EXPECT_EQ(resolved.mipCount, 8u);
		EXPECT_EQ(resolved.layerCount, 6u);
		EXPECT_TRUE(rhi::detail_rhi::covers_whole_texture(resolved, 8, 6));
	}

	TEST(Subresource, ASentinelOnASubrangeResolvesToWhatRemains)
	{
		const rhi::texture_subresource_range range
		{
			.baseMip	= 2,
			.mipCount	= rhi::AllMips,
			.baseLayer	= 3,
			.layerCount = 1,
		};
		const rhi::detail_rhi::resolved_subresource_range resolved = rhi::detail_rhi::resolve_subresource_range(range, 8, 6);

		EXPECT_EQ(resolved.mipCount, 6u) << "8 mips less the 2 skipped";
		EXPECT_EQ(resolved.layerCount, 1u);
		EXPECT_FALSE(rhi::detail_rhi::covers_whole_texture(resolved, 8, 6));
	}

	TEST(Subresource, AnOverlongExplicitCountIsClamped)
	{
		const rhi::texture_subresource_range range
		{
			.baseMip	= 1,
			.mipCount	= 99,
			.baseLayer	= 0,
			.layerCount = 99,
		};
		const rhi::detail_rhi::resolved_subresource_range resolved = rhi::detail_rhi::resolve_subresource_range(range, 4, 2);

		EXPECT_EQ(resolved.mipCount, 3u);
		EXPECT_EQ(resolved.layerCount, 2u);
	}

	TEST(Subresource, AnEmptyRangeIsNothingToDoAnywhereAndOnlyAnExplicitCountPastTheEndIsRefused)
	{
		const auto range = [](const std::uint32_t baseMip, const std::uint32_t mipCount, const std::uint32_t baseLayer, const std::uint32_t layerCount)
		{
			return rhi::texture_subresource_range{
				.baseMip	= baseMip,
				.mipCount	= mipCount,
				.baseLayer	= baseLayer,
				.layerCount = layerCount,
			};
		};

		const auto judge = [](const rhi::texture_subresource_range & subresources)
		{
			return rhi::detail_rhi::judge_subresource_range(subresources, 4, 6);
		};
		using rhi::detail_rhi::work_verdict;

		EXPECT_EQ(judge(range(1, 3, 2, 4)), work_verdict::eFits);
		EXPECT_EQ(judge(range(3, rhi::AllMips, 5, rhi::AllLayers)), work_verdict::eFits);
		EXPECT_EQ(judge(range(4, rhi::AllMips, 0, 1)), work_verdict::eNothingToDo);
		EXPECT_EQ(judge(range(0, 1, 6, rhi::AllLayers)), work_verdict::eNothingToDo);
		EXPECT_EQ(judge(range(9, 0, 0, 1)), work_verdict::eNothingToDo);
		EXPECT_EQ(judge(range(0, 1, 9, 0)), work_verdict::eNothingToDo);
		EXPECT_EQ(judge(range(4, 1, 0, 1)), work_verdict::eRefused);
		EXPECT_EQ(judge(range(1, 4, 0, 1)), work_verdict::eRefused);
		EXPECT_EQ(judge(range(0, 1, 5, 2)), work_verdict::eRefused);
	}

	TEST(Subresource, ABlitBoxIsEmptyOnlyInTheDimensionsItsTextureHas)
	{
		const auto box = [](const std::int32_t width, const std::int32_t height, const std::int32_t firstZ, const std::int32_t lastZ)
		{
			return azo::array{
				rhi::offset_3d{ .z = firstZ },
				rhi::offset_3d{
					.x = width,
					.y = height,
					.z = lastZ,
				},
			};
		};
		const auto blit = [&](const azo::array<rhi::offset_3d, 2> & dst)
		{
			rhi::texture_blit region{};
			region.srcOffsets = box(64, 64, 0, 1);
			region.dstOffsets = dst;
			return region;
		};
		using rhi::detail_rhi::judge_blit;
		using rhi::detail_rhi::work_verdict;
		constexpr rhi::detail_rhi::blit_texture Tex2D
		{
			.type	= rhi::texture_type::eTex2D,
			.extent = {
				.width	= 64,
				.height = 64,
			},
		};

		constexpr rhi::detail_rhi::blit_texture Tex1D
		{
			.type	= rhi::texture_type::eTex1D,
			.extent = { .width = 64 },
		};

		constexpr rhi::detail_rhi::blit_texture Tex3D
		{
			.type	= rhi::texture_type::eTex3D,
			.extent = {
				.width	= 64,
				.height = 64,
				.depth	= 4,
			},
		};

		EXPECT_EQ(judge_blit(blit(box(64, 64, 0, 1)), Tex2D, Tex2D), work_verdict::eFits);
		EXPECT_EQ(judge_blit(blit(box(64, 64, 0, 0)), Tex2D, Tex2D), work_verdict::eRefused) << "a 2D box with no depth span is not empty";
		EXPECT_EQ(judge_blit(blit(box(0, 64, 0, 0)), Tex2D, Tex2D), work_verdict::eNothingToDo);
		EXPECT_EQ(judge_blit(blit(box(64, 0, 0, 1)), Tex2D, Tex2D), work_verdict::eNothingToDo);
		EXPECT_EQ(judge_blit(blit(box(64, 0, 0, 0)), Tex2D, Tex1D), work_verdict::eRefused) << "a 1D box with no height is not empty";
		EXPECT_EQ(judge_blit(blit(box(64, 64, 0, 0)), Tex2D, Tex3D), work_verdict::eNothingToDo);
	}

	TEST(Subresource, ABlitBoxFitsOnlyInsideTheMipAndLayerItNames)
	{
		constexpr rhi::detail_rhi::blit_texture Mipped
		{
			.type	= rhi::texture_type::eTex2D,
			.extent = {
				.width	= 64,
				.height = 64,
			},
			.mipLevels = 2,
		};

		const auto blit = [](const std::uint32_t dstMip, const std::uint32_t dstLayer, const std::int32_t first, const std::int32_t last)
		{
			rhi::texture_blit region{};
			region.srcOffsets.at(1) = rhi::offset_3d{
				.x = 64,
				.y = 64,
				.z = 1,
			};
			region.dstSubresource.mip	= dstMip;
			region.dstSubresource.layer = dstLayer;
			region.dstOffsets.at(0)		= rhi::offset_3d{
				.x = first,
				.y = first,
			};
			region.dstOffsets.at(1) = rhi::offset_3d{
				.x = last,
				.y = last,
				.z = 1,
			};

			return region;
		};
		using rhi::detail_rhi::judge_blit;
		using rhi::detail_rhi::work_verdict;

		EXPECT_EQ(judge_blit(blit(0, 0, 0, 64), Mipped, Mipped), work_verdict::eFits);
		EXPECT_EQ(judge_blit(blit(0, 0, 64, 0), Mipped, Mipped), work_verdict::eFits) << "a mirrored box inside the mip";
		EXPECT_EQ(judge_blit(blit(0, 0, 0, 65), Mipped, Mipped), work_verdict::eRefused);
		EXPECT_EQ(judge_blit(blit(0, 0, -1, 64), Mipped, Mipped), work_verdict::eRefused);
		EXPECT_EQ(judge_blit(blit(1, 0, 0, 32), Mipped, Mipped), work_verdict::eFits);
		EXPECT_EQ(judge_blit(blit(1, 0, 0, 64), Mipped, Mipped), work_verdict::eRefused) << "a box sized for mip 0 on mip 1";
		EXPECT_EQ(judge_blit(blit(2, 0, 0, 1), Mipped, Mipped), work_verdict::eRefused) << "a mip the texture does not have";
		EXPECT_EQ(judge_blit(blit(0, 1, 0, 64), Mipped, Mipped), work_verdict::eRefused) << "a layer the texture does not have";
		EXPECT_EQ(judge_blit(blit(9, 9, 0, 0), Mipped, Mipped), work_verdict::eNothingToDo) << "an empty box at a bad position";
	}

	TEST(Subresource, ABaseBeyondTheResourceLeavesNothingToDo)
	{
		const rhi::texture_subresource_range range
		{
			.baseMip	= 9,
			.mipCount	= rhi::AllMips,
			.baseLayer	= 0,
			.layerCount = 1,
		};
		EXPECT_TRUE(rhi::detail_rhi::resolve_subresource_range(range, 8, 6).is_empty());
	}

} // namespace

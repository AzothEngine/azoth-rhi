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

#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint> // NOLINT
#include <type_traits>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	TEST(SampleCount, EnumeratorsEqualTheirSampleCounts)
	{
		static_assert(std::to_underlying(rhi::sample_count::e1) == 1);
		static_assert(std::to_underlying(rhi::sample_count::e2) == 2);
		static_assert(std::to_underlying(rhi::sample_count::e4) == 4);
		static_assert(std::to_underlying(rhi::sample_count::e8) == 8);
		static_assert(std::to_underlying(rhi::sample_count::e16) == 16);

		SUCCEED();
	}

	TEST(Format, UndefinedIsZeroSoADefaultDescNamesNoFormat)
	{
		static_assert(std::to_underlying(rhi::format::eUndefined) == 0);

		constexpr rhi::texture_desc texture{};
		static_assert(texture.format == rhi::format::eUndefined);

		SUCCEED();
	}

	TEST(IsDepthFormat, IdentifiesExactlyTheDepthAndDepthStencilFormats)
	{
		static_assert(rhi::is_depth_format(rhi::format::eD16UNorm));
		static_assert(rhi::is_depth_format(rhi::format::eD24UNormS8UInt));
		static_assert(rhi::is_depth_format(rhi::format::eD32Float));
		static_assert(rhi::is_depth_format(rhi::format::eD32FloatS8UInt));
		static_assert(rhi::is_depth_format(rhi::format::eX8D24UNorm));

		SUCCEED();
	}

	TEST(IsDepthFormat, RejectsColorFormatsIncludingTheOnesThatLookNumericallySimilar)
	{
		static_assert(!rhi::is_depth_format(rhi::format::eUndefined));
		static_assert(!rhi::is_depth_format(rhi::format::eRGBA8UNorm));
		static_assert(!rhi::is_depth_format(rhi::format::eBGRA8Srgb));

		static_assert(!rhi::is_depth_format(rhi::format::eR32Float));
		static_assert(!rhi::is_depth_format(rhi::format::eR16Float));

		static_assert(!rhi::is_depth_format(rhi::format::eBC7UNorm));
		static_assert(!rhi::is_depth_format(rhi::format::eBC6HSFloat));

		SUCCEED();
	}

	TEST(IsDepthFormat, AgreesWithASweepOfEveryEnumeratorInTheRange)
	{
		constexpr azo::array depthFormats
		{
			rhi::format::eD16UNorm,
			rhi::format::eD24UNormS8UInt,
			rhi::format::eD32Float,
			rhi::format::eD32FloatS8UInt,
			rhi::format::eX8D24UNorm,
		};

		for (std::uint16_t value = 0; value <= std::to_underlying(rhi::format::eBC6HSFloat); ++value)
		{
			const auto format = static_cast<rhi::format>(value);
			const bool listed = std::ranges::find(depthFormats, format) != depthFormats.end();
			EXPECT_EQ(rhi::is_depth_format(format), listed) << "format enumerator " << value << " disagrees with the depth format list";
		}
	}

	TEST(PublicEnums, KeepTheUnderlyingTypesTheDescsWereSizedFor)
	{
		static_assert(std::is_same_v<std::underlying_type_t<rhi::queue_type>, std::uint8_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::format>, std::uint16_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::texture_type>, std::uint8_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::sample_count>, std::uint8_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::load_op>, std::uint8_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::store_op>, std::uint8_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::present_mode>, std::uint8_t>);

		static_assert(std::is_same_v<std::underlying_type_t<rhi::stage>, std::uint64_t>);
		static_assert(std::is_same_v<std::underlying_type_t<rhi::resource_use>, std::uint32_t>);

		SUCCEED();
	}

	TEST(FlagEnums, UsePowerOfTwoEnumeratorsSoNoTwoBitsOverlap)
	{
		constexpr azo::array bufferUsages
		{
			rhi::buffer_usage::eCopySrc,
			rhi::buffer_usage::eCopyDst,
			rhi::buffer_usage::eVertex,
			rhi::buffer_usage::eIndex,
			rhi::buffer_usage::eUniform,
			rhi::buffer_usage::eStorage,
			rhi::buffer_usage::eIndirect,
			rhi::buffer_usage::eShaderBindingTable,
			rhi::buffer_usage::eAccelerationStructureInput,
			rhi::buffer_usage::eAccelerationStructureStorage,
			rhi::buffer_usage::eSparseBinding,
		};

		std::uint32_t seen = 0;
		for (const rhi::buffer_usage usage : bufferUsages)
		{
			const auto bits = std::to_underlying(usage);
			EXPECT_EQ(bits & (bits - 1u), 0u) << "a buffer usage enumerator is not a single bit";
			EXPECT_EQ(seen & bits, 0u) << "two buffer usage enumerators share a bit";
			seen |= bits;
		}
	}

	TEST(FlagEnums, KeepTextureUsagesDistinctToo)
	{
		constexpr azo::array textureUsages
		{
			rhi::texture_usage::eCopySrc,
			rhi::texture_usage::eCopyDst,
			rhi::texture_usage::eSampled,
			rhi::texture_usage::eStorage,
			rhi::texture_usage::eColorAttachment,
			rhi::texture_usage::eDepthStencilAttachment,
			rhi::texture_usage::eTransientAttachment,
			rhi::texture_usage::ePresent,
			rhi::texture_usage::eSparseBinding,
		};

		std::uint32_t seen = 0;
		for (const rhi::texture_usage usage : textureUsages)
		{
			const auto bits = std::to_underlying(usage);
			EXPECT_EQ(bits & (bits - 1u), 0u) << "a texture usage enumerator is not a single bit";
			EXPECT_EQ(seen & bits, 0u) << "two texture usage enumerators share a bit";
			seen |= bits;
		}
	}

	TEST(FlagEnums, KeepStagesDistinct)
	{
		constexpr azo::array stages
		{
			rhi::stage::eIndirectFetch,
			rhi::stage::eVertexWork,
			rhi::stage::eFragmentShading,
			rhi::stage::eDepthStencil,
			rhi::stage::eColorOutput,
			rhi::stage::eCompute,
			rhi::stage::eCopy,
			rhi::stage::eResolve,
			rhi::stage::eHost,
			rhi::stage::eRayTracing,
			rhi::stage::eAccelBuild,
			rhi::stage::eAllGraphics,
			rhi::stage::eAllCommands,
		};

		std::uint64_t seen = 0;
		for (const rhi::stage stage : stages)
		{
			const auto bits = std::to_underlying(stage);
			EXPECT_EQ(bits & (bits - 1u), 0u) << "a stage enumerator is not a single bit";
			EXPECT_EQ(seen & bits, 0u) << "two stage enumerators share a bit";
			seen |= bits;
		}

		static_assert(std::to_underlying(rhi::stage::eNone) == 0, "eNone has to be the empty mask and not a bit");
	}

	TEST(FlagEnums, KeepResourceUsesDistinct)
	{
		constexpr azo::array uses
		{
			rhi::resource_use::eDiscard,
			rhi::resource_use::eIndirectArgs,
			rhi::resource_use::eVertexBuffer,
			rhi::resource_use::eIndexBuffer,
			rhi::resource_use::eUniformRead,
			rhi::resource_use::eSampledRead,
			rhi::resource_use::eStorageRead,
			rhi::resource_use::eStorageWrite,
			rhi::resource_use::eColorTarget,
			rhi::resource_use::eDepthStencilTarget,
			rhi::resource_use::eDepthStencilRead,
			rhi::resource_use::eCopySrc,
			rhi::resource_use::eCopyDst,
			rhi::resource_use::eResolveSrc,
			rhi::resource_use::eResolveDst,
			rhi::resource_use::eHostRead,
			rhi::resource_use::eHostWrite,
			rhi::resource_use::eAccelBuildInput,
			rhi::resource_use::eAccelRead,
			rhi::resource_use::eAccelWrite,
			rhi::resource_use::ePresent,
			rhi::resource_use::eAccelBuildScratch,
		};

		std::uint32_t seen = 0;
		for (const rhi::resource_use use : uses)
		{
			const auto bits = std::to_underlying(use);
			EXPECT_EQ(bits & (bits - 1u), 0u) << "a resource use enumerator is not a single bit";
			EXPECT_EQ(seen & bits, 0u) << "two resource use enumerators share a bit";
			seen |= bits;
		}

		static_assert(std::to_underlying(rhi::resource_use::eNone) == 0);
	}

	TEST(FlagEnums, KeepPipelineStatisticsDistinct)
	{
		constexpr azo::array statistics
		{
			rhi::pipeline_statistic::eInputAssemblyVertices,
			rhi::pipeline_statistic::eInputAssemblyPrimitives,
			rhi::pipeline_statistic::eVertexShaderInvocations,
			rhi::pipeline_statistic::eClippingInvocations,
			rhi::pipeline_statistic::eClippingPrimitives,
			rhi::pipeline_statistic::eFragmentShaderInvocations,
			rhi::pipeline_statistic::eComputeShaderInvocations,
		};

		std::uint32_t seen = 0;
		for (const rhi::pipeline_statistic statistic : statistics)
		{
			const auto bits = std::to_underlying(statistic);
			EXPECT_EQ(bits & (bits - 1u), 0u);
			EXPECT_EQ(seen & bits, 0u);
			seen |= bits;
		}
	}

	TEST(TextureAspect, KeepsTheThreeAspectsOnSeparateBits)
	{
		static_assert(std::to_underlying(rhi::texture_aspect::eColor) == 0b001);
		static_assert(std::to_underlying(rhi::texture_aspect::eDepth) == 0b010);
		static_assert(std::to_underlying(rhi::texture_aspect::eStencil) == 0b100);

		constexpr rhi::flags<rhi::texture_aspect> both = rhi::flags<rhi::texture_aspect>(rhi::texture_aspect::eDepth) | rhi::texture_aspect::eStencil;
		static_assert(both.contains(rhi::texture_aspect::eDepth));
		static_assert(both.contains(rhi::texture_aspect::eStencil));
		static_assert(!both.contains(rhi::texture_aspect::eColor));

		SUCCEED();
	}

	TEST(Sentinels, AreTheMaximumSoTheyNeverCollideWithARealValue)
	{
		static_assert(rhi::InvalidIndex == 0xffffffffu);
		static_assert(rhi::AllMips == 0xffffffffu);
		static_assert(rhi::AllLayers == 0xffffffffu);

		constexpr rhi::queue_ownership noTransfer{};
		static_assert(noTransfer.op == rhi::ownership_op::eNone);

		SUCCEED();
	}

} // namespace

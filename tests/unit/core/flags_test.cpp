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
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <gtest/gtest.h>

#include <concepts>
#include <cstdint> // NOLINT
#include <type_traits>

namespace rhi = azo::rhi;

namespace
{

	enum class sample : std::uint32_t // NOLINT(performance-enum-size): matches the width of the library's flag enums.
	{
		eNone	= 0,
		eFirst	= 1u << 0u,
		eSecond = 1u << 1u,
		eThird	= 1u << 2u,
	};

	using sample_flags = rhi::flags<sample>;

	TEST(FlagsType, IsATrivialValueTypeOverTheEnumUnderlyingType)
	{
		static_assert(std::same_as<sample_flags::underlying, std::uint32_t>);
		static_assert(sizeof(sample_flags) == sizeof(std::uint32_t));
		static_assert(std::is_trivially_copyable_v<sample_flags>);

		SUCCEED();
	}

	TEST(FlagsType, AcceptsOnlyEnums)
	{
		static_assert(rhi::flag_enum<sample>);
		static_assert(rhi::flag_enum<rhi::buffer_usage>);
		static_assert(rhi::flag_enum<rhi::texture_usage>);
		static_assert(rhi::flag_enum<rhi::stage>);
		static_assert(rhi::flag_enum<rhi::resource_use>);
		static_assert(rhi::flag_enum<rhi::shader_stage>);
		static_assert(!rhi::flag_enum<int>);
		static_assert(!rhi::flag_enum<unsigned>);

		SUCCEED();
	}

	TEST(FlagsValue, DefaultsToEmpty)
	{
		constexpr sample_flags flags;

		static_assert(flags.empty());
		static_assert(flags.bits() == 0);
		static_assert(!flags.contains(sample::eFirst));

		EXPECT_TRUE(flags.empty());
	}

	TEST(FlagsValue, ConvertsImplicitlyFromOneEnumerator)
	{
		static_assert(std::convertible_to<sample, sample_flags>);

		constexpr sample_flags flags = sample::eSecond;
		static_assert(flags.contains(sample::eSecond));
		static_assert(!flags.contains(sample::eFirst));

		EXPECT_FALSE(flags.empty());
	}

	TEST(FlagsValue, ConstructsExplicitlyFromARawBitPattern)
	{
		static_assert(!std::convertible_to<std::uint32_t, sample_flags>);

		constexpr sample_flags flags{ 0b101u };
		static_assert(flags.contains(sample::eFirst));
		static_assert(flags.contains(sample::eThird));
		static_assert(!flags.contains(sample::eSecond));

		EXPECT_EQ(flags.bits(), 0b101u);
	}

	TEST(FlagsContains, IsASubsetTestAndNotAnIntersectionTest)
	{
		constexpr sample_flags one	= sample::eFirst;
		constexpr sample_flags both = sample_flags(sample::eFirst) | sample::eSecond;

		static_assert(both.contains(one));
		static_assert(!one.contains(both), "a mask holding one bit must not claim to contain two");

		EXPECT_TRUE(both.contains(one));
		EXPECT_FALSE(one.contains(both));
	}

	TEST(FlagsContains, TreatsTheEmptyMaskAsContainedByEverything)
	{
		constexpr sample_flags empty;
		constexpr sample_flags populated = sample::eFirst;

		static_assert(populated.contains(empty));
		static_assert(empty.contains(empty));
		static_assert(!empty.contains(populated));

		SUCCEED();
	}

	TEST(FlagsOperators, CombineIntersectAndToggle)
	{
		constexpr sample_flags first  = sample::eFirst;
		constexpr sample_flags second = sample::eSecond;

		static_assert((first | second).bits() == 0b011u);
		static_assert((first & second).empty());
		static_assert(((first | second) & first) == first);
		static_assert((first ^ first).empty());
		static_assert((first ^ second).bits() == 0b011u);

		SUCCEED();
	}

	TEST(FlagsOperators, CompoundFormsMutateInPlace)
	{
		sample_flags flags = sample::eFirst;

		flags |= sample::eSecond;
		EXPECT_TRUE(flags.contains(sample::eFirst));
		EXPECT_TRUE(flags.contains(sample::eSecond));

		flags &= sample::eSecond;
		EXPECT_FALSE(flags.contains(sample::eFirst));
		EXPECT_TRUE(flags.contains(sample::eSecond));

		flags ^= sample::eSecond;
		EXPECT_TRUE(flags.empty());
	}

	TEST(FlagsValue, ComparesByBitsRatherThanByConstructionPath)
	{
		constexpr sample_flags built = sample_flags(sample::eFirst) | sample::eThird;
		constexpr sample_flags raw{ 0b101u };

		static_assert(built == raw);
		static_assert(sample_flags{} != built);

		SUCCEED();
	}

	TEST(FlagsInPublicDescs, HoldTheDefaultsTheHeadersDocument)
	{
		constexpr rhi::buffer_desc buffer{};
		EXPECT_TRUE(buffer.usage.empty());

		constexpr rhi::texture_desc texture{};
		EXPECT_TRUE(texture.usage.empty());

		constexpr rhi::texture_subresource_range range{};
		EXPECT_TRUE(range.aspects.contains(rhi::texture_aspect::eColor));
		EXPECT_FALSE(range.aspects.contains(rhi::texture_aspect::eDepth));

		constexpr rhi::descriptor_binding binding{};
		EXPECT_TRUE(binding.stages.contains(rhi::shader_stage::eVertex));
		EXPECT_TRUE(binding.stages.contains(rhi::shader_stage::eCompute));
	}

	TEST(FlagsInPublicDescs, KeepTheWideAliasesDistinctFromTheStagesTheyCover)
	{
		constexpr rhi::flags<rhi::stage> alias = rhi::stage::eAllGraphics;
		EXPECT_FALSE(alias.contains(rhi::stage::eVertexWork));
		EXPECT_FALSE(alias.contains(rhi::stage::eFragmentShading));
	}

	TEST(FlagsInPublicDescs, SurviveTheFullSixtyFourBitStageDomain)
	{
		static_assert(std::same_as<rhi::flags<rhi::stage>::underlying, std::uint64_t>);

		constexpr rhi::flags<rhi::stage> wide = rhi::flags<rhi::stage>(rhi::stage::eAllCommands) | rhi::stage::eAccelBuild;
		EXPECT_TRUE(wide.contains(rhi::stage::eAllCommands));
		EXPECT_TRUE(wide.contains(rhi::stage::eAccelBuild));
	}

} // namespace

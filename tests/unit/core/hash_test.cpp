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

#include "azoth/core/stl/hash.hpp"
#include "azoth/rhi/core/hash.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <span>
#include <string_view>

namespace rhi = azo::rhi;

namespace
{

	TEST(Fnv1a64, MatchesThePublishedVectors)
	{
		static_assert(rhi::hash::fnv1a64_hash("") == 0xcbf29ce484222325ULL, "the empty string has to fold to the offset basis");
		static_assert(rhi::hash::fnv1a64_hash("a") == 0xaf63dc4c8601ec8cULL);
		static_assert(rhi::hash::fnv1a64_hash("foobar") == 0x85944171f73967e8ULL);

		EXPECT_EQ(rhi::hash::fnv1a64_hash(""), rhi::hash::Fnv1a64OffsetBasis);
		EXPECT_EQ(rhi::hash::fnv1a64_hash("a"), 0xaf63dc4c8601ec8cULL);
		EXPECT_EQ(rhi::hash::fnv1a64_hash("foobar"), 0x85944171f73967e8ULL);
	}

	TEST(Fnv1a32, MatchesThePublishedVectors)
	{
		static_assert(rhi::hash::fnv1a32_hash("") == 0x811c9dc5u);
		static_assert(rhi::hash::fnv1a32_hash("a") == 0xe40c292cu);
		static_assert(rhi::hash::fnv1a32_hash("foobar") == 0xbf9cf968u);

		EXPECT_EQ(rhi::hash::fnv1a32_hash(""), rhi::hash::Fnv1a32OffsetBasis);
		EXPECT_EQ(rhi::hash::fnv1a32_hash("foobar"), 0xbf9cf968u);
	}

	TEST(Fnv1a64, FoldsBytesUnsignedSoThePlatformCharSignDoesNotShow)
	{
		constexpr std::string_view highBit = "\x80\xff";

		std::uint64_t expected = rhi::hash::Fnv1a64OffsetBasis;
		for (const std::uint8_t byte : azo::array<std::uint8_t, 2>{ 0x80u, 0xffu })
		{
			expected ^= byte;
			expected *= rhi::hash::Fnv1a64Prime;
		}

		EXPECT_EQ(rhi::hash::fnv1a64_hash(highBit), expected);
	}

	TEST(Fnv1a64, IncrementalMixMatchesTheOneShotHash)
	{
		constexpr std::string_view text = "azoth.rhi.pipeline";

		rhi::hash::fnv1a64 incremental;
		for (const char c : text)
		{
			incremental.mix(static_cast<std::uint64_t>(static_cast<unsigned char>(c)));
		}

		EXPECT_EQ(incremental.value(), rhi::hash::fnv1a64_hash(text));
	}

	TEST(Fnv1a64, MixIsOrderSensitive)
	{
		const std::uint64_t forward = rhi::hash::fnv1a64{}.mix(1).mix(2).value();
		const std::uint64_t reverse = rhi::hash::fnv1a64{}.mix(2).mix(1).value();

		EXPECT_NE(forward, reverse);
	}

	TEST(Fnv1a64, MixBytesMatchesHashingTheSameBytesAsText)
	{
		constexpr std::string_view text		   = "blob";
		const std::span<const std::byte> bytes = std::as_bytes(std::span(text));

		EXPECT_EQ(rhi::hash::fnv1a64_hash(bytes), rhi::hash::fnv1a64_hash(text));
	}

	TEST(Fnv1a64, EmptyByteRunLeavesTheStateAtTheOffsetBasis)
	{
		EXPECT_EQ(rhi::hash::fnv1a64_hash(std::span<const std::byte>{}), rhi::hash::Fnv1a64OffsetBasis);
	}

	TEST(Fnv1a64, DistinctNamesDoNotCollideAcrossTheUsedIdSpace)
	{
		constexpr azo::array names
		{
			std::string_view{ "azoth.rhi.vulkan" },
			std::string_view{ "azoth.rhi.d3d12" },
			std::string_view{ "azoth.rhi.metal" },
			std::string_view{ "azoth.rhi.null" },
		};

		for (std::size_t lhs = 0; lhs < names.size(); ++lhs)
		{
			for (std::size_t rhs = lhs + 1; rhs < names.size(); ++rhs)
			{
				EXPECT_NE(rhi::hash::fnv1a64_hash(names.at(lhs)), rhi::hash::fnv1a64_hash(names.at(rhs)))
					<< names.at(lhs) << " collides with " << names.at(rhs);
			}
		}
	}

} // namespace

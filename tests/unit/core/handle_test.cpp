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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <cstdint> // NOLINT
#include <limits>
#include <type_traits>
#include <unordered_set>

namespace rhi = azo::rhi;

namespace
{

	struct first_tag final
	{
	};

	struct second_tag final
	{
	};

	using first_handle	= rhi::handle<first_tag>;
	using second_handle = rhi::handle<second_tag>;

	TEST(HandleType, IsATrivialValueType)
	{
		static_assert(std::is_trivially_copyable_v<rhi::buffer_handle>);
		static_assert(std::is_standard_layout_v<rhi::buffer_handle>);
		static_assert(std::is_trivially_destructible_v<rhi::buffer_handle>);
		static_assert(sizeof(rhi::buffer_handle) == 2 * sizeof(std::uint32_t), "a handle is an index and a generation and nothing else");

		SUCCEED();
	}

	TEST(HandleType, TagsKeepDomainsFromMixing)
	{
		static_assert(!std::same_as<first_handle, second_handle>);
		static_assert(!std::convertible_to<first_handle, second_handle>);
		static_assert(!std::same_as<rhi::buffer_handle, rhi::texture_handle>);
		static_assert(!std::convertible_to<rhi::buffer_handle, rhi::texture_handle>);

		SUCCEED();
	}

	TEST(HandleValue, DefaultConstructsInvalid)
	{
		constexpr rhi::buffer_handle handle{};

		static_assert(!handle.is_valid());
		static_assert(handle.index == rhi::InvalidHandleIndex);
		static_assert(handle.generation == 0);

		EXPECT_FALSE(handle.is_valid());
	}

	TEST(HandleValue, IsValidOnlyReadsTheIndex)
	{
		constexpr rhi::buffer_handle retired
		{
			.index		= 3,
			.generation = 9,
		};
		static_assert(retired.is_valid());

		constexpr rhi::buffer_handle sentinel
		{
			.index		= rhi::InvalidHandleIndex,
			.generation = 9,
		};
		static_assert(!sentinel.is_valid());

		EXPECT_TRUE(retired.is_valid());
		EXPECT_FALSE(sentinel.is_valid());
	}

	TEST(HandleValue, EqualityComparesBothFields)
	{
		constexpr rhi::buffer_handle base
		{
			.index		= 7,
			.generation = 2,
		};

		static_assert(base == rhi::buffer_handle{
								  .index	  = 7,
								  .generation = 2,
							  });
		static_assert(base != rhi::buffer_handle{
								  .index	  = 7,
								  .generation = 3,
							  });
		static_assert(base != rhi::buffer_handle{
								  .index	  = 8,
								  .generation = 2,
							  });

		EXPECT_NE(base,
			(rhi::buffer_handle{
				.index		= 7,
				.generation = 3,
			}));
	}

	TEST(HandleValue, InvalidIndexIsTheMaximumSoItNeverNamesARealSlot)
	{
		static_assert(rhi::InvalidHandleIndex == std::numeric_limits<std::uint32_t>::max());
		static_assert(rhi::InvalidHandleIndex == rhi::InvalidIndex, "the handle sentinel and the descriptor sentinel have to agree");

		SUCCEED();
	}

	TEST(HandleValue, WorksAsAKeyInAHostContainer)
	{
		const auto hashHandle = [](const rhi::buffer_handle handle) AZO_NOEXCEPT
		{
			return (static_cast<std::size_t>(handle.index) << 32u) ^ handle.generation;
		};
		std::unordered_set<rhi::buffer_handle, decltype(hashHandle)> live(8, hashHandle);
		live.insert(rhi::buffer_handle{
			.index		= 1,
			.generation = 1,
		});
		live.insert(rhi::buffer_handle{
			.index		= 1,
			.generation = 1,
		});
		live.insert(rhi::buffer_handle{
			.index		= 1,
			.generation = 2,
		});

		EXPECT_EQ(live.size(), 2u) << "a recycled slot and its predecessor collapsed into one entry";
	}

	TEST(HandleAliases, CoverEveryPublicDomainAndAreAllDistinct)
	{
		static_assert(!std::same_as<rhi::buffer_handle, rhi::texture_handle>);
		static_assert(!std::same_as<rhi::texture_handle, rhi::texture_view_handle>);
		static_assert(!std::same_as<rhi::texture_view_handle, rhi::sampler_handle>);
		static_assert(!std::same_as<rhi::sampler_handle, rhi::heap_handle>);
		static_assert(!std::same_as<rhi::descriptor_set_layout_handle, rhi::descriptor_set_handle>);
		static_assert(!std::same_as<rhi::descriptor_set_handle, rhi::descriptor_arena_handle>);
		static_assert(!std::same_as<rhi::pipeline_layout_handle, rhi::graphics_pipeline_handle>);
		static_assert(!std::same_as<rhi::graphics_pipeline_handle, rhi::compute_pipeline_handle>);
		static_assert(!std::same_as<rhi::compute_pipeline_handle, rhi::ray_tracing_pipeline_handle>);
		static_assert(!std::same_as<rhi::ray_tracing_pipeline_handle, rhi::pipeline_cache_handle>);
		static_assert(!std::same_as<rhi::pipeline_cache_handle, rhi::acceleration_structure_handle>);
		static_assert(!std::same_as<rhi::acceleration_structure_handle, rhi::query_pool_handle>);
		static_assert(!std::same_as<rhi::query_pool_handle, rhi::timeline_handle>);
		static_assert(!std::same_as<rhi::timeline_handle, rhi::binary_semaphore_handle>);

		SUCCEED();
	}

} // namespace

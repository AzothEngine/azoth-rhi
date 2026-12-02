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
#include "azoth/rhi/backend/blocks/command_list.hpp"
#include "azoth/rhi/backend/blocks/command_pool.hpp"
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/instance.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/blocks/swapchain.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>

namespace rhi = azo::rhi;

namespace
{

	void anchor() AZO_NOEXCEPT {}

	template <typename Table>
	using block_words =
		azo::array<rhi::detail_rhi::any_dispatch_entry, rhi::detail_rhi::BlockHeaderWords + rhi::detail_rhi::block_entries<Table>::Names.size()>;

	template <typename Table>
	[[nodiscard]] Table whole_table() AZO_NOEXCEPT
	{
		Table table{};

		auto words = std::bit_cast<block_words<Table>>(table);
		for (std::size_t index = rhi::detail_rhi::BlockHeaderWords; index < words.size(); ++index)
		{
			words.at(index) = &anchor;
		}

		return std::bit_cast<Table>(words);
	}

	template <typename Table>
	[[nodiscard]] bool clear_entry(Table & table, const std::string_view name) AZO_NOEXCEPT
	{
		constexpr std::size_t count = rhi::detail_rhi::block_entries<Table>::Names.size();

		auto words = std::bit_cast<block_words<Table>>(table);
		for (std::size_t index = 0; index < count; ++index)
		{
			if (rhi::detail_rhi::block_entries<Table>::Names.at(index) == name)
			{
				words.at(rhi::detail_rhi::BlockHeaderWords + index) = nullptr;
				table												= std::bit_cast<Table>(words);
				return true;
			}
		}

		return false;
	}

	TEST(DispatchTableValidation, AcceptsATableWithEveryEntryFilled)
	{
		const auto table = whole_table<rhi::core_device_api>();

		rhi::error error{};
		EXPECT_TRUE(rhi::detail_rhi::require_complete_block(&table, &error));
		EXPECT_EQ(error.code, rhi::error_code::eOk);
	}

	TEST(DispatchTableValidation, RejectsAMissingEntryAndNamesIt)
	{
		auto table = whole_table<rhi::core_device_api>();
		ASSERT_TRUE(clear_entry(table, "core_device_api::createBuffer is null"));

		rhi::error error{};
		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&table, &error));
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		ASSERT_NE(error.message, nullptr);
		EXPECT_EQ(std::string_view{ error.message }, "core_device_api::createBuffer is null");
	}

	TEST(DispatchTableValidation, ReportsTheFirstMissingEntryRatherThanAnyOfThem)
	{
		auto table = whole_table<rhi::core_device_api>();
		ASSERT_TRUE(clear_entry(table, "core_device_api::createTexture is null"));
		ASSERT_TRUE(clear_entry(table, "core_device_api::destroy is null"));

		rhi::error error{};
		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&table, &error));
		ASSERT_NE(error.message, nullptr);
		EXPECT_EQ(std::string_view{ error.message }, "core_device_api::createTexture is null") << "the sweep reported a later hole than the first one";
	}

	TEST(DispatchTableValidation, TreatsEveryEntryAsRequiredIncludingTheValidationCounts)
	{
		auto table = whole_table<rhi::core_device_api>();
		ASSERT_TRUE(clear_entry(table, "core_device_api::getValidationMessageCounts is null"));

		rhi::error error{};
		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&table, &error));
		ASSERT_NE(error.message, nullptr);
		EXPECT_EQ(std::string_view{ error.message }, "core_device_api::getValidationMessageCounts is null");
	}

	TEST(DispatchTableValidation, CatchesAMissingEntryWhereverItSitsInTheTable)
	{
		auto table = whole_table<rhi::core_device_api>();
		ASSERT_TRUE(clear_entry(table, "core_device_api::destroyDevice is null"));

		rhi::error error{};
		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&table, &error));
		ASSERT_NE(error.message, nullptr);
		EXPECT_EQ(std::string_view{ error.message }, "core_device_api::destroyDevice is null");
	}

	TEST(DispatchTableValidation, CoversAllTwentySixBlocks)
	{
		constexpr std::size_t required =
			rhi::detail_rhi::block_entries<rhi::instance_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::core_device_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::queue_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::command_pool_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::descriptor_arena_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::render_command_api>::Names.size();
		static_assert(required == 76);

		constexpr std::size_t declinable =
			rhi::detail_rhi::block_entries<rhi::present_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::swapchain_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::placed_memory_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::aliasing_command_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::ray_tracing_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::ray_tracing_command_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::query_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::query_command_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::pipeline_cache_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::residency_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::adoption_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::indirect_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::indirect_count_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::sparse_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::native_escape_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::external_capability_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::external_sharing_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::resource_introspection_api>::Names.size() +
			rhi::detail_rhi::block_entries<rhi::pass_timestamp_api>::Names.size() + rhi::detail_rhi::block_entries<rhi::deferred_release_api>::Names.size();
		static_assert(declinable == 76);

		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::instance_api>::Names.size(), 4u);
		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::core_device_api>::Names.size(), 30u);
		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::queue_api>::Names.size(), 8u);
		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::command_pool_api>::Names.size(), 2u);
		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::descriptor_arena_api>::Names.size(), 2u);
		EXPECT_EQ(rhi::detail_rhi::block_entries<rhi::render_command_api>::Names.size(), 30u);

		SUCCEED();
	}

	TEST(DispatchTableValidation, ShortBlockRejection)
	{
		auto block = whole_table<rhi::core_device_api>();

		constexpr std::uint32_t builtAgainst = 10;
		block.header.byteSize = static_cast<std::uint32_t>(sizeof(rhi::interface_header) + (builtAgainst * sizeof(rhi::detail_rhi::any_dispatch_entry)));

		rhi::error error{};
		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&block, &error));
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		ASSERT_NE(error.message, nullptr);
		EXPECT_EQ(std::string_view{ error.message }, rhi::detail_rhi::block_entries<rhi::core_device_api>::Names.at(builtAgainst))
			<< "the sweep named an entry other than the first one past what the block declared";

		EXPECT_EQ(rhi::detail_rhi::declared_entry_count(block), builtAgainst);
	}

	TEST(DispatchTableValidation, ReadsALongerBlockOnlyAsFarAsItKnows)
	{
		auto block			  = whole_table<rhi::core_device_api>();
		block.header.byteSize = static_cast<std::uint32_t>(sizeof(block) + (4 * sizeof(rhi::detail_rhi::any_dispatch_entry)));

		rhi::error error{};
		EXPECT_TRUE(rhi::detail_rhi::require_complete_block(&block, &error));
		EXPECT_EQ(rhi::detail_rhi::declared_entry_count(block), rhi::detail_rhi::block_entries<rhi::core_device_api>::Names.size());
	}

	TEST(DispatchTableValidation, ReportsNothingWhenTheCallerWantsNoError)
	{
		auto table = whole_table<rhi::instance_api>();
		ASSERT_TRUE(clear_entry(table, "instance_api::createDevice is null"));

		EXPECT_FALSE(rhi::detail_rhi::require_complete_block(&table, nullptr));
	}

} // namespace

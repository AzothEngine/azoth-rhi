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
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/blocks/swapchain.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <tuple>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	void anchor() AZO_NOEXCEPT {}

	template <typename Block>
	using block_words =
		azo::array<rhi::detail_rhi::any_dispatch_entry, rhi::detail_rhi::BlockHeaderWords + rhi::detail_rhi::block_entries<Block>::Names.size()>;

	template <typename Block>
	[[nodiscard]] Block whole(const Block & block = {}) AZO_NOEXCEPT
	{
		auto words = std::bit_cast<block_words<Block>>(block);
		for (std::size_t index = rhi::detail_rhi::BlockHeaderWords; index < words.size(); ++index)
		{
			if (words.at(index) == nullptr)
			{
				words.at(index) = &anchor;
			}
		}

		return std::bit_cast<Block>(words);
	}

	template <typename Block>
	[[nodiscard]] Block missing_last(const Block & block) AZO_NOEXCEPT
	{
		auto words	 = std::bit_cast<block_words<Block>>(block);
		words.back() = nullptr;

		return std::bit_cast<Block>(words);
	}

	template <typename Block>
	[[nodiscard]] constexpr std::string_view last_entry() AZO_NOEXCEPT
	{
		return rhi::detail_rhi::block_entries<Block>::Names.back();
	}

	struct fake_backend;

	struct published_block final
	{
		rhi::interface_id id{};
		const void * block = nullptr;
	};

	const void * query(void * impl, rhi::interface_id id, std::uint32_t minVersion) AZO_NOEXCEPT;

	constexpr rhi::backend_object Entry{ .queryInterface = &query };

	struct fake_object final
	{
		const rhi::backend_object * object = &Entry;
		fake_backend * owner			   = nullptr;
		azo::array<published_block, 12> blocks{};
		std::size_t count = 0;

		template <typename Block>
		void publish(const Block & block) AZO_NOEXCEPT
		{
			blocks.at(count) = published_block{
				.id	   = rhi::interface_traits<Block>::Id,
				.block = &block,
			};
			++count;
		}
	};

	const void * query(void * impl, const rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		const auto * object = static_cast<const fake_object *>(impl);
		for (std::size_t index = 0; minVersion <= 1 && index < object->count; ++index)
		{
			if (object->blocks.at(index).id == id)
			{
				return object->blocks.at(index).block;
			}
		}

		return nullptr;
	}

	[[nodiscard]] fake_backend * owner_of(void * impl) AZO_NOEXCEPT
	{
		return static_cast<fake_object *>(impl)->owner;
	}

	struct fake_backend final
	{
		fake_object device{ .owner = this };
		fake_object queue{ .owner = this };
		fake_object pool{ .owner = this };
		fake_object list{ .owner = this };
		fake_object arena{ .owner = this };
		fake_object swapchain{ .owner = this };

		rhi::device_caps caps{};
		rhi::adapter_info adapter{};

		rhi::core_device_api core = whole(rhi::core_device_api{
			.createDescriptorArena = [](void * impl, const rhi::descriptor_arena_desc &, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &owner_of(impl)->arena;
			},
			.createCommandPool = [](void * impl, const rhi::command_pool_desc &, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &owner_of(impl)->pool;
			},
			.getQueue = [](void * impl, rhi::queue_type, std::uint32_t, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &owner_of(impl)->queue;
			},
			.getCaps = [](void * impl) AZO_NOEXCEPT -> const rhi::device_caps &
			{
				return owner_of(impl)->caps;
			},
			.getAdapterInfo = [](void * impl) AZO_NOEXCEPT -> const rhi::adapter_info &
			{
				return owner_of(impl)->adapter;
			},
			.getValidationMessageCounts =
				[](void *) AZO_NOEXCEPT
			{
				return rhi::validation_message_counts{};
			},
			.destroyDevice = [](void *) AZO_NOEXCEPT {},
		});

		rhi::queue_api queueCore = whole<rhi::queue_api>();

		rhi::command_pool_api poolCore = whole(rhi::command_pool_api{
			.allocate = [](void * impl, rhi::c_string, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &owner_of(impl)->list;
			},
		});

		rhi::render_command_api render = whole<rhi::render_command_api>();

		rhi::descriptor_arena_api arenaCore = whole<rhi::descriptor_arena_api>();

		rhi::present_api present
		{
			.createSwapchain = [](void * impl, const rhi::swapchain_desc &, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &owner_of(impl)->swapchain;
			},
		};

		rhi::swapchain_api swapchainCore = whole<rhi::swapchain_api>();

		fake_backend()
		{
			device.publish(core);
			queue.publish(queueCore);
			pool.publish(poolCore);
			list.publish(render);
			arena.publish(arenaCore);
			swapchain.publish(swapchainCore);
		}

		fake_backend(const fake_backend &)			   = delete;
		fake_backend & operator=(const fake_backend &) = delete;
		fake_backend(fake_backend &&)				   = delete;
		fake_backend & operator=(fake_backend &&)	   = delete;
		~fake_backend()								   = default;
	};

	struct created_device final
	{
		created_device(fake_backend & backend, const rhi::validation_mode mode)
		{
			void * impl						= &backend.device;
			rhi::backend_block_set * blocks = rhi::detail_rhi::resolve_device_blocks(impl, rhi::device_desc{ .validation = mode }, &error);
			if (blocks != nullptr)
			{
				owner = rhi::detail_rhi::facade_builder::make_unique_device(impl, blocks);
			}
		}

		rhi::error error{};
		rhi::unique_device owner;
	};

	void expect_refusal_names(const rhi::error & error, const std::string_view entry)
	{
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		ASSERT_NE(error.message, nullptr) << "the refusal named no entry";
		EXPECT_EQ(std::string_view{ error.message }, entry);
	}

	template <typename Block>
	void expect_device_refused(const rhi::validation_mode mode)
	{
		SCOPED_TRACE(last_entry<Block>());

		fake_backend backend;
		const Block incomplete = missing_last(whole<Block>());
		backend.device.publish(incomplete);

		const created_device created(backend, mode);
		EXPECT_FALSE(created.owner.is_valid()) << "a device publishing a block with a null entry was created";
		expect_refusal_names(created.error, last_entry<Block>());
	}

	template <typename Block>
	void expect_command_list_refused(const rhi::validation_mode mode)
	{
		SCOPED_TRACE(last_entry<Block>());

		fake_backend backend;
		const Block incomplete = missing_last(whole<Block>());
		backend.list.publish(incomplete);

		created_device created(backend, mode);
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		rhi::command_pool pool = created.owner.get().create_command_pool(rhi::command_pool_desc{}, error);
		ASSERT_TRUE(pool.is_valid()) << error.message;

		const rhi::command_list list = pool.allocate("published.block", error);
		EXPECT_FALSE(list.is_valid()) << "a command list publishing a block with a null entry was handed out";
		expect_refusal_names(error, last_entry<Block>());
	}

	class published_block_test : public ::testing::TestWithParam<rhi::validation_mode>
	{
	};

	INSTANTIATE_TEST_SUITE_P(Local, published_block_test, ::testing::Values(rhi::validation_mode::eOff, rhi::validation_mode::eDeveloper),
		[](const ::testing::TestParamInfo<rhi::validation_mode> & info)
		{
			return info.param == rhi::validation_mode::eOff ? "unvalidated" : "validated";
		});

	TEST_P(published_block_test, ADeviceWithEveryBlockCompleteIsCreated)
	{
		fake_backend backend;
		const std::tuple complete
		{
			whole<rhi::present_api>(),
			whole<rhi::placed_memory_api>(),
			whole<rhi::ray_tracing_api>(),
			whole<rhi::query_api>(),
			whole<rhi::pipeline_cache_api>(),
			whole<rhi::residency_api>(),
			whole<rhi::deferred_release_api>(),
			whole<rhi::resource_introspection_api>(),
			whole<rhi::adoption_api>(),
			whole<rhi::external_sharing_api>(),
		};
		std::apply(
			[&backend](const auto &... block)
			{
				(backend.device.publish(block), ...);
			},
			complete);

		const rhi::sparse_api sparse = whole<rhi::sparse_api>();
		backend.queue.publish(sparse);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;
		EXPECT_TRUE(created.owner.get().get_caps().supportsMemoryBudget);

		rhi::error error{};
		EXPECT_TRUE(created.owner.get().get_queue(rhi::queue_type::eGraphics, 0, error).is_valid()) << error.message;
	}

	TEST_P(published_block_test, ADeviceBlockWithANullEntryRefusesDeviceCreation)
	{
		expect_device_refused<rhi::present_api>(GetParam());
		expect_device_refused<rhi::placed_memory_api>(GetParam());
		expect_device_refused<rhi::ray_tracing_api>(GetParam());
		expect_device_refused<rhi::query_api>(GetParam());
		expect_device_refused<rhi::pipeline_cache_api>(GetParam());
		expect_device_refused<rhi::residency_api>(GetParam());
		expect_device_refused<rhi::deferred_release_api>(GetParam());
		expect_device_refused<rhi::resource_introspection_api>(GetParam());
		expect_device_refused<rhi::adoption_api>(GetParam());
		expect_device_refused<rhi::external_sharing_api>(GetParam());
	}

	TEST_P(published_block_test, ARefusedDeviceIsLeftUnwrapped)
	{
		fake_backend backend;
		const rhi::deferred_release_api incomplete = missing_last(whole<rhi::deferred_release_api>());
		backend.device.publish(incomplete);

		void * impl = &backend.device;
		rhi::error error{};
		rhi::backend_block_set * blocks = rhi::detail_rhi::resolve_device_blocks(impl, rhi::device_desc{ .validation = GetParam() }, &error);
		const rhi::unique_device owner	= blocks != nullptr ? rhi::detail_rhi::facade_builder::make_unique_device(impl, blocks) : rhi::unique_device{};

		ASSERT_EQ(blocks, nullptr);
		EXPECT_EQ(impl, &backend.device) << "a refused device was wrapped first, which the caller would have to unwrap to release";
	}

	TEST_P(published_block_test, AQueueBlockWithANullEntryIsNotHandedOut)
	{
		fake_backend backend;
		const rhi::sparse_api incomplete = missing_last(whole<rhi::sparse_api>());
		backend.queue.publish(incomplete);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		const rhi::queue queue = created.owner.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		EXPECT_FALSE(queue.is_valid()) << "a queue publishing a block with a null entry was handed out";
		expect_refusal_names(error, last_entry<rhi::sparse_api>());
	}

	TEST_P(published_block_test, ACommandListBlockWithANullEntryIsNotHandedOut)
	{
		expect_command_list_refused<rhi::aliasing_command_api>(GetParam());
		expect_command_list_refused<rhi::ray_tracing_command_api>(GetParam());
		expect_command_list_refused<rhi::query_command_api>(GetParam());
		expect_command_list_refused<rhi::pass_timestamp_api>(GetParam());
		expect_command_list_refused<rhi::profile_zone_api>(GetParam());
		expect_command_list_refused<rhi::indirect_api>(GetParam());
		expect_command_list_refused<rhi::indirect_count_api>(GetParam());
		expect_command_list_refused<rhi::native_escape_api>(GetParam());
	}

	TEST_P(published_block_test, AQueueMissingARequiredEntryIsNotHandedOut)
	{
		fake_backend backend;
		backend.queueCore = missing_last(backend.queueCore);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		const rhi::queue queue = created.owner.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		EXPECT_FALSE(queue.is_valid()) << "a queue missing a required entry was handed out";
		expect_refusal_names(error, last_entry<rhi::queue_api>());
	}

	TEST_P(published_block_test, ACommandListMissingARequiredEntryIsNotHandedOut)
	{
		fake_backend backend;
		backend.render = missing_last(backend.render);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		rhi::command_pool pool = created.owner.get().create_command_pool(rhi::command_pool_desc{}, error);
		ASSERT_TRUE(pool.is_valid()) << error.message;

		const rhi::command_list list = pool.allocate("published.block", error);
		EXPECT_FALSE(list.is_valid()) << "a command list missing a required entry was handed out";
		expect_refusal_names(error, last_entry<rhi::render_command_api>());
	}

	TEST_P(published_block_test, ACommandPoolMissingARequiredEntryIsNotHandedOut)
	{
		fake_backend backend;
		backend.poolCore = missing_last(backend.poolCore);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		const rhi::command_pool pool = created.owner.get().create_command_pool(rhi::command_pool_desc{}, error);
		EXPECT_FALSE(pool.is_valid()) << "a command pool missing a required entry was handed out";
		expect_refusal_names(error, last_entry<rhi::command_pool_api>());
	}

	TEST_P(published_block_test, ADescriptorArenaMissingARequiredEntryIsNotHandedOut)
	{
		fake_backend backend;
		backend.arenaCore = missing_last(backend.arenaCore);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		const rhi::descriptor_arena arena = created.owner.get().create_descriptor_arena(rhi::descriptor_arena_desc{}, error);
		EXPECT_FALSE(arena.is_valid()) << "a descriptor arena missing a required entry was handed out";
		expect_refusal_names(error, last_entry<rhi::descriptor_arena_api>());
	}

	TEST_P(published_block_test, ASwapchainMissingARequiredEntryIsNotHandedOut)
	{
		fake_backend backend;
		backend.device.publish(backend.present);
		backend.swapchainCore = missing_last(backend.swapchainCore);

		created_device created(backend, GetParam());
		ASSERT_TRUE(created.owner.is_valid()) << created.error.message;

		rhi::error error{};
		const rhi::swapchain swapchain = created.owner.get().create_swapchain(rhi::swapchain_desc{}, error);
		EXPECT_FALSE(swapchain.is_valid()) << "a swapchain missing a required entry was handed out";
		expect_refusal_names(error, last_entry<rhi::swapchain_api>());
	}

	TEST_P(published_block_test, ADirectlyCreatedDeviceRefusedAfterItsBackendMadeItIsReleased)
	{
		static constexpr azo::array required{ rhi::device_feature::eDepthBounds };
		rhi::device_desc refusedDesc{ .validation = GetParam() };
		refusedDesc.requiredFeatures = required;

		// Leaking a tag on each refusal would exhaust the pool.
		for (int attempt = 0; attempt < 300; ++attempt)
		{
			const rhi::result<rhi::unique_device> refused = rhi::create_device<rhi::null_api>(refusedDesc);
			ASSERT_FALSE(refused.has_value());
			ASSERT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
		}

		const rhi::result<rhi::unique_device> created = rhi::create_device<rhi::null_api>(rhi::device_desc{ .validation = GetParam() });
		EXPECT_TRUE(created.has_value()) << "refused devices were never released: " << (created.has_value() ? "" : created.get_error().message);
	}

	TEST(null_device_tags, ADeviceRefusedForWantOfADeviceTagSaysWhy)
	{
		azo::vector<rhi::unique_device> held;
		rhi::error refusal{};
		for (int attempt = 0; attempt < 300; ++attempt)
		{
			rhi::result<rhi::unique_device> created = rhi::create_device<rhi::null_api>(rhi::device_desc{});
			if (!created.has_value())
			{
				refusal = created.get_error();
				break;
			}

			held.push_back(std::move(created).value());
		}

		ASSERT_FALSE(held.empty());
		EXPECT_EQ(refusal.code, rhi::error_code::eOutOfHostMemory) << "a refused device reported no reason";
		EXPECT_NE(std::string_view(refusal.message != nullptr ? refusal.message : "").find("device tag"), std::string_view::npos) << refusal.message;
	}

} // namespace

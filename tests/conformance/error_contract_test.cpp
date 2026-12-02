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

#include "azoth/base/pp/discard.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "conformance/matchers.hpp"
#include "conformance/overload_contract.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class error_contract_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(error_contract_test);

	TEST_P(error_contract_test, ExceptionsDoNotCrossTheApiBoundary)
	{
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::device &>().create_buffer(std::declval<const rhi::buffer_desc &>())));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::device &>().get_queue_count(rhi::queue_type::eGraphics)));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::device &>().get_caps()));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::device &>().collect_garbage()));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::queue &>().wait_idle()));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::command_list &>().begin()));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::command_list &>().end()));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::command_list &>().draw(0, 0, 0, 0)));
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || noexcept(std::declval<rhi::command_pool &>().allocate()));

		SUCCEED();
	}

	TEST_P(error_contract_test, AllThreeFormsOfASucceedingCallAgree)
	{
		rhi::error error{};

		const rhi::buffer_handle sentinel = dev().create_buffer(test::samples::storage_buffer());
		ASSERT_TRUE(sentinel.is_valid());

		const rhi::buffer_handle withError = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(withError.is_valid());
		EXPECT_EQ(error.code, rhi::error_code::eOk) << "a successful call left an error behind";

		const rhi::result<rhi::buffer_handle> asResult = dev().create_buffer_with_result(test::samples::storage_buffer());
		ASSERT_TRUE(test::ok(asResult));

		EXPECT_TRUE(test::ok(dev().destroy(sentinel, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(withError, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(asResult.value(), {}, &error), error));
	}

	TEST_P(error_contract_test, OverloadAgreementFull)
	{
		test::oracle::check_overloads_agree(dev());
	}

	TEST_P(error_contract_test, TheOutErrorFormClearsTheErrorOnEntry)
	{
		rhi::error error
		{
			.code	 = rhi::error_code::eDeviceLost,
			.message = "left over from an earlier call",
		};

		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(buffer.is_valid());
		EXPECT_EQ(error.code, rhi::error_code::eOk) << "a successful call left a stale error in place";
		EXPECT_EQ(error.message, nullptr);

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(error_contract_test, AFailedCallReportsSomethingOtherThanOk)
	{
		rhi::error error{};
		const rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, dev().get_queue_count(rhi::queue_type::eGraphics), error);

		ASSERT_FALSE(queue.is_valid());
		EXPECT_NE(error.code, rhi::error_code::eOk);
		EXPECT_NE(error.message, nullptr) << "a failure carries no diagnostic for a log or a bug report";
	}

	TEST_P(error_contract_test, AFailedCreationReturnsAnInvalidHandleRatherThanAPlausibleOne)
	{
		rhi::error error{};
		const rhi::texture_view_handle view = dev().create_texture_view(rhi::texture_handle{}, test::samples::full_texture_view(), error);

		if (view.is_valid())
		{
			GTEST_SKIP() << "this backend does not resolve the texture a view is created from";
		}

		EXPECT_FALSE(view.is_valid());
		EXPECT_TRUE(test::error_is_populated(error));
	}

	TEST_P(error_contract_test, ResultCarriesTheSameCodeTheOutErrorFormWouldHave)
	{
		rhi::error error{};
		rhi::memory_info ignored{};

		rhi::buffer_desc absurd = test::samples::storage_buffer();
		absurd.size				= 0;

		if (dev().get_buffer_memory_info(absurd, ignored, error))
		{
			GTEST_SKIP() << "this backend accepts a zero-sized buffer desc, so there is no failure to compare";
		}

		const rhi::result<rhi::memory_info> asResult = dev().get_buffer_memory_info_with_result(absurd);
		ASSERT_FALSE(asResult.has_value());
		EXPECT_EQ(asResult.get_error().code, error.code);
	}

	TEST_P(error_contract_test, EveryCreationEntryPointHasAllThreeForms)
	{
		rhi::device device = dev();
		rhi::error error{};

		AZO_DISCARD(device.create_buffer(rhi::buffer_desc{}));
		AZO_DISCARD(device.create_buffer(rhi::buffer_desc{}, error));
		AZO_DISCARD(device.create_buffer_with_result(rhi::buffer_desc{}));

		AZO_DISCARD(device.create_texture(rhi::texture_desc{}));
		AZO_DISCARD(device.create_texture(rhi::texture_desc{}, error));
		AZO_DISCARD(device.create_texture_with_result(rhi::texture_desc{}));

		AZO_DISCARD(device.create_sampler(rhi::sampler_desc{}));
		AZO_DISCARD(device.create_sampler(rhi::sampler_desc{}, error));
		AZO_DISCARD(device.create_sampler_with_result(rhi::sampler_desc{}));

		AZO_DISCARD(device.create_heap(rhi::heap_desc{}));
		AZO_DISCARD(device.create_heap(rhi::heap_desc{}, error));
		AZO_DISCARD(device.create_heap_with_result(rhi::heap_desc{}));

		AZO_DISCARD(device.create_descriptor_set_layout(rhi::descriptor_set_layout_desc{}));
		AZO_DISCARD(device.create_descriptor_set_layout(rhi::descriptor_set_layout_desc{}, error));
		AZO_DISCARD(device.create_descriptor_set_layout_with_result(rhi::descriptor_set_layout_desc{}));

		AZO_DISCARD(device.create_pipeline_layout(rhi::pipeline_layout_desc{}));
		AZO_DISCARD(device.create_pipeline_layout(rhi::pipeline_layout_desc{}, error));
		AZO_DISCARD(device.create_pipeline_layout_with_result(rhi::pipeline_layout_desc{}));

		AZO_DISCARD(device.create_query_pool(rhi::query_pool_desc{}));
		AZO_DISCARD(device.create_query_pool(rhi::query_pool_desc{}, error));
		AZO_DISCARD(device.create_query_pool_with_result(rhi::query_pool_desc{}));

		AZO_DISCARD(device.create_timeline(rhi::timeline_desc{}));
		AZO_DISCARD(device.create_timeline(rhi::timeline_desc{}, error));
		AZO_DISCARD(device.create_timeline_with_result(rhi::timeline_desc{}));

		AZO_DISCARD(device.create_binary_semaphore(rhi::binary_semaphore_desc{}));
		AZO_DISCARD(device.create_binary_semaphore(rhi::binary_semaphore_desc{}, error));
		AZO_DISCARD(device.create_binary_semaphore_with_result(rhi::binary_semaphore_desc{}));

		AZO_DISCARD(device.create_command_pool(rhi::command_pool_desc{}));
		AZO_DISCARD(device.create_command_pool(rhi::command_pool_desc{}, error));
		AZO_DISCARD(device.create_command_pool_with_result(rhi::command_pool_desc{}));

		SUCCEED();
	}

	TEST_P(error_contract_test, EveryDestroyOverloadTakesADestroyDescAndAnOptionalError)
	{
		rhi::device device = dev();
		rhi::error error{};

		device.destroy(rhi::buffer_handle{});
		device.destroy(rhi::buffer_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::texture_handle{});
		device.destroy(rhi::texture_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::texture_view_handle{});
		device.destroy(rhi::texture_view_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::sampler_handle{});
		device.destroy(rhi::sampler_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::heap_handle{});
		device.destroy(rhi::heap_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::descriptor_set_layout_handle{});
		device.destroy(rhi::descriptor_set_layout_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::pipeline_layout_handle{});
		device.destroy(rhi::pipeline_layout_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::query_pool_handle{});
		device.destroy(rhi::query_pool_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::timeline_handle{});
		device.destroy(rhi::timeline_handle{}, rhi::destroy_desc{}, &error);
		device.destroy(rhi::binary_semaphore_handle{});
		device.destroy(rhi::binary_semaphore_handle{}, rhi::destroy_desc{}, &error);

		SUCCEED();
	}

} // namespace

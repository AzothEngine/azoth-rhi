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

#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include <gtest/gtest.h>

#include <concepts>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	TEST(Result, HoldsAValueWhenConstructedFromOne)
	{
		constexpr rhi::result<int> result = -3;

		static_assert(result.has_value());
		static_assert(static_cast<bool>(result));
		static_assert(result.value() == -3);

		EXPECT_TRUE(result.has_value());
	}

	TEST(Result, HoldsAnErrorWhenConstructedFromOne)
	{
		constexpr rhi::result<int> result = rhi::error{
			.code	 = rhi::error_code::eOutOfMemory,
			.message = "out of memory",
		};

		static_assert(!result.has_value());
		static_assert(!static_cast<bool>(result));
		static_assert(result.get_error().code == rhi::error_code::eOutOfMemory);

		EXPECT_STREQ(result.get_error().message, "out of memory");
	}

	TEST(Result, ConvertsToBoolOnlyExplicitly)
	{
		static_assert(!std::convertible_to<rhi::result<int>, bool>);
		static_assert(std::constructible_from<bool, rhi::result<int>>);

		const rhi::result<int> ok = 1;
		if (ok)
		{
			SUCCEED();
			return;
		}

		ADD_FAILURE() << "a Result holding a value was falsy in a condition";
	}

	TEST(Result, ConstructsImplicitlyFromAValueOrAnError)
	{
		static_assert(std::convertible_to<int, rhi::result<int>>);
		static_assert(std::convertible_to<rhi::error, rhi::result<int>>);

		const auto fallible = [](const bool succeed) -> rhi::result<int>
		{
			if (succeed)
			{
				return 7;
			}

			return rhi::error{
				.code	 = rhi::error_code::eInvalidArgument,
				.message = "no",
			};
		};

		EXPECT_TRUE(fallible(true).has_value());
		EXPECT_EQ(fallible(false).get_error().code, rhi::error_code::eInvalidArgument);
	}

	TEST(Result, RvalueValueMovesRatherThanCopies)
	{
		rhi::result<std::unique_ptr<int>> result = std::make_unique<int>(9);
		ASSERT_TRUE(result.has_value());

		const std::unique_ptr<int> taken = std::move(result).value();
		ASSERT_NE(taken, nullptr);
		EXPECT_EQ(*taken, 9);
		// NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): this asserts the state after the move.
		EXPECT_EQ(result.value(), nullptr) << "the value was copied out instead of moved";
	}

	TEST(Result, ValueIsReachableThroughBothConstAndMutableReferences)
	{
		rhi::result<std::string> result = std::string{ "payload" };

		result.value() += '!';
		EXPECT_EQ(result.value(), "payload!");

		const rhi::result<std::string> & readOnly = result;
		EXPECT_EQ(readOnly.value(), "payload!");

		static_assert(std::same_as<decltype(std::declval<rhi::result<std::string> &>().value()), std::string &>);
		static_assert(std::same_as<decltype(std::declval<const rhi::result<std::string> &>().value()), const std::string &>);
		static_assert(std::same_as<decltype(std::declval<rhi::result<std::string> &&>().value()), std::string &&>);
	}

	TEST(Result, CarriesAMoveOnlyValueWithoutRequiringACopy)
	{
		static_assert(!std::copy_constructible<rhi::unique_device>);
		static_assert(std::move_constructible<rhi::result<std::unique_ptr<int>>>);

		SUCCEED();
	}

	TEST(ResultVoid, DefaultsToSuccess)
	{
		constexpr rhi::result<void> result;

		static_assert(result.has_value());
		static_assert(static_cast<bool>(result));

		EXPECT_TRUE(result.has_value());
	}

	TEST(ResultVoid, HoldsAnErrorWhenConstructedFromOne)
	{
		constexpr rhi::result<void> result = rhi::error{
			.code	 = rhi::error_code::eInvalidState,
			.message = "already registered",
		};

		static_assert(!result.has_value());
		static_assert(result.get_error().code == rhi::error_code::eInvalidState);

		EXPECT_FALSE(result.has_value());
	}

	TEST(ResultVoid, ReturnsCleanlyFromBothPaths)
	{
		const auto fallible = [](const bool succeed) -> rhi::result<void>
		{
			if (succeed)
			{
				return {};
			}

			return rhi::error{
				.code	 = rhi::error_code::eUnsupportedFeature,
				.message = "no",
			};
		};

		EXPECT_TRUE(fallible(true));
		EXPECT_FALSE(fallible(false));
		EXPECT_EQ(fallible(false).get_error().code, rhi::error_code::eUnsupportedFeature);
	}

	TEST(ErrorValue, DefaultsToOkWithNoMessage)
	{
		constexpr rhi::error error{};

		static_assert(error.code == rhi::error_code::eOk);
		static_assert(error.message == nullptr);

		SUCCEED();
	}

	TEST(ErrorValue, IsATrivialAggregateSoItCostsNothingToPassAround)
	{
		static_assert(std::is_aggregate_v<rhi::error>);
		static_assert(std::is_trivially_copyable_v<rhi::error>);

		SUCCEED();
	}

} // namespace

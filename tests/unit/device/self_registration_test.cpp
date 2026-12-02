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

#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"

#include "conformance/matchers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::string_view ObjectLibraryBackend = "studio.rhi.objectlib";

	constexpr std::string_view StaticLibraryBackend = "studio.rhi.staticlib";

	[[nodiscard]] bool order_contains(const rhi::backend_selection & backends, const std::string_view canonicalName)
	{
		const std::span<const rhi::backend_info> order = backends.preferred();

		return std::ranges::any_of(order,
			[canonicalName](const rhi::backend_info & info)
			{
				return info.canonicalName == canonicalName;
			});
	}

	[[nodiscard]] bool self_registered_contains(const std::string_view canonicalName)
	{
		for (const rhi::static_backend_registration * node = rhi::self_registered_backends(); node != nullptr; node = node->next())
		{
			if (node->entry().canonicalName == canonicalName)
			{
				return true;
			}
		}

		return false;
	}

	[[nodiscard]] rhi::backend_rank rank_of(const rhi::graphics_api_id id)
	{
		if (const rhi::backend_entry * bundled = rhi::find_available_backend(id); bundled != nullptr)
		{
			return bundled->rank;
		}

		for (const rhi::static_backend_registration * node = rhi::self_registered_backends(); node != nullptr; node = node->next())
		{
			if (node->entry().id == id)
			{
				return node->entry().rank;
			}
		}

		ADD_FAILURE() << "an entry in the order came from neither the bundled table nor the self-registration list";

		return rhi::backend_rank::eHardware;
	}

	TEST(SelfRegistration, ObjectLibraryBackendRegistersWithoutBeingNamed)
	{
		ASSERT_TRUE(self_registered_contains(ObjectLibraryBackend))
			<< "the registrar in the object library never ran, so its translation unit did not reach the link";

		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
		ASSERT_TRUE(test::ok(backends.add_catalog()));

		EXPECT_TRUE(order_contains(backends, ObjectLibraryBackend)) << "the backend registered itself and add_catalog did not pick it up";

		EXPECT_TRUE(order_contains(backends, rhi::null_api::CanonicalName)) << "add_catalog dropped the bundled backends";
	}

	TEST(SelfRegistration, StaticLibraryIsDeadStripped)
	{
		EXPECT_FALSE(self_registered_contains(StaticLibraryBackend)) << "the static library's registrar ran without an OBJECT library or whole-archive";

		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
		ASSERT_TRUE(test::ok(backends.add_catalog()));

		EXPECT_FALSE(order_contains(backends, StaticLibraryBackend)) << "a backend in a static library reached the order";
	}

	TEST(SelfRegistration, RegistrationOrderReproducible)
	{
		const rhi::backend_preference sortOnly
		{
			.requested			= "studio.rhi.nothing-answers-to-this",
			.consultEnvironment = false,
			.includeAvailable	= false,
		};

		rhi::backend_selection first{ sortOnly };
		ASSERT_TRUE(test::ok(first.add_catalog()));

		rhi::backend_selection second{ sortOnly };
		ASSERT_TRUE(test::ok(second.add_catalog()));

		ASSERT_GT(first.preferred().size(), 1u) << "one backend cannot disagree about its own order";
		ASSERT_EQ(first.preferred().size(), second.preferred().size());

		const std::span<const rhi::backend_info> order = first.preferred();
		const auto disagreement = std::ranges::mismatch(order, second.preferred(), {}, &rhi::backend_info::canonicalName, &rhi::backend_info::canonicalName);
		EXPECT_EQ(disagreement.in1, order.end()) << "two catalogs disagreed at position " << std::ranges::distance(order.begin(), disagreement.in1);

		EXPECT_TRUE(std::ranges::is_sorted(order,
			[](const rhi::backend_info & lhs, const rhi::backend_info & rhs)
			{
				const rhi::backend_rank lhsRank = rank_of(lhs.id);
				const rhi::backend_rank rhsRank = rank_of(rhs.id);
				return lhsRank != rhsRank ? lhsRank < rhsRank : lhs.canonicalName < rhs.canonicalName;
			}))
			<< "the order is not rank then canonical name, so something positional reached it";
	}

} // namespace

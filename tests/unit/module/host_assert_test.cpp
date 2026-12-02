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
#include "azoth/rhi/module/entry_point.hpp"

#include <gtest/gtest.h>

#include <cstdint>

extern "C" bool AZO_RHI_MODULE_ENTRY_SYMBOL(const azo::rhi::module_host * host, azo::rhi::module_description * description) AZO_NOEXCEPT;

namespace
{

	int g_HostAsserts = 0;

	azo::debug::assert_type g_HostAssertKind = azo::debug::assert_type::ePanic;

	void record_host_assert(
		const char * /*file*/, std::uint32_t /*line*/, const azo::debug::assert_type kind, const char * /*expression*/, const char * /*message*/) AZO_NOEXCEPT
	{
		++g_HostAsserts;
		g_HostAssertKind = kind;
	}

} // namespace

TEST(RhiModuleHostAssert, AFailureInAModuleThatLinksNoCoreReachesTheHostHandlerOnce)
{
	azo::rhi::module_host host{};
	host.assertFailed = &record_host_assert;
	azo::rhi::module_description description{};
	description.entryCount = 1;

	ASSERT_TRUE(AZO_RHI_MODULE_ENTRY_SYMBOL(&host, &description));

	EXPECT_EQ(g_HostAsserts, 1);
	EXPECT_EQ(g_HostAssertKind, azo::debug::assert_type::eAssertion);
	EXPECT_EQ(azo::rhi::detail_rhi::module_host_slot(), &host);
}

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

#include "azoth/rhi/core/version.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/selection.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <string>
#include <string_view>
#include <type_traits>

namespace rhi = azo::rhi;

namespace
{

	TEST(BuildInfo, ConstantFoldsSoCheckingABackendCostsNothing)
	{
		constexpr rhi::build_info info = rhi::get_build_info();
		static_assert(info.versionMajor == rhi::VersionMajor);
		static_assert(std::is_trivially_copyable_v<rhi::build_info>);

		SUCCEED();
	}

	TEST(BuildInfo, ReportsTheVersionTheHeadersDeclare)
	{
		constexpr rhi::build_info info = rhi::get_build_info();

		EXPECT_EQ(info.versionMajor, rhi::VersionMajor);
		EXPECT_EQ(info.versionMinor, rhi::VersionMinor);
		EXPECT_EQ(info.versionPatch, rhi::VersionPatch);
	}

	TEST(BuildInfo, VersionStringAgreesWithTheVersionNumbers)
	{
		const std::string expected = std::to_string(rhi::VersionMajor) + '.' + std::to_string(rhi::VersionMinor) + '.' + std::to_string(rhi::VersionPatch);

		ASSERT_NE(rhi::VersionString, nullptr);
		EXPECT_EQ(std::string_view{ rhi::VersionString }, expected);
	}

	TEST(BuildInfo, SaysNothingAboutWhichBackendsThisBuildHas)
	{
		constexpr rhi::build_info info = rhi::get_build_info();
		static_assert(info.versionMajor == rhi::VersionMajor);

		EXPECT_FALSE(rhi::available_backends().empty()) << "the Null backend is always compiled in, so this is never empty";
		EXPECT_NE(rhi::find_available_backend(rhi::null_api::Id), nullptr);
	}

	TEST(BuildInfo, ReportsWhetherInstrumentationIsLive)
	{
		constexpr rhi::build_info info = rhi::get_build_info();

#ifdef AZOTH_RHI_ENABLE_PROFILING
		EXPECT_TRUE(info.profilingEnabled);
#else
		EXPECT_FALSE(info.profilingEnabled) << "profiling is reported live but the macros compiled to nothing";
#endif

#ifdef TRACY_ENABLE
		EXPECT_TRUE(info.tracyEnabled);
#else
		EXPECT_FALSE(info.tracyEnabled);
#endif
	}

	TEST(BuildInfo, DefaultConstructsToNothingPresent)
	{
		constexpr rhi::build_info blank{};

		static_assert(!blank.profilingEnabled);
		static_assert(!blank.tracyEnabled);

		static_assert(blank.versionMajor == rhi::VersionMajor);

		SUCCEED();
	}

} // namespace

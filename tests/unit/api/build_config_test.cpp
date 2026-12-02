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

#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/rhi.hpp"

#include <gtest/gtest.h>

#include <type_traits>

namespace rhi = azo::rhi;

namespace
{

	TEST(BuildConfig, TheClipSpaceSettlesOnceAndHoldsThatChoice)
	{
		EXPECT_EQ(rhi::get_clip_space(), rhi::clip_space_convention::eYUp) << "a process that never settles the convention runs on eYUp throughout";

		EXPECT_TRUE(rhi::set_clip_space(rhi::clip_space_convention::eYDown));
		EXPECT_EQ(rhi::get_clip_space(), rhi::clip_space_convention::eYDown);

		EXPECT_FALSE(rhi::set_clip_space(rhi::clip_space_convention::eYUp));
		EXPECT_EQ(rhi::get_clip_space(), rhi::clip_space_convention::eYDown);

		EXPECT_FALSE(rhi::set_clip_space(rhi::clip_space_convention::eYDown));
		EXPECT_EQ(rhi::get_clip_space(), rhi::clip_space_convention::eYDown);
	}

	TEST(BuildConfig, TheUmbrellaCarriesTheClipSpaceConvention)
	{
		static_assert(std::is_enum_v<rhi::clip_space_convention>);
		static_assert(std::is_same_v<decltype(rhi::get_clip_space()), rhi::clip_space_convention>);

		SUCCEED();
	}

} // namespace

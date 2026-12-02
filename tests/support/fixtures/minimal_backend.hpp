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

#pragma once

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"

#include <cstddef>
#include <string_view>

namespace azo::rhi::test::minimal
{

	struct headless_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.test.minimal";
		static constexpr std::string_view DisplayName	= "Minimal headless fixture";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<headless_api>);

	struct presenting_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.test.minimalPresenting";
		static constexpr std::string_view DisplayName	= "Minimal presenting fixture";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<presenting_api>);

	rhi::result<void> register_headless(graphics_api_registry & registry) AZO_NOEXCEPT;
	rhi::result<void> register_presenting(graphics_api_registry & registry) AZO_NOEXCEPT;

	[[nodiscard]] std::size_t headless_entry_count() AZO_NOEXCEPT;

	[[nodiscard]] std::size_t presenting_entry_count() AZO_NOEXCEPT;

	[[nodiscard]] std::size_t live_object_count() AZO_NOEXCEPT;

} // namespace azo::rhi::test::minimal

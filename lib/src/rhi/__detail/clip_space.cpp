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
#include "azoth/rhi/core/build_config.hpp"

#include <atomic>
#include <cstdint>
#include <utility>

namespace azo::rhi
{

	namespace
	{

		constexpr std::uint8_t Unsettled = 0;

		std::atomic<std::uint8_t> g_ClipSpace{ Unsettled };

		[[nodiscard]] constexpr std::uint8_t encode(const clip_space_convention convention) AZO_NOEXCEPT
		{
			return static_cast<std::uint8_t>(std::to_underlying(convention) + 1);
		}

	} // namespace

	bool set_clip_space(const clip_space_convention convention) AZO_NOEXCEPT
	{
		std::uint8_t expected = Unsettled;

		return g_ClipSpace.compare_exchange_strong(expected, encode(convention), std::memory_order_relaxed);
	}

	clip_space_convention get_clip_space() AZO_NOEXCEPT
	{
		return g_ClipSpace.load(std::memory_order_relaxed) == encode(clip_space_convention::eYDown) ? clip_space_convention::eYDown
																									: clip_space_convention::eYUp;
	}

} // namespace azo::rhi

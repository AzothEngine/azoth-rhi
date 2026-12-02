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

#include <cstdint>

namespace azo::rhi
{

	struct fiber_id final
	{
		std::uint64_t value = 0;

		[[nodiscard]] friend constexpr bool operator==(fiber_id lhs, fiber_id rhs) AZO_NOEXCEPT = default;
	};

	enum class threading_mode : std::uint8_t
	{
		eSingleThreaded, //!< The caller serializes device access.

		eThreads,

		eCooperative, //!< Requires the caller's sync_ops for device locks.
	};

	struct sync_ops final
	{
		void * context											 = nullptr;
		void * (*create)(void * context) AZO_NOEXCEPT				 = nullptr;
		void (*destroy)(void * context, void * lock) AZO_NOEXCEPT	 = nullptr;
		void (*acquire)(void * context, void * lock) AZO_NOEXCEPT	 = nullptr;
		// Must return at once and never park the caller. Queue submit calls it and must not wait.
		bool (*tryAcquire)(void * context, void * lock) AZO_NOEXCEPT = nullptr;
		void (*release)(void * context, void * lock) AZO_NOEXCEPT	 = nullptr;

		fiber_id (*currentFiber)(void * context) AZO_NOEXCEPT = nullptr;

		[[nodiscard]] constexpr bool is_complete() const AZO_NOEXCEPT
		{
			return create != nullptr && destroy != nullptr && acquire != nullptr && tryAcquire != nullptr && release != nullptr;
		}
	};

} // namespace azo::rhi

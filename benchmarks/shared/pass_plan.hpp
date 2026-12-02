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

#include "azoth/core/delegates/function_ref.hpp"

#include "shared/options.hpp"

#include <cstddef>
#include <cstdint> // NOLINT

namespace bench
{

	inline constexpr std::size_t SmallestPass = 16'384;

	inline constexpr double NanosecondsASecond = 1e9;

	struct pass_plan final
	{
		std::size_t commands = 0;

		double minTimeSeconds = 0.0;
	};

	using probe_pass = azo::function_ref<bool(std::size_t commands, std::uint64_t & wallNanoseconds, std::uint64_t & timedNanoseconds)>;

	[[nodiscard]] pass_plan plan_passes(
		const bench::options & options, std::size_t benchmarks, std::size_t repetitions, double preferredMinTimeSeconds, const probe_pass & probe);

	[[nodiscard]] bool warm_up(double milliseconds, const bench::options & options, const probe_pass & pass);

} // namespace bench

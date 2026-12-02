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

#include "shared/pass_plan.hpp"

#include "shared/options.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint> // NOLINT

namespace bench
{

	namespace
	{

		constexpr double SmallestMinTime = 1e-6;

		[[nodiscard]] double snap_down(const double seconds)
		{
			const double decade = std::pow(10.0, std::floor(std::log10(seconds)));
			const double digits = seconds / decade;

			if (digits >= 5.0)
			{
				return 5.0 * decade;
			}

			if (digits >= 2.0)
			{
				return 2.0 * decade;
			}

			return decade;
		}

	} // namespace

	pass_plan plan_passes(const bench::options & options, const std::size_t benchmarks, const std::size_t repetitions, const double preferredMinTimeSeconds,
		const probe_pass & probe)
	{
		pass_plan plan{};

		const double slots		 = static_cast<double>(std::max<std::size_t>(benchmarks, 1) * std::max<std::size_t>(repetitions, 1));
		const double budgetASlot = options.runBudgetSeconds / slots;

		const double passBudgetSeconds = std::min(options.passBudgetMilliseconds / 1000.0, budgetASlot);
		const std::size_t ceiling	   = std::max<std::size_t>(options.commandCeiling, 1);

		double acceptedSeconds = 0.0;

		double timedShare = 1.0;

		for (std::size_t commands = std::min(SmallestPass, ceiling);;)
		{
			std::uint64_t wallNanoseconds  = 0;
			std::uint64_t timedNanoseconds = 0;
			if (!probe(commands, wallNanoseconds, timedNanoseconds))
			{
				return pass_plan{};
			}

			const double passSeconds = static_cast<double>(wallNanoseconds) / NanosecondsASecond;

			if (passSeconds > passBudgetSeconds && plan.commands != 0)
			{
				break;
			}

			plan.commands	= commands;
			acceptedSeconds = passSeconds;

			if (wallNanoseconds > 0)
			{
				timedShare = static_cast<double>(timedNanoseconds) / static_cast<double>(wallNanoseconds);
			}

			if (commands >= ceiling || passSeconds > passBudgetSeconds)
			{
				break;
			}

			commands = std::min(commands * 2, ceiling);
		}

		const double passesAllowed	= acceptedSeconds > 0.0 ? std::max(1.0, budgetASlot / acceptedSeconds) : 1.0;
		const double affordableTime = passesAllowed * acceptedSeconds * timedShare;

		plan.minTimeSeconds = snap_down(std::max(std::min(preferredMinTimeSeconds, affordableTime), SmallestMinTime));

		return plan;
	}

	bool warm_up(const double milliseconds, const bench::options & options, const probe_pass & pass)
	{
		const double passBudgetSeconds = options.passBudgetMilliseconds / 1000.0;
		const std::size_t ceiling	   = std::max<std::size_t>(options.commandCeiling, 1);

		std::size_t commands = std::min(SmallestPass, ceiling);

		const std::chrono::steady_clock::time_point until =
			std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(milliseconds));

		while (std::chrono::steady_clock::now() < until)
		{
			std::uint64_t wallNanoseconds  = 0;
			std::uint64_t timedNanoseconds = 0;
			if (!pass(commands, wallNanoseconds, timedNanoseconds))
			{
				return false;
			}

			if (static_cast<double>(wallNanoseconds) / NanosecondsASecond < passBudgetSeconds)
			{
				commands = std::min(commands * 2, ceiling);
			}
		}

		return true;
	}

} // namespace bench

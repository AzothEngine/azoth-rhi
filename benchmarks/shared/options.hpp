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

#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/vector.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace bench
{

	struct options final
	{
		const char * backend = nullptr;

		std::size_t commandCeiling = 0;

		double passBudgetMilliseconds = 120.0;

		double runBudgetSeconds = 45.0;

		double warmupMilliseconds = 3000.0;

		double maxSpreadPercent = 0.0;

		azo::rhi::validation_mode validation = azo::rhi::validation_mode::eOff;
	};

	[[nodiscard]] std::string_view validation_name(azo::rhi::validation_mode mode);

	void report_error(std::string_view what, const azo::rhi::error & error);

	void print_own_options();

	void print_help();

	[[nodiscard]] bool parse_options(int argc, char ** argv, bench::options & options);

	[[nodiscard]] azo::vector<char *> with_flag_defaults(int argc, char ** argv, std::span<std::string> defaults);

	[[nodiscard]] std::size_t flag_value(std::span<char * const> args, std::string_view flag, std::size_t fallback);

	[[nodiscard]] bool names_flag(std::span<char * const> args, std::string_view flag);

	[[nodiscard]] bool names_option(std::span<char * const> args, std::string_view option);

} // namespace bench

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

#include "shared/options.hpp"

#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/vector.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <iterator>
#include <memory>
#include <print>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace rhi = azo::rhi;

namespace bench
{

	namespace
	{

		[[nodiscard]] bool parse_size(const std::string_view text, std::size_t & out)
		{
			const char * first = text.data();
			const char * last  = std::to_address(text.end());

			std::size_t parsed					= 0;
			const std::from_chars_result result = std::from_chars(first, last, parsed);
			if (result.ec != std::errc{} || result.ptr != last)
			{
				return false;
			}

			out = parsed;

			return true;
		}

		[[nodiscard]] bool parse_whole_number(const std::string_view text, double & out)
		{
			std::size_t parsed = 0;
			if (!parse_size(text, parsed))
			{
				return false;
			}

			out = static_cast<double>(parsed);

			return true;
		}

		[[nodiscard]] bool parse_validation(const std::string_view text, rhi::validation_mode & out)
		{
			if (text == "off")
			{
				out = rhi::validation_mode::eOff;
				return true;
			}

			if (text == "light")
			{
				out = rhi::validation_mode::eReleaseLight;
				return true;
			}

			if (text == "developer")
			{
				out = rhi::validation_mode::eDeveloper;
				return true;
			}

			return false;
		}

	} // namespace

	std::string_view validation_name(const rhi::validation_mode mode)
	{
		switch (mode)
		{
		case rhi::validation_mode::eOff:		  return "off";
		case rhi::validation_mode::eReleaseLight: return "light";
		case rhi::validation_mode::eDeveloper:	  return "developer";
		case rhi::validation_mode::eCapture:	  return "capture";
		}

		return "unknown";
	}

	void report_error(const std::string_view what, const rhi::error & error)
	{
		const char * const detail = error.message != nullptr ? error.message : "no diagnostic";
		if (error.nativeCode != 0)
		{
			// An HRESULT is read as hex and a VkResult as a signed integer.
			std::println("{}: {} (error code {}, native 0x{:08x} / {})",
				what,
				detail,
				static_cast<unsigned>(std::to_underlying(error.code)),
				static_cast<unsigned>(error.nativeCode),
				error.nativeCode);
			return;
		}

		std::println("{}: {} (error code {})", what, detail, static_cast<unsigned>(std::to_underlying(error.code)));
	}

	void print_own_options()
	{
		std::println("azoth-rhi options:");
		std::println("          [backend]");
		std::println("          [--commands N]           the most commands one pass may record");
		std::println("          [--pass-budget MS]       the wall time one pass may cost, which is what cuts the count above down");
		std::println("          [--run-budget SECONDS]   the wall time the whole run may cost");
		std::println("          [--warmup MS]            how long to record before the first figure is kept");
		std::println("          [--max-spread WHOLE_PERCENT]");
		std::println("          [--validation off|light|developer]");
	}

	void print_help()
	{
		benchmark::PrintDefaultHelp();
		print_own_options();
	}

	bool parse_options(const int argc, char ** argv, bench::options & options)
	{
		const std::span<char * const> args = std::span<char * const>(argv, static_cast<std::size_t>(argc)) | std::views::drop(1);

		for (auto it = args.begin(); it != args.end(); ++it)
		{
			const std::string_view argument = *it;

			if (!argument.starts_with("--"))
			{
				options.backend = *it;
				continue;
			}

			if (std::next(it) == args.end())
			{
				std::println("{} wants a value", argument);
				return false;
			}

			const std::string_view value = *++it;

			bool accepted = false;
			if (argument == "--commands")
			{
				accepted = parse_size(value, options.commandCeiling);
			}
			else if (argument == "--pass-budget")
			{
				accepted = parse_whole_number(value, options.passBudgetMilliseconds);
			}
			else if (argument == "--warmup")
			{
				accepted = parse_whole_number(value, options.warmupMilliseconds);
			}
			else if (argument == "--run-budget")
			{
				accepted = parse_whole_number(value, options.runBudgetSeconds);
			}
			else if (argument == "--max-spread")
			{
				accepted = parse_whole_number(value, options.maxSpreadPercent);
			}
			else if (argument == "--validation")
			{
				accepted = parse_validation(value, options.validation);
			}
			else
			{
				std::println("unknown option {}", argument);
				return false;
			}

			if (!accepted)
			{
				std::println("{} does not take {}", argument, value);
				return false;
			}
		}

		return true;
	}

	azo::vector<char *> with_flag_defaults(const int argc, char ** argv, const std::span<std::string> defaults)
	{
		azo::vector<char *> args;
		args.reserve(static_cast<std::size_t>(argc) + defaults.size() + 1);

		// The parsers downstream always skip a program name. A process started with no arguments has none.
		static std::string s_Unnamed;
		const std::span<char *> given(argv, static_cast<std::size_t>(argc));
		args.push_back(given.empty() ? s_Unnamed.data() : given.front());
		for (std::string & flag : defaults)
		{
			args.push_back(flag.data());
		}

		if (!given.empty())
		{
			const std::span<char *> rest = given.subspan(1);
			args.insert(args.end(), rest.begin(), rest.end());
		}

		return args;
	}

	namespace
	{

		[[nodiscard]] bool is_flag(const std::string_view argument, const std::string_view flag)
		{
			return argument.starts_with(flag) && argument.size() > flag.size() && argument.at(flag.size()) == '=';
		}

	} // namespace

	std::size_t flag_value(const std::span<char * const> args, const std::string_view flag, const std::size_t fallback)
	{
		std::size_t found = fallback;

		for (const char * const argument : args)
		{
			const std::string_view text = argument;
			if (!is_flag(text, flag))
			{
				continue;
			}

			std::size_t parsed = 0;
			if (parse_size(text.substr(flag.size() + 1), parsed))
			{
				found = parsed;
			}
		}

		return found;
	}

	bool names_flag(const std::span<char * const> args, const std::string_view flag)
	{
		return std::ranges::any_of(args,
			[flag](const char * const argument)
			{
				return is_flag(argument, flag);
			});
	}

	bool names_option(const std::span<char * const> args, const std::string_view option)
	{
		return std::ranges::any_of(args,
			[option](const char * const argument)
			{
				return std::string_view(argument) == option;
			});
	}

} // namespace bench

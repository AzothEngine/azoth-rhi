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

// Separate because backend_test's vtable needs default_device_desc. Suites with their own main do not define it.

#include "azoth/rhi/device/selection.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/vector.hpp"

#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

namespace azo::rhi::test
{

	namespace
	{

		[[nodiscard]] const azo::vector<test::backend> & available()
		{
			static std::deque<std::string> s_Names;
			static const azo::vector<test::backend> table = []
			{
				azo::vector<test::backend> entries;
				for (const backend_entry & entry : rhi::available_backends())
				{
					entries.push_back(test::backend{
						.id			   = entry.id,
						.canonicalName = s_Names.emplace_back(entry.canonicalName).c_str(),
						.shortName	   = s_Names.emplace_back(short_api_name(entry.canonicalName)).c_str(),
						.displayName   = s_Names.emplace_back(entry.displayName).c_str(),
						.RegisterInto  = entry.Register,
					});
				}

				return entries;
			}();

			return table;
		}

		[[nodiscard]] constexpr bool is_spacing(const char c) AZO_NOEXCEPT
		{
			return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
		}

		[[nodiscard]] constexpr std::string_view trimmed(std::string_view text) AZO_NOEXCEPT
		{
			while (!text.empty() && is_spacing(text.front()))
			{
				text.remove_prefix(1);
			}

			while (!text.empty() && is_spacing(text.back()))
			{
				text.remove_suffix(1);
			}

			return text;
		}

		[[nodiscard]] azo::vector<std::string_view> split(std::string_view rest)
		{
			azo::vector<std::string_view> names;
			while (!rest.empty())
			{
				const std::size_t comma		= rest.find(',');
				const std::string_view head = trimmed(rest.substr(0, comma));
				if (!head.empty())
				{
					names.push_back(head);
				}

				if (comma == std::string_view::npos)
				{
					break;
				}

				rest.remove_prefix(comma + 1);
			}

			return names;
		}

		[[nodiscard]] bool name_refers_to(const std::string_view name, const test::backend & backend) AZO_NOEXCEPT
		{
			return name == backend.shortName || name == backend.canonicalName;
		}

		[[nodiscard]] const azo::vector<test::backend> & selected()
		{
			static const azo::vector<test::backend> selected = []
			{
				const std::span<const test::backend> all	  = available_backends();
				const azo::vector<std::string_view> requested = split(requested_backends());
				if (requested.empty())
				{
					return azo::vector<test::backend>(all.begin(), all.end());
				}

				azo::vector<test::backend> filtered;
				for (const test::backend & backend : all)
				{
					const bool wanted = std::ranges::any_of(requested,
						[&backend](std::string_view name)
						{
							return name_refers_to(name, backend);
						});
					if (wanted)
					{
						filtered.push_back(backend);
					}
				}

				return filtered;
			}();

			return selected;
		}

	} // namespace

	std::span<const test::backend> available_backends() AZO_NOEXCEPT
	{
		return available();
	}

	std::span<const test::backend> selected_backends()
	{
		return selected();
	}

	std::string validate_backend_selection()
	{
		for (const char * variable : { "AZOTH_RHI_TEST_BACKENDS", "AZOTH_RHI_TEST_REQUIRE_BACKENDS" })
		{
			const std::string_view value = std::string_view{ variable } == "AZOTH_RHI_TEST_BACKENDS" ? requested_backends() : required_backends();

			std::string unknown;
			for (const std::string_view name : split(value))
			{
				const bool known = std::ranges::any_of(available_backends(),
					[name](const test::backend & backend)
					{
						return name_refers_to(name, backend);
					});
				if (!known)
				{
					if (!unknown.empty())
					{
						unknown += ", ";
					}

					unknown += name;
				}
			}

			if (unknown.empty())
			{
				continue;
			}

			std::string message = std::string{ variable } + " names backends this build does not have: " + unknown + ". Available:";
			for (const test::backend & backend : available_backends())
			{
				message += ' ';
				message += backend.shortName;
			}

			return message;
		}

		std::string excluded;
		for (const std::string_view name : split(required_backends()))
		{
			const bool selected = std::ranges::any_of(selected_backends(),
				[name](const test::backend & backend)
				{
					return name_refers_to(name, backend);
				});
			if (!selected)
			{
				if (!excluded.empty())
				{
					excluded += ", ";
				}

				excluded += name;
			}
		}

		if (!excluded.empty())
		{
			std::string message =
				"AZOTH_RHI_TEST_REQUIRE_BACKENDS names backends AZOTH_RHI_TEST_BACKENDS leaves out, so they would be skipped rather than "
				"required: " +
				excluded + ". Selected:";
			for (const test::backend & backend : selected_backends())
			{
				message += ' ';
				message += backend.shortName;
			}

			return message;
		}

		return {};
	}

	bool backend_is_required(const std::string_view shortName)
	{
		const azo::vector<std::string_view> required = split(required_backends());

		return std::ranges::any_of(available_backends(),
			[shortName, &required](const test::backend & backend)
			{
				return shortName == backend.shortName && std::ranges::any_of(required,
															 [&backend](std::string_view name)
															 {
																 return name_refers_to(name, backend);
															 });
			});
	}

	bool backend_is_selected(const std::string_view shortName)
	{
		return std::ranges::any_of(selected_backends(),
			[shortName](const test::backend & backend)
			{
				return shortName == backend.shortName;
			});
	}

	const test::backend * find_backend(const graphics_api_id id) AZO_NOEXCEPT
	{
		for (const test::backend & backend : available_backends())
		{
			if (backend.id == id)
			{
				return &backend;
			}
		}

		return nullptr;
	}

	namespace
	{

		constexpr std::size_t ValidationLogLimit = 16;

		[[nodiscard]] std::mutex & validation_log_mutex()
		{
			static std::mutex s_Mutex;

			return s_Mutex;
		}

		[[nodiscard]] azo::vector<std::string> & validation_log_lines()
		{
			static azo::vector<std::string> s_Lines;

			return s_Lines;
		}

	} // namespace

	void record_validation_message(const validation_message_severity severity, const char * message, void * /*userData*/) AZO_NOEXCEPT
	{
		if (severity != validation_message_severity::eError || message == nullptr)
		{
			return;
		}

		const std::scoped_lock held(validation_log_mutex());
		azo::vector<std::string> & lines = validation_log_lines();
		if (lines.size() < ValidationLogLimit)
		{
			lines.emplace_back(message);
		}
	}

	std::string validation_message_log()
	{
		const std::scoped_lock held(validation_log_mutex());
		const azo::vector<std::string> & lines = validation_log_lines();
		if (lines.empty())
		{
			return {};
		}

		std::string joined = "\nvalidation errors recorded by any device in this process:";
		for (const std::string & line : lines)
		{
			joined += "\n  ";
			joined += line;
		}

		return joined;
	}

	void clear_validation_message_log()
	{
		const std::scoped_lock held(validation_log_mutex());
		validation_log_lines().clear();
	}
} // namespace azo::rhi::test

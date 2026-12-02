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
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/version_numbers.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint>

namespace azo::rhi
{

	inline constexpr std::uint32_t VersionMajor = detail_rhi::GeneratedVersionMajor;
	inline constexpr std::uint32_t VersionMinor = detail_rhi::GeneratedVersionMinor;
	inline constexpr std::uint32_t VersionPatch = detail_rhi::GeneratedVersionPatch;

	namespace detail_rhi
	{
		inline constexpr std::size_t VersionStringCapacity = 33;

		[[nodiscard]] constexpr std::size_t digit_count(std::uint32_t value) AZO_NOEXCEPT
		{
			std::size_t digits = 1;
			while (value >= 10)
			{
				value /= 10;
				++digits;
			}

			return digits;
		}

		[[nodiscard]] consteval auto build_version_string(std::uint32_t major, std::uint32_t minor, std::uint32_t patch) AZO_NOEXCEPT
		{
			azo::array<char, VersionStringCapacity> text{};
			std::size_t at = 0;

			const auto append = [&text, &at](std::uint32_t value)
			{
				const std::size_t digits = digit_count(value);
				for (std::size_t i = digits; i > 0; --i)
				{
					azo::rhi::detail_rhi::at(text, at + i - 1) = static_cast<char>('0' + (value % 10));
					value /= 10;
				}

				at += digits;
			};

			append(major);
			azo::rhi::detail_rhi::at(text, at++) = '.';
			append(minor);
			azo::rhi::detail_rhi::at(text, at++) = '.';
			append(patch);
			azo::rhi::detail_rhi::at(text, at) = '\0';

			return text;
		}

		inline constexpr auto VersionStringStorage = build_version_string(VersionMajor, VersionMinor, VersionPatch);
	} // namespace detail_rhi

	inline constexpr c_string VersionString = detail_rhi::VersionStringStorage.data();

	struct build_info final
	{
		std::uint32_t versionMajor = VersionMajor;
		std::uint32_t versionMinor = VersionMinor;
		std::uint32_t versionPatch = VersionPatch;

		bool profilingEnabled = false;

		bool tracyEnabled = false;

		bool pixEnabled = false;
	};

	[[nodiscard]] constexpr build_info get_build_info() AZO_NOEXCEPT
	{
		build_info info{};

#ifdef AZOTH_RHI_ENABLE_PROFILING
		info.profilingEnabled = true;
#endif

#ifdef TRACY_ENABLE
		info.tracyEnabled = true;
#endif

#ifdef AZOTH_RHI_ENABLE_PIX
		info.pixEnabled = true;
#endif

		return info;
	}

} // namespace azo::rhi

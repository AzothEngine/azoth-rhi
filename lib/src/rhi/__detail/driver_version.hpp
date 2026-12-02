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
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/string.hpp"

#include <cstdint>
#include <format>
#include <iterator>

namespace azo::rhi
{
	namespace detail_driver_version
	{
		[[nodiscard]] constexpr std::uint32_t standard_major(const std::uint32_t v) AZO_NOEXCEPT
		{
			return (v >> 22) & 0x7FU;
		}

		[[nodiscard]] constexpr std::uint32_t standard_minor(const std::uint32_t v) AZO_NOEXCEPT
		{
			return (v >> 12) & 0x3FFU;
		}
	} // namespace detail_driver_version

	[[nodiscard]] inline azo::string format_vulkan_driver_version(const driver_id id, const std::uint32_t rawVersion)
	{
		std::uint32_t major = 0;
		std::uint32_t minor = 0;
		switch (id)
		{
		case driver_id::eNvidiaProprietary:
			major = rawVersion >> 22;
			minor = (rawVersion >> 14) & 0xFFU;
			break;
		case driver_id::eIntelProprietaryWindows:
			major = rawVersion >> 14;
			minor = rawVersion & 0x3FFFU;
			break;
		case driver_id::eQualcommProprietary:
			major = detail_driver_version::standard_major(rawVersion) | 0x200U;
			minor = detail_driver_version::standard_minor(rawVersion);
			break;
		case driver_id::eMoltenvk:
			major = rawVersion / 10000U;
			minor = (rawVersion / 100U) % 100U;
			break;
		default:
			major = detail_driver_version::standard_major(rawVersion);
			minor = detail_driver_version::standard_minor(rawVersion);
			break;
		}

		azo::string out;
		std::format_to(std::back_inserter(out), "{}.{}", major, minor);

		return out;
	}

	[[nodiscard]] inline azo::string format_d3d12_driver_version(const std::uint64_t umdVersion)
	{
		const auto product	  = static_cast<std::uint32_t>((umdVersion >> 48) & 0xFFFFU);
		const auto version	  = static_cast<std::uint32_t>((umdVersion >> 32) & 0xFFFFU);
		const auto subVersion = static_cast<std::uint32_t>((umdVersion >> 16) & 0xFFFFU);
		const auto build	  = static_cast<std::uint32_t>(umdVersion & 0xFFFFU);
		azo::string out;
		std::format_to(std::back_inserter(out), "{}.{}.{}.{}", product, version, subVersion, build);

		return out;
	}
} // namespace azo::rhi

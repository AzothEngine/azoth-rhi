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
#include "azoth/rhi/core/version.hpp"

#include <cstddef>
#include <cstdint>

// The entry point symbol carries this number. It stays a macro so the preprocessor can paste it.
#define AZO_RHI_MODULE_ABI_VERSION 3

namespace azo::rhi
{
	inline constexpr std::uint32_t ModuleAbiVersion = AZO_RHI_MODULE_ABI_VERSION;

	namespace detail_rhi
	{

		inline constexpr std::uint64_t StandardLibraryTag =
#ifdef _LIBCPP_VERSION
			(1ULL << 56)
	#ifdef _LIBCPP_ABI_VERSION
			| (static_cast<std::uint64_t>(_LIBCPP_ABI_VERSION) << 32)
	#endif
			| static_cast<std::uint64_t>(_LIBCPP_VERSION / 1000);
#elifdef __GLIBCXX__
			(2ULL << 56)
	#if defined(_GLIBCXX_USE_CXX11_ABI)
			| (static_cast<std::uint64_t>(_GLIBCXX_USE_CXX11_ABI) << 32)
	#endif
			;
#elif defined(_MSVC_STL_VERSION)
			(3ULL << 56) | (static_cast<std::uint64_t>(_MSVC_STL_VERSION) << 32);
#else
			0ULL;
#endif

		inline constexpr std::uint64_t NoExceptionsBit =
#ifdef AZOTH_RHI_NO_EXCEPTIONS
			1ULL << 63;
#else
			0ULL;
#endif

		// The boundary function types are AZO_NOEXCEPT. This switch changes their type.
		inline constexpr std::uint64_t NoexceptDisabledBit =
#if AZOTH_CONFIG_DISABLE_NOEXCEPT
			1ULL << 62;
#else
			0ULL;
#endif

#ifdef _MSVC_LANG
		inline constexpr std::uint64_t LanguageValue = _MSVC_LANG | NoExceptionsBit | NoexceptDisabledBit;
#else
		inline constexpr std::uint64_t LanguageValue = __cplusplus | NoExceptionsBit | NoexceptDisabledBit;
#endif

	} // namespace detail_rhi

	struct abi_stamp final
	{
		std::uint32_t moduleAbiVersion = ModuleAbiVersion;

		std::uint32_t pointerBits	  = sizeof(void *) * 8;
		std::uint64_t languageValue	  = detail_rhi::LanguageValue;
		std::uint64_t standardLibrary = detail_rhi::StandardLibraryTag;

		std::uint32_t rhiVersionMajor = VersionMajor;
		std::uint32_t rhiVersionMinor = VersionMinor;

		[[nodiscard]] friend constexpr bool operator==(const abi_stamp & lhs, const abi_stamp & rhs) AZO_NOEXCEPT = default;
	};

	[[nodiscard]] constexpr abi_stamp current_abi_stamp() AZO_NOEXCEPT
	{
		return abi_stamp{};
	}

} // namespace azo::rhi

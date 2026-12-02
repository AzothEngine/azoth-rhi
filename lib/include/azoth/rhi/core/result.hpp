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
#include <utility>

namespace azo::rhi
{

	enum class error_code : std::uint16_t // NOLINT(performance-enum-size)
	{
		eOk,
		eUnknown,
		eUnsupportedApi,
		eUnsupportedFeature,
		eUnsupportedFormat,
		eInvalidArgument,
		eInvalidHandle,
		eOutOfMemory,
		eOutOfHostMemory,
		eOutOfDeviceMemory,
		eMemoryBudgetExceeded,

		eResidencyFailed,

		eDeviceLost,

		eSurfaceLost,

		eSwapchainOutOfDate,

		eTimeout,
		eInvalidState,

		eValidationFailed,

		ePipelineCacheIncompatible,

		eNativeApiError,

		eIncompatibleAbi,

		eNoCompatibleAdapter,
	};

	struct error final
	{
		error_code code			= error_code::eOk;
		std::int32_t nativeCode = 0;
		const char * message	= nullptr;
	};

	template <class T>
	class result final
	{
	public:
		// Implicit so a function can return a value directly.
		// ReSharper disable once CppNonExplicitConvertingConstructor
		constexpr result(T value) AZO_NOEXCEPT : m_value(std::move(value)), m_hasValue(true) {} // NOLINT(*-explicit-constructor)

		// Implicit so a function can return an error directly.
		// ReSharper disable once CppNonExplicitConvertingConstructor
		constexpr result(rhi::error error) AZO_NOEXCEPT : m_error(error) {} // NOLINT(*-explicit-constructor)

		[[nodiscard]] constexpr bool has_value() const AZO_NOEXCEPT
		{
			return m_hasValue;
		}

		[[nodiscard]] constexpr explicit operator bool() const AZO_NOEXCEPT
		{
			return m_hasValue;
		}

		[[nodiscard]] constexpr T & value() & AZO_NOEXCEPT
		{
			return m_value;
		}

		[[nodiscard]] constexpr const T & value() const & AZO_NOEXCEPT
		{
			return m_value;
		}

		[[nodiscard]] constexpr T && value() && AZO_NOEXCEPT
		{
			return std::move(m_value);
		}

		[[nodiscard]] constexpr rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

	private:
		T m_value{};
		rhi::error m_error{};
		bool m_hasValue = false;
	};

	template <>
	class result<void> final
	{
	public:
		constexpr result() AZO_NOEXCEPT = default;

		// Implicit so a function can return an error directly.
		// ReSharper disable once CppNonExplicitConvertingConstructor
		constexpr result(rhi::error error) AZO_NOEXCEPT : m_error(error), m_hasValue(false) {} // NOLINT(*-explicit-constructor)

		[[nodiscard]] constexpr bool has_value() const AZO_NOEXCEPT
		{
			return m_hasValue;
		}

		[[nodiscard]] constexpr explicit operator bool() const AZO_NOEXCEPT
		{
			return m_hasValue;
		}

		[[nodiscard]] constexpr rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

	private:
		rhi::error m_error{};
		bool m_hasValue = true;
	};

} // namespace azo::rhi

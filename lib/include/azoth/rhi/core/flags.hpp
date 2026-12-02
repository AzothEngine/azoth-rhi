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

#include <type_traits>

namespace azo::rhi
{

	template <class E>
	concept flag_enum = std::is_enum_v<E> && requires { typename std::underlying_type_t<E>; };

	template <flag_enum E>
	class flags final
	{
	public:
		using underlying = std::underlying_type_t<E>;

		constexpr flags() AZO_NOEXCEPT = default;

		// Implicit so one enum value converts to flags<E>.
		// NOLINTNEXTLINE(cppcoreguidelines-explicit-constructor, misc-explicit-constructor)
		constexpr flags(E value) AZO_NOEXCEPT : m_bits(static_cast<underlying>(value)) {}

		constexpr explicit flags(underlying bits) AZO_NOEXCEPT : m_bits(bits) {}

		[[nodiscard]] constexpr underlying bits() const AZO_NOEXCEPT
		{
			return m_bits;
		}

		[[nodiscard]] constexpr bool empty() const AZO_NOEXCEPT
		{
			return m_bits == 0;
		}

		[[nodiscard]] constexpr bool contains(E value) const AZO_NOEXCEPT
		{
			const auto bit = static_cast<underlying>(value);

			return (m_bits & bit) == bit;
		}

		[[nodiscard]] constexpr bool contains(flags other) const AZO_NOEXCEPT
		{
			return (m_bits & other.m_bits) == other.m_bits;
		}

		constexpr flags & operator|=(flags other) AZO_NOEXCEPT
		{
			m_bits |= other.m_bits;

			return *this;
		}

		constexpr flags & operator&=(flags other) AZO_NOEXCEPT
		{
			m_bits &= other.m_bits;

			return *this;
		}

		constexpr flags & operator^=(flags other) AZO_NOEXCEPT
		{
			m_bits ^= other.m_bits;

			return *this;
		}

		[[nodiscard]] friend constexpr flags operator|(flags lhs, flags rhs) AZO_NOEXCEPT
		{
			return flags(lhs.m_bits | rhs.m_bits);
		}

		[[nodiscard]] friend constexpr flags operator&(flags lhs, flags rhs) AZO_NOEXCEPT
		{
			return flags(lhs.m_bits & rhs.m_bits);
		}

		[[nodiscard]] friend constexpr flags operator^(flags lhs, flags rhs) AZO_NOEXCEPT
		{
			return flags(lhs.m_bits ^ rhs.m_bits);
		}

		[[nodiscard]] friend constexpr flags operator~(flags value) AZO_NOEXCEPT
		{
			return flags(static_cast<underlying>(~value.m_bits));
		}

		[[nodiscard]] friend constexpr bool operator==(flags lhs, flags rhs) AZO_NOEXCEPT = default;

	private:
		underlying m_bits = 0;
	};

} // namespace azo::rhi

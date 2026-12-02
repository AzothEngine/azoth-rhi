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

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/debug/bounds.hpp"

#include <cstddef>

namespace azo::rhi::detail_rhi
{
	using azo::at;

	template <class Container, class U>
	[[nodiscard]] bool try_push_back(Container & into, U && value) AZO_NOEXCEPT
	{
#ifdef AZOTH_RHI_NO_EXCEPTIONS
		into.push_back(AZO_FWD(value));
		return true;
#else
		try
		{
			into.push_back(AZO_FWD(value));
			return true;
		}
		catch (...)
		{
			return false;
		}
#endif
	}

	template <class Container>
	[[nodiscard]] bool try_reserve(Container & vec, const std::size_t count) AZO_NOEXCEPT
	{
#ifdef AZOTH_RHI_NO_EXCEPTIONS
		vec.reserve(count);
		return true;
#else
		try
		{
			vec.reserve(count);
			return true;
		}
		catch (...)
		{
			return false;
		}
#endif
	}

	template <class Map, class Key, class Value>
	[[nodiscard]] bool try_insert_or_assign(Map & into, const Key & key, Value && value) AZO_NOEXCEPT
	{
#ifdef AZOTH_RHI_NO_EXCEPTIONS
		into.insert_or_assign(key, AZO_FWD(value));
		return true;
#else
		try
		{
			into.insert_or_assign(key, AZO_FWD(value));
			return true;
		}
		catch (...)
		{
			return false;
		}
#endif
	}

} // namespace azo::rhi::detail_rhi

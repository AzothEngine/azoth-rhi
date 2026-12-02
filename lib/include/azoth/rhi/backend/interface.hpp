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
#include "azoth/core/stl/hash.hpp"

// ReSharper disable once CppUnusedIncludeDirective
#include <cstdint>
#include <string_view>

namespace azo::rhi
{

	struct interface_id final
	{
		std::uint64_t value = 0;

		[[nodiscard]] friend constexpr bool operator==(interface_id lhs, interface_id rhs) AZO_NOEXCEPT = default;
	};

	[[nodiscard]] consteval interface_id make_interface_id(const std::string_view name) AZO_NOEXCEPT
	{
		return interface_id{ hash::fnv1a64_hash(name) };
	}

	struct interface_header final
	{
		std::uint32_t byteSize = 0;
		std::uint32_t version  = 0;
	};

	struct backend_object final
	{
		const void * (*queryInterface)(void * object, interface_id id, std::uint32_t minVersion) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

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

#include "harness/environment.hpp"

#include "azoth/core/platform/env.hpp"

#include <algorithm>
#include <cstdint> // NOLINT
#include <string>
#include <string_view>

namespace azo::rhi::test
{

	std::string_view requested_backends()
	{
		static const std::string value = azo::getenv("AZOTH_RHI_TEST_BACKENDS").value_or("");

		return value;
	}

	std::string_view required_backends()
	{
		static const std::string value = azo::getenv("AZOTH_RHI_TEST_REQUIRE_BACKENDS").value_or("");

		return value;
	}

	std::uint32_t stress_scale()
	{
		static const std::uint32_t value = azo::getenv_number<std::uint32_t>("AZOTH_RHI_TEST_STRESS_SCALE").value_or(1);

		return value;
	}

	std::uint32_t scaled_iterations(const std::uint32_t baseline)
	{
		return std::max(1u, baseline * stress_scale());
	}

} // namespace azo::rhi::test

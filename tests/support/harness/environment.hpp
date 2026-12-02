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

#include "azoth/rhi/device/device.hpp"

#include <cstdint> // NOLINT
#include <string_view>

#ifndef AZOTH_RHI_TEST_VALIDATION_MODE
	#define AZOTH_RHI_TEST_VALIDATION_MODE eDeveloper
#endif

#ifndef AZOTH_RHI_TEST_CONFIGURATION_NAME
	#define AZOTH_RHI_TEST_CONFIGURATION_NAME "validation-eDeveloper"
#endif

namespace azo::rhi::test
{

	constexpr rhi::validation_mode ValidationMode = rhi::validation_mode::AZOTH_RHI_TEST_VALIDATION_MODE;

	constexpr bool ValidatesFully = ValidationMode == rhi::validation_mode::eDeveloper || ValidationMode == rhi::validation_mode::eCapture;

	constexpr bool ValidatesHandles = ValidationMode != rhi::validation_mode::eOff;

	inline constexpr std::uint64_t WaitTimeoutNanoseconds = 5'000'000'000ULL;

	[[nodiscard]] std::string_view requested_backends();

	[[nodiscard]] std::string_view required_backends();

	[[nodiscard]] std::uint32_t stress_scale();

	[[nodiscard]] std::uint32_t scaled_iterations(std::uint32_t baseline);

} // namespace azo::rhi::test

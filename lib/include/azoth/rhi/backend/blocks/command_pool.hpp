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
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/c_string.hpp"

namespace azo::rhi
{
	struct command_pool_api final
	{
		interface_header header
		{
			.byteSize = sizeof(command_pool_api),
			.version  = 1,
		};

		/**
		 * \brief Allocates a command list with an optional debug name. Returns nullptr on failure.
		 */
		void * (*allocate)(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief The retire point covers submitted work using the pool's command lists.
		 */
		bool (*reset)(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};
} // namespace azo::rhi

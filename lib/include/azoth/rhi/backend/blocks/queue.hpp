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

#include <cstdint>

namespace azo::rhi
{

	struct queue_api final
	{
		interface_header header
		{
			.byteSize = sizeof(queue_api),
			.version  = 1,
		};

		queue_type (*getType)(void * impl) AZO_NOEXCEPT = nullptr;

		bool (*submit)(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Waits on the host until previously submitted queue work completes.
		 */
		bool (*waitIdle)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*getCompletedValue)(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Waits on the host for the timeline value. Returns false on timeout or failure.
		 */
		bool (*wait)(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Signals a timeline from the host.
		 */
		bool (*signal)(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Colors are packed RGBA with red in the most significant byte.
		 */
		bool (*beginDebugLabel)(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*endDebugLabel)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct sparse_api final
	{
		interface_header header
		{
			.byteSize = sizeof(sparse_api),
			.version  = 1,
		};

		bool (*bindSparse)(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

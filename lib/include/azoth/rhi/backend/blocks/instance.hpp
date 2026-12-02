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

#include <cstdint>
#include <span>

namespace azo::rhi
{

	struct instance_api final
	{
		interface_header header
		{
			.byteSize = sizeof(instance_api),
			.version  = 1,
		};

		graphics_api_id (*getGraphicsApiId)(void * impl) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Reports the total adapter count even past the span size. An empty span only queries the count.
		 */
		bool (*enumerateAdapters)(void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT = nullptr;

		void * (*createDevice)(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		void (*destroyInstance)(void * impl) AZO_NOEXCEPT = nullptr;
	};

	struct external_capability_api final
	{
		interface_header header
		{
			.byteSize = sizeof(external_capability_api),
			.version  = 1,
		};

		/**
		 * \brief A successful query may report that importing or exporting is unsupported.
		 */
		bool (*queryExternalHandleSupport)(
			void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

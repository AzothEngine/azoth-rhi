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
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/api.hpp"

#include <cstddef>

namespace azo::rhi
{

	struct surface_request final
	{
		interface_id id{};
		std::size_t byteSize = 0;
		void * payload		 = nullptr;
	};

	template <class Payload>
	[[nodiscard]] Payload * surface_payload_of(const surface_request & request) AZO_NOEXCEPT
	{
		if (request.id != Payload::Id || request.payload == nullptr || request.byteSize < sizeof(Payload))
		{
			return nullptr;
		}

		return static_cast<Payload *>(request.payload);
	}

	class AZO_RHI_API surface_source
	{
	public:
		surface_source()								   = default;
		surface_source(const surface_source &)			   = delete;
		surface_source & operator=(const surface_source &) = delete;
		surface_source(surface_source &&)				   = delete;
		surface_source & operator=(surface_source &&)	   = delete;
		virtual ~surface_source()						   = default;

		[[nodiscard]] virtual bool provide(const surface_request & request) = 0;
	};

} // namespace azo::rhi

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

#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/surface_source.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <memory>

namespace azo::rhi
{

	class AZO_RHI_API presentation_backend
	{
	public:
		presentation_backend()										   = default;
		presentation_backend(const presentation_backend &)			   = delete;
		presentation_backend & operator=(const presentation_backend &) = delete;
		presentation_backend(presentation_backend &&)				   = delete;
		presentation_backend & operator=(presentation_backend &&)	   = delete;
		virtual ~presentation_backend()								   = default;

		[[nodiscard]] virtual bool init_instance_loader(surface_source & source) = 0;

		[[nodiscard]] virtual surface_handle create_surface(surface_source & source, rhi::device device) = 0;
	};

	[[nodiscard]] AZO_RHI_API graphics_api_id select_graphics_api(const char * requestedOverride = nullptr);

	[[nodiscard]] AZO_RHI_API std::unique_ptr<presentation_backend> make_presentation_backend(graphics_api_id api);

} // namespace azo::rhi

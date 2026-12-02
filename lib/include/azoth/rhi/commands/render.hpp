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

#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{

	struct clear_color final
	{
		float r = 0.0f;
		float g = 0.0f;
		float b = 0.0f;
		float a = 0.0f;
	};

	struct clear_depth_stencil final
	{
		float depth			  = 1.0f;
		std::uint32_t stencil = 0;
	};

	struct rendering_attachment final
	{
		texture_view_handle view{};
		resource_state state{};
		load_op load   = load_op::eLoad;
		store_op store = store_op::eStore;
		clear_color clearColor{};
		clear_depth_stencil clearDepthStencil{};
	};

	struct rendering_timestamp_writes final
	{
		query_pool_handle pool{};
		std::uint32_t beginQuery = InvalidIndex;
		std::uint32_t endQuery	 = InvalidIndex;
	};

	struct begin_rendering_desc final
	{
		std::span<const rendering_attachment> colors;
		const rendering_attachment * depthStencil = nullptr;

		std::uint32_t x		 = 0;
		std::uint32_t y		 = 0;
		std::uint32_t width	 = 0;
		std::uint32_t height = 0;

		std::uint32_t layers = 1;

		const rendering_timestamp_writes * timestamps = nullptr;
	};

} // namespace azo::rhi

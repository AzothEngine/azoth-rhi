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

#include "azoth/rhi/core/handle.hpp"

namespace azo::rhi
{

	struct buffer_tag final
	{
	};

	struct texture_tag final
	{
	};

	struct texture_view_tag final
	{
	};

	struct sampler_tag final
	{
	};

	struct heap_tag final
	{
	};

	struct descriptor_set_layout_tag final
	{
	};

	struct descriptor_set_tag final
	{
	};

	struct descriptor_arena_tag final
	{
	};

	struct pipeline_layout_tag final
	{
	};

	struct graphics_pipeline_tag final
	{
	};

	struct compute_pipeline_tag final
	{
	};

	struct ray_tracing_pipeline_tag final
	{
	};

	struct pipeline_cache_tag final
	{
	};

	struct acceleration_structure_tag final
	{
	};

	struct query_pool_tag final
	{
	};

	struct timeline_tag final
	{
	};

	struct binary_semaphore_tag final
	{
	};

	using buffer_handle					= azo::handle<buffer_tag>;
	using texture_handle				= azo::handle<texture_tag>;
	using texture_view_handle			= azo::handle<texture_view_tag>;
	using sampler_handle				= azo::handle<sampler_tag>;
	using heap_handle					= azo::handle<heap_tag>;
	using descriptor_set_layout_handle	= azo::handle<descriptor_set_layout_tag>;
	using descriptor_set_handle			= azo::handle<descriptor_set_tag>;
	using descriptor_arena_handle		= azo::handle<descriptor_arena_tag>;
	using pipeline_layout_handle		= azo::handle<pipeline_layout_tag>;
	using graphics_pipeline_handle		= azo::handle<graphics_pipeline_tag>;
	using compute_pipeline_handle		= azo::handle<compute_pipeline_tag>;
	using ray_tracing_pipeline_handle	= azo::handle<ray_tracing_pipeline_tag>;
	using pipeline_cache_handle			= azo::handle<pipeline_cache_tag>;
	using acceleration_structure_handle = azo::handle<acceleration_structure_tag>;
	using query_pool_handle				= azo::handle<query_pool_tag>;
	using timeline_handle				= azo::handle<timeline_tag>;
	using binary_semaphore_handle		= azo::handle<binary_semaphore_tag>;

} // namespace azo::rhi

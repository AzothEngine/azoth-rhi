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
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{

	enum class native_mutation_access : std::uint8_t
	{
		eReadOnly,
		eReadWrite,
	};

	struct native_touched_buffer final
	{
		buffer_handle buffer{};
		native_mutation_access access = native_mutation_access::eReadOnly;
		bool finalStateUnknown		  = false;
		resource_state finalState{};
	};

	struct native_touched_texture final
	{
		texture_handle texture{};
		native_mutation_access access = native_mutation_access::eReadOnly;
		bool finalStateUnknown		  = false;
		texture_subresource_range range{};
		resource_state finalState{};
	};

	struct native_mutation_desc final
	{
		std::span<const native_touched_buffer> buffers;
		std::span<const native_touched_texture> textures;
		c_string debugName = nullptr;
	};

	enum class adopted_lifetime : std::uint8_t
	{
		eRhiOwns,

		eCallerOwns,
	};

	struct adopted_buffer_desc final
	{
		buffer_desc desc{};
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;

		resource_state initialState{};

		queue_ownership initialOwnership{};
		c_string debugName = nullptr;
	};

	struct adopted_texture_desc final
	{
		texture_desc desc{};
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;
		resource_state initialState{};

		queue_ownership initialOwnership{};
		c_string debugName = nullptr;
	};

	struct adopted_texture_view_desc final
	{
		texture_handle texture{};

		rhi::format format		  = format::eUndefined;
		sample_count samples	  = sample_count::e1;
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;
		c_string debugName		  = nullptr;
	};

	struct adopted_sampler_desc final
	{
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;
		c_string debugName		  = nullptr;
	};

	template <graphics_api_tag Api>
	struct native_buffer;

	template <graphics_api_tag Api>
	struct native_texture;

	struct adopted_timeline_desc final
	{
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;
		c_string debugName		  = nullptr;
	};

	struct adopted_binary_semaphore_desc final
	{
		adopted_lifetime lifetime = adopted_lifetime::eCallerOwns;
		c_string debugName		  = nullptr;
	};

	template <graphics_api_tag Api>
	struct native_texture_view;

	template <graphics_api_tag Api>
	struct native_sampler;

	template <graphics_api_tag Api>
	struct native_timeline;

	template <graphics_api_tag Api>
	struct native_binary_semaphore;

	namespace native
	{

		template <graphics_api_tag Api>
		struct native_access;

		template <typename Api>
		concept has_native_access = graphics_api_tag<Api> && requires { sizeof(native_access<Api>); };

	} // namespace native

} // namespace azo::rhi

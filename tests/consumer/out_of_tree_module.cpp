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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/module/entry_point.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint> // NOLINT
#include <span>
#include <string_view>

namespace
{

	struct consumer_module_api final : azo::rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "consumer.rhi.module";
		static constexpr std::string_view DisplayName	= "Out Of Tree Module";
		static constexpr azo::rhi::graphics_api_id Id	= azo::rhi::make_graphics_api_id(CanonicalName);
	};

	azo::rhi::instance_api g_Table{};

	[[nodiscard]] const void * query_interface(void *, const azo::rhi::interface_id, const std::uint32_t) AZO_NOEXCEPT
	{
		return &g_Table;
	}

	constexpr azo::rhi::backend_object Published{ .queryInterface = &query_interface };
	azo::rhi::backend_object g_Object = Published;

	azo::rhi::result<void> register_consumer_module(azo::rhi::graphics_api_registry & registry) AZO_NOEXCEPT
	{
		azo::rhi::backend_create_info info{};
		info.info.canonicalName = consumer_module_api::CanonicalName;
		info.info.displayName	= consumer_module_api::DisplayName;
		info.createInstance		= [](const void *, azo::rhi::error *) AZO_NOEXCEPT
		{
			return static_cast<void *>(nullptr);
		};

		return registry.Register<consumer_module_api>(info);
	}

	[[nodiscard]] std::size_t live_objects() AZO_NOEXCEPT
	{
		return 0;
	}

	constinit azo::array<azo::rhi::backend_entry, 1> g_Entries{};

	[[nodiscard]] bool describe(azo::rhi::module_description & description) AZO_NOEXCEPT
	{
		g_Entries[0] = azo::rhi::backend_entry{
			.id			   = consumer_module_api::Id,
			.canonicalName = consumer_module_api::CanonicalName,
			.displayName   = consumer_module_api::DisplayName,
			.Register	   = &register_consumer_module,
		};

		description.entries			= g_Entries.data();
		description.entryCount		= g_Entries.size();
		description.liveObjectCount = &live_objects;

		return true;
	}

} // namespace

AZO_RHI_DEFINE_MODULE(describe)

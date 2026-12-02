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
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"

#include <string_view>

namespace
{

	struct object_library_api final : azo::rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "studio.rhi.objectlib";
		static constexpr std::string_view DisplayName	= "Studio Object Library";
		static constexpr azo::rhi::graphics_api_id Id	= azo::rhi::make_graphics_api_id(CanonicalName);
	};

	static_assert(azo::rhi::graphics_api_tag<object_library_api>);

	[[nodiscard]] azo::rhi::backend_create_info create_info() AZO_NOEXCEPT
	{
		azo::rhi::backend_create_info info{};
		info.info.canonicalName = object_library_api::CanonicalName;
		info.info.displayName	= object_library_api::DisplayName;
		info.createInstance		= [](const void *, azo::rhi::error *) AZO_NOEXCEPT
		{
			return static_cast<void *>(nullptr);
		};

		return info;
	}

	azo::rhi::result<void> register_object_library_backend(azo::rhi::graphics_api_registry & registry) AZO_NOEXCEPT
	{
		return registry.Register<object_library_api>(create_info());
	}

} // namespace

AZO_RHI_REGISTER_BACKEND(azo::rhi::make_backend_entry<object_library_api>(&register_object_library_backend));

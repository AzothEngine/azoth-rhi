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

#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/device_config.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi::native
{

	enum class vulkan_rendering_lowering : std::uint8_t
	{
		eAutomatic, //!< Prefers dynamic rendering and falls back to render pass objects.

		eDynamicRendering, //!< Device creation fails if the adapter lacks dynamic rendering.

		eRenderPassObjects,
	};

	struct vulkan_instance_config final
	{
		interface_header header
		{
			.byteSize = sizeof(vulkan_instance_config),
			.version  = 1,
		};

		api_version minimumInstanceVersion{};
		std::span<const char * const> instanceExtensions;
	};

	template <>
	struct instance_config_for<vulkan_api> final
	{
		using config = vulkan_instance_config;
	};

	struct vulkan_device_config final
	{
		interface_header header
		{
			.byteSize = sizeof(vulkan_device_config),
			.version  = 2,
		};

		api_version deviceVersion{};

		vulkan_rendering_lowering renderingLowering = vulkan_rendering_lowering::eAutomatic;

		std::span<const char * const> deviceExtensions;
	};

	template <>
	struct device_config_for<vulkan_api> final
	{
		using config = vulkan_device_config;
	};

} // namespace azo::rhi::native

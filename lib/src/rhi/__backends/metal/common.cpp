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
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLAllocation.hpp>
#include <Metal/MTLResidencySet.hpp>

#include <cstddef>
#include <string_view>
#include <utility>

namespace azo::rhi::metal
{
	bool metal_refuse_unexportable(
		const flags<external_handle_type> declared, const flags<external_handle_type> allowed, const char * what, rhi::error * error) AZO_NOEXCEPT
	{
		const flags<external_handle_type> unsupported = declared & ~allowed;

		return unsupported.empty() ? true : fail(error, error_code::eUnsupportedFeature, what);
	}

	[[nodiscard]] void * alloc_object(metal_device * device, const backend_object * published, queue_type queueType)
	{
		metal_object * object = device->objects.New();
		if (object == nullptr)
		{
			return nullptr;
		}

		object->object	  = published;
		object->owner	  = device;
		object->queueType = queueType;
		object->list	  = nullptr;

		return object;
	}

	[[nodiscard]] metal_backend_owner & backend_owner()
	{
		static metal_backend_owner s_Owner;

		return s_Owner;
	}

	graphics_api_id metal_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return metal_api::Id;
	}

	std::string_view metal_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return metal_api::DisplayName;
	}

	const device_caps & metal_device_caps(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal_device *>(impl)->caps;
	}

	const adapter_info & metal_device_adapter_info(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal_device *>(impl)->adapter;
	}

	validation_message_counts metal_device_validation_message_counts([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return {};
	}

} // namespace azo::rhi::metal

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

#include "azoth/rhi/backend/__detail/resource_tables.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/object_pool.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace azo::rhi::null
{
	struct null_device;

	inline constexpr std::uint32_t NullSwapchainImages = 3;

	struct null_object final
	{
		const backend_object * object = nullptr;
		null_device * owner			  = nullptr;
		queue_type queueType		  = queue_type::eGraphics;

		azo::array<texture_handle, NullSwapchainImages> backBuffers{};
		azo::array<texture_view_handle, NullSwapchainImages> backBufferViews{};
		azo::array<binary_semaphore_handle, NullSwapchainImages> presentSemaphores{};

		azo::vector<null_object *> lists;
		std::size_t handedOut = 0;

		list_lifecycle lifecycle = list_lifecycle::eFresh;
		bool rendering			 = false;
		pass_timestamp_scope passScope{};
	};

	struct null_instance final
	{
		const backend_object * object = nullptr;
	};

	struct null_slot_tag final
	{
	};

	struct null_handle_record final
	{
		slot_lifetime lifetime = slot_lifetime::eOwned;

		texture_desc desc{};
		buffer_desc bufferDesc{};

		AZO_RHI_PROFILE_ALLOCATION(detail_rhi::unkept, memory);
	};

	struct null_device final
	{
		const backend_object * object = nullptr;
		std::atomic<std::uint32_t> nextHandleIndex{ 0 };
		std::atomic<std::uint64_t> pendingRetire{ 0 };
		validation_mode validation = validation_mode::eReleaseLight;

		null_instance * instanceWrapper = nullptr;

		std::uint32_t deviceTag = 0;

		device_caps caps{};
		adapter_info adapter{};

		detail_rhi::typed_object_pool<null_object> objects{ 64, 0, "rhi.null.objects" };

		detail_rhi::resource_tables<null_slot_tag, null_handle_record> handles;

		~null_device()
		{
			objects.reset();
		}

		null_device()								 = default;
		null_device(const null_device &)			 = delete;
		null_device & operator=(const null_device &) = delete;
		null_device(null_device &&)					 = delete;
		null_device & operator=(null_device &&)		 = delete;
	};

} // namespace azo::rhi::null

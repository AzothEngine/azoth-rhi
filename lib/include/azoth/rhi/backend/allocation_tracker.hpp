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
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/flat_hash_map.hpp"
#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/allocator.hpp"

#include <cstddef>
// ReSharper disable once CppUnusedIncludeDirective
#include <cstdint>

namespace azo::rhi::detail_rhi
{

	class AZO_RHI_API allocation_tracker final
	{
	public:
		[[nodiscard]] bool record(resource_type type, raw_handle handle, const memory_span & span) AZO_NOEXCEPT;

		[[nodiscard]] bool retire(resource_type type, raw_handle handle, const destroy_desc & desc, memory_span & out) AZO_NOEXCEPT;

		void take_releasable(resource_type type, timeline_handle timeline, std::uint64_t completedValue, azo::vector<memory_span> & out) AZO_NOEXCEPT;

		void take_all(resource_type type, azo::vector<memory_span> & out) AZO_NOEXCEPT;

		void forget() AZO_NOEXCEPT;

		[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT;

	private:
		struct pending final
		{
			memory_span span{};
			retire_point safeAfter{};
		};

		struct device_records final
		{
			azo::flat_hash_map<std::uint64_t, memory_span> live;
			azo::vector<allocation_tracker::pending> pending;
		};

		[[nodiscard]] static std::uint64_t keyOf(resource_type type, raw_handle handle) AZO_NOEXCEPT;

		azo::array<device_records, ResourceTypeCount> m_records;
	};

} // namespace azo::rhi::detail_rhi

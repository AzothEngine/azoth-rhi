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

#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/host/profiler.hpp"

#include <atomic>
#include <cstdint>

namespace azo::rhi::detail_rhi
{
	namespace
	{
		std::atomic<device_memory_allocator *> g_DeviceAllocator{ nullptr };
		std::atomic<rhi::profiler *> g_Profiler{ nullptr };
		std::atomic<std::uint64_t> g_ReentrancyViolations{ 0 };
		thread_local int g_TGuardsHeld = 0;
	} // namespace

	std::atomic<device_memory_allocator *> & device_allocator_slot() AZO_NOEXCEPT
	{
		return g_DeviceAllocator;
	}

	std::atomic<rhi::profiler *> & profiler_slot() AZO_NOEXCEPT
	{
		return g_Profiler;
	}

	int & guards_held() AZO_NOEXCEPT
	{
		return g_TGuardsHeld;
	}

	std::atomic<std::uint64_t> & reentrancy_violation_count() AZO_NOEXCEPT
	{
		return g_ReentrancyViolations;
	}

	AZO_RHI_PROFILE_LOCKABLE_TYPE(spin_lock) & lifetime_guard() AZO_NOEXCEPT
	{
		static AZO_RHI_PROFILE_LOCKABLE(spin_lock, s_Guard, "rhi.lifetime");

		return s_Guard;
	}
} // namespace azo::rhi::detail_rhi

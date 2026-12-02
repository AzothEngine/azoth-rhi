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
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <atomic>
#include <cstdint>

namespace azo::rhi
{

	class device;

	struct memory_request final
	{
		std::uint64_t size		= 0;
		std::uint64_t alignment = 0;

		heap_type heapType = heap_type::eGpuLocal;

		bool forBuffer = false;

		bool forTexture = false;

		bool allowAliasing = false;
		c_string debugName = nullptr;
	};

	struct memory_span final
	{
		heap_handle heap{};
		std::uint64_t offset = 0;
		std::uint64_t size	 = 0;

		void * userData = nullptr;

		[[nodiscard]] constexpr bool is_valid() const AZO_NOEXCEPT
		{
			return heap.is_valid();
		}
	};

	struct memory_stats final
	{
		std::uint64_t heapCount		  = 0;
		std::uint64_t reservedBytes	  = 0;
		std::uint64_t allocatedBytes  = 0;
		std::uint64_t liveAllocations = 0;
	};

	class AZO_RHI_API device_memory_allocator
	{
	public:
		device_memory_allocator()											 = default;
		device_memory_allocator(const device_memory_allocator &)			 = delete;
		device_memory_allocator & operator=(const device_memory_allocator &) = delete;
		device_memory_allocator(device_memory_allocator &&)					 = delete;
		device_memory_allocator & operator=(device_memory_allocator &&)		 = delete;
		virtual ~device_memory_allocator()									 = default;

		[[nodiscard]] virtual bool allocate(rhi::device device, const memory_request & request, memory_span & out) = 0;

		virtual void free(rhi::device device, const memory_span & span) = 0;

		[[nodiscard]] virtual memory_stats stats() const
		{
			return {};
		}
	};

	namespace detail_rhi
	{
		[[nodiscard]] AZO_RHI_API std::atomic<device_memory_allocator *> & device_allocator_slot() AZO_NOEXCEPT;
	} // namespace detail_rhi

	AZO_RHI_API void set_device_memory_allocator(device_memory_allocator * allocator) AZO_NOEXCEPT;

	[[nodiscard]] AZO_RHI_API device_memory_allocator * get_device_memory_allocator() AZO_NOEXCEPT;

	[[nodiscard]] constexpr heap_type heap_type_for_usage(memory_usage usage) AZO_NOEXCEPT
	{
		switch (usage)
		{
		case memory_usage::eCpuUpload:
		case memory_usage::eCpuToGpu:	 return heap_type::eCpuUpload;
		case memory_usage::eCpuReadback: return heap_type::eCpuReadback;
		default:						 return heap_type::eGpuLocal;
		}
	}

} // namespace azo::rhi

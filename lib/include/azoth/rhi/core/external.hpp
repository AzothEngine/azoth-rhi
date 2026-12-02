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
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstdint>
#include <utility>

namespace azo::rhi
{

	enum class external_handle_type : std::uint32_t // NOLINT(performance-enum-size)
	{
		eOpaqueFd = 1u << 0u,

		eOpaqueWin32 = 1u << 1u,

		eOpaqueWin32Kmt = 1u << 2u, //!< Closing an exported KMT handle is a no-op.

		eD3D12Resource = 1u << 3u,

		eD3D12Heap = 1u << 4u,

		eD3D12Fence = 1u << 5u,

		eDmaBuf = 1u << 6u,

		eMtlSharedEvent = 1u << 7u,

		eMtlSharedTexture = 1u << 8u,
	};

	inline constexpr azo::array AllExternalHandleTypes
	{
		external_handle_type::eOpaqueFd,
		external_handle_type::eOpaqueWin32,
		external_handle_type::eOpaqueWin32Kmt,
		external_handle_type::eD3D12Resource,
		external_handle_type::eD3D12Heap,
		external_handle_type::eD3D12Fence,
		external_handle_type::eDmaBuf,
		external_handle_type::eMtlSharedEvent,
		external_handle_type::eMtlSharedTexture,
	};

	namespace detail_rhi
	{
		[[nodiscard]] consteval std::uint32_t all_external_handle_bits() AZO_NOEXCEPT
		{
			std::uint32_t bits = 0;
			for (const external_handle_type type : AllExternalHandleTypes)
			{
				bits |= std::to_underlying(type);
			}

			return bits;
		}
	} // namespace detail_rhi

	static_assert(detail_rhi::all_external_handle_bits() == (1u << AllExternalHandleTypes.size()) - 1u,
		"AllExternalHandleTypes is missing an external_handle_type, or the values are no longer one contiguous run of bits from the low bit up");

	struct external_handle final
	{
		external_handle_type type = external_handle_type::eOpaqueFd;

		int fd = -1;

		void * handle = nullptr;
	};

	enum class external_object_kind : std::uint8_t
	{
		eBuffer,
		eTexture,
		eTimeline,
		eBinarySemaphore,

		eHeap,
	};

	struct external_handle_support_desc final
	{
		std::uint32_t adapterIndex = 0;

		external_object_kind kind		= external_object_kind::eBuffer;
		external_handle_type handleType = external_handle_type::eOpaqueFd;

		rhi::format format = format::eUndefined;
	};

	struct external_handle_support final
	{
		bool exportable = false;

		bool importable = false;

		flags<external_handle_type> compatibleTypes;
	};

} // namespace azo::rhi

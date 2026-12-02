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
#include "azoth/core/stl/handle.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi
{
	inline constexpr std::uint32_t InvalidHandleIndex = azo::InvalidHandleIndex;

	namespace detail_rhi
	{
		inline constexpr std::uint32_t HandleSlotBits = 24u;
		inline constexpr std::uint32_t HandleSlotMask = (1u << HandleSlotBits) - 1u;

		inline constexpr std::uint32_t MaxSlotCount = HandleSlotMask;

		inline constexpr std::uint32_t MaxDeviceTag = (1u << (32u - HandleSlotBits)) - 1u;

		inline constexpr std::uint32_t FirstSlotChunkSize = 256;

		[[nodiscard]] constexpr std::uint32_t chunk_of_slot(const std::uint32_t index) AZO_NOEXCEPT
		{
			return static_cast<std::uint32_t>(std::bit_width((index / FirstSlotChunkSize) + 1u)) - 1u;
		}

		inline constexpr std::uint32_t MaxSlotChunks = chunk_of_slot(MaxSlotCount - 1u) + 1u;

		[[nodiscard]] constexpr std::uint32_t slot_chunk_base(const std::uint32_t chunk) AZO_NOEXCEPT
		{
			return FirstSlotChunkSize * ((1u << chunk) - 1u);
		}

		[[nodiscard]] constexpr std::uint32_t slot_chunk_size(const std::uint32_t chunk) AZO_NOEXCEPT
		{
			return FirstSlotChunkSize << chunk;
		}

		[[nodiscard]] constexpr std::uint32_t slot_of_index(std::uint32_t indexWord) AZO_NOEXCEPT
		{
			return indexWord & HandleSlotMask;
		}

		[[nodiscard]] constexpr std::uint32_t tag_of_index(std::uint32_t indexWord) AZO_NOEXCEPT
		{
			return indexWord >> HandleSlotBits;
		}

		[[nodiscard]] constexpr std::uint32_t compose_index(std::uint32_t deviceTag, std::uint32_t slot) AZO_NOEXCEPT
		{
			return (deviceTag << HandleSlotBits) | slot;
		}
	} // namespace detail_rhi

	enum class resource_type : std::uint8_t
	{
		eBuffer,
		eTexture,
		eTextureView,
		eSampler,
		eHeap,
		eDescriptorSetLayout,
		eDescriptorSet,
		ePipelineLayout,
		eGraphicsPipeline,
		eComputePipeline,
		eRayTracingPipeline,
		ePipelineCache,
		eAccelerationStructure,
		eQueryPool,
		eTimeline,
		eBinarySemaphore,
	};

	inline constexpr std::size_t ResourceTypeCount = static_cast<std::size_t>(std::to_underlying(resource_type::eBinarySemaphore)) + 1;

	struct raw_handle final
	{
		std::uint32_t index		 = InvalidHandleIndex;
		std::uint32_t generation = 0;

		[[nodiscard]] friend constexpr bool operator==(raw_handle lhs, raw_handle rhs) AZO_NOEXCEPT = default;
	};

	using azo::handle;
} // namespace azo::rhi

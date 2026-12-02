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
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include <cstdint>
#include <limits>
#include <span>

namespace azo::rhi
{

	class command_list;
	struct sparse_bind_desc;

	namespace detail_rhi
	{
		struct facade_builder;
	} // namespace detail_rhi

	struct queue_blocks;

	enum class resource_use : std::uint32_t
	{
		eNone = 0,

		eDiscard = 1u << 0u, //!< Use in the barrier's before state when the old contents can be dropped.

		eIndirectArgs = 1u << 1u,

		eVertexBuffer = 1u << 2u,
		eIndexBuffer  = 1u << 3u,

		eUniformRead = 1u << 4u,

		eSampledRead = 1u << 5u,

		eStorageRead  = 1u << 6u,
		eStorageWrite = 1u << 7u,

		eColorTarget = 1u << 8u,

		eDepthStencilTarget = 1u << 9u,

		eDepthStencilRead = 1u << 10u,

		eCopySrc = 1u << 11u,
		eCopyDst = 1u << 12u,

		eResolveSrc = 1u << 13u,
		eResolveDst = 1u << 14u,

		eHostRead  = 1u << 15u,
		eHostWrite = 1u << 16u,

		eAccelBuildInput = 1u << 17u,

		eAccelRead = 1u << 18u,

		eAccelWrite = 1u << 19u,

		ePresent = 1u << 20u,

		eAccelBuildScratch = 1u << 21u,
	};

	enum class stage : std::uint64_t // NOLINT(performance-enum-size)
	{
		eNone = 0,

		eIndirectFetch = 1ull << 0u,

		eVertexWork = 1ull << 1u,

		eFragmentShading = 1ull << 2u,

		eDepthStencil = 1ull << 3u,

		eColorOutput = 1ull << 4u,

		eCompute = 1ull << 5u,

		eCopy = 1ull << 6u,

		eResolve = 1ull << 7u,

		eHost = 1ull << 8u,

		eRayTracing = 1ull << 9u,

		eAccelBuild = 1ull << 10u,

		eAllGraphics = 1ull << 30u,

		eAllCommands = 1ull << 31u,
	};

	[[nodiscard]] constexpr bool is_one_timestamp_stage(const flags<stage> stage) AZO_NOEXCEPT
	{
		const std::uint64_t bits = stage.bits();

		return (bits & (bits - 1u)) == 0u;
	}

	[[nodiscard]] constexpr bool queue_can_name_stage(const queue_type queue, const flags<stage> stage) AZO_NOEXCEPT
	{
		constexpr flags<rhi::stage> everywhere = flags<rhi::stage>(rhi::stage::eHost) | stage::eAllCommands;
		constexpr flags<rhi::stage> transfer   = everywhere | stage::eCopy | stage::eResolve;
		constexpr flags<rhi::stage> compute	   = transfer | stage::eIndirectFetch | stage::eCompute | stage::eRayTracing | stage::eAccelBuild;

		switch (queue)
		{
		case queue_type::eCompute:	return compute.contains(stage);
		case queue_type::eCopy:		return transfer.contains(stage);
		case queue_type::eGraphics: break;
		}

		return true;
	}

	struct timeline_desc final
	{
		std::uint64_t initialValue = 0;
		const char * debugName	   = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct timeline_point final
	{
		timeline_handle timeline{};
		std::uint64_t value = 0;

		flags<stage> waitStages = stage::eAllCommands;
	};

	struct binary_semaphore_desc final
	{
		const char * debugName = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct external_timeline_import_desc final
	{
		external_handle handle{};
		timeline_desc desc{};
	};

	struct external_binary_semaphore_import_desc final
	{
		external_handle handle{};
		binary_semaphore_desc desc{};
	};

	struct swapchain_sync final
	{
		binary_semaphore_handle acquired{};
		binary_semaphore_handle renderFinished{};
		flags<stage> waitStages = stage::eColorOutput;
	};

	enum class timeline_producer_domain : std::uint8_t
	{
		eHost,

		eGraphicsQueue,
		eComputeQueue,
		eCopyQueue,

		eCoordinator,
	};

	struct timeline_ownership_desc final
	{
		timeline_producer_domain producer = timeline_producer_domain::eHost;
		queue_type queueType			  = queue_type::eGraphics;
	};

	enum class texture_aspect : std::uint8_t
	{
		eColor	 = 1u << 0u,
		eDepth	 = 1u << 1u,
		eStencil = 1u << 2u,

		ePlane0 = 1u << 3u,
		ePlane1 = 1u << 4u,
		ePlane2 = 1u << 5u,
	};

	inline constexpr flags<texture_aspect> AllAspects = flags<texture_aspect>(texture_aspect::eColor) | texture_aspect::eDepth | texture_aspect::eStencil |
														texture_aspect::ePlane0 | texture_aspect::ePlane1 | texture_aspect::ePlane2;

	inline constexpr std::uint32_t NoPlane = ~0u;

	[[nodiscard]] constexpr std::uint32_t plane_index_of(const flags<texture_aspect> aspects) AZO_NOEXCEPT
	{
		if (aspects.contains(texture_aspect::ePlane0))
		{
			return 0;
		}

		if (aspects.contains(texture_aspect::ePlane1))
		{
			return 1;
		}

		if (aspects.contains(texture_aspect::ePlane2))
		{
			return 2;
		}

		return NoPlane;
	}

	struct texture_subresource_range final
	{
		flags<texture_aspect> aspects = texture_aspect::eColor;
		std::uint32_t baseMip		  = 0;
		std::uint32_t mipCount		  = 1;
		std::uint32_t baseLayer		  = 0;
		std::uint32_t layerCount	  = 1;
	};

	struct texture_subresource final
	{
		flags<texture_aspect> aspects = texture_aspect::eColor;
		std::uint32_t mip			  = 0;
		std::uint32_t layer			  = 0;
	};

	struct resource_state final
	{
		flags<resource_use> use = resource_use::eNone;
		flags<stage> stages		= stage::eNone;
	};

	enum class ownership_op : std::uint8_t
	{
		eNone,

		eRelease, //!< Record on the source queue. The counterpart is the destination.
		eAcquire, //!< Record on the destination queue. The counterpart is the source.

		eReleaseToExternal,
		eAcquireFromExternal,
	};

	struct queue_ownership final
	{
		ownership_op op		   = ownership_op::eNone;
		queue_type counterpart = queue_type::eGraphics;
	};

	struct buffer_barrier final
	{
		buffer_handle buffer{};
		resource_state before{};
		resource_state after{};
		queue_ownership ownership{};
		std::uint64_t offset = 0;
		std::uint64_t size	 = (std::numeric_limits<std::uint64_t>::max)();
	};

	struct texture_barrier final
	{
		texture_handle texture{};
		resource_state before{};
		resource_state after{};
		queue_ownership ownership{};
		texture_subresource_range range{};
	};

	struct memory_barrier final
	{
		resource_state before{};
		resource_state after{};
	};

	struct barrier_batch final
	{
		std::span<const memory_barrier> memory;
		std::span<const buffer_barrier> buffers;
		std::span<const texture_barrier> textures;
	};

	struct retire_point final
	{
		timeline_handle timeline{};
		std::uint64_t value = 0;
	};

	struct submit_desc final
	{
		std::span<const command_list *> commandLists;

		std::span<const timeline_point> waits;
		std::span<const timeline_point> signals;

		std::span<const swapchain_sync> swapchains;

		const char * debugName = nullptr;
	};

	class AZO_RHI_API queue final
	{
	public:
		queue() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_blocks != nullptr;
		}

		[[nodiscard]] queue_type get_type() const AZO_NOEXCEPT;

		[[nodiscard]] bool submit(const submit_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] bool submit(const submit_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] bool wait_idle() AZO_NOEXCEPT;
		[[nodiscard]] bool wait_idle(rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool get_completed_value(timeline_handle timeline, std::uint64_t & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_completed_value(timeline_handle timeline, std::uint64_t & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<std::uint64_t> get_completed_value_with_result(timeline_handle timeline) const AZO_NOEXCEPT;

		[[nodiscard]] bool wait(
			timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds = (std::numeric_limits<std::uint64_t>::max)()) AZO_NOEXCEPT;
		[[nodiscard]] bool wait(timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool signal(timeline_handle timeline, std::uint64_t value) AZO_NOEXCEPT;
		[[nodiscard]] bool signal(timeline_handle timeline, std::uint64_t value, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool bind_sparse(const sparse_bind_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] bool bind_sparse(const sparse_bind_desc & desc, rhi::error & error) AZO_NOEXCEPT;

		bool begin_debug_label(const char * name, std::uint32_t color = 0) AZO_NOEXCEPT;
		bool begin_debug_label(const char * name, std::uint32_t color, rhi::error & error) AZO_NOEXCEPT;
		bool end_debug_label() AZO_NOEXCEPT;
		bool end_debug_label(rhi::error & error) AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;

		queue(void * impl, const queue_blocks * blocks) AZO_NOEXCEPT : m_impl(impl), m_blocks(blocks) {}

		void * m_impl				  = nullptr;
		const queue_blocks * m_blocks = nullptr;
	};

} // namespace azo::rhi

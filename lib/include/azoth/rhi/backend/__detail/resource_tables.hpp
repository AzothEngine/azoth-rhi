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
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi::detail_rhi
{

	template <class HandleT>
	struct resource_type_of;

#define AZO_RHI_MAP_RESOURCE_TYPE(handleType, resourceType)                                                                                                    \
	template <>                                                                                                                                                \
	struct resource_type_of<handleType> final                                                                                                                  \
	{                                                                                                                                                          \
		static constexpr resource_type Value = resource_type::resourceType;                                                                                    \
	}

	AZO_RHI_MAP_RESOURCE_TYPE(buffer_handle, eBuffer);
	AZO_RHI_MAP_RESOURCE_TYPE(texture_handle, eTexture);
	AZO_RHI_MAP_RESOURCE_TYPE(texture_view_handle, eTextureView);
	AZO_RHI_MAP_RESOURCE_TYPE(sampler_handle, eSampler);
	AZO_RHI_MAP_RESOURCE_TYPE(heap_handle, eHeap);
	AZO_RHI_MAP_RESOURCE_TYPE(descriptor_set_layout_handle, eDescriptorSetLayout);
	AZO_RHI_MAP_RESOURCE_TYPE(descriptor_set_handle, eDescriptorSet);
	AZO_RHI_MAP_RESOURCE_TYPE(pipeline_layout_handle, ePipelineLayout);
	AZO_RHI_MAP_RESOURCE_TYPE(graphics_pipeline_handle, eGraphicsPipeline);
	AZO_RHI_MAP_RESOURCE_TYPE(compute_pipeline_handle, eComputePipeline);
	AZO_RHI_MAP_RESOURCE_TYPE(ray_tracing_pipeline_handle, eRayTracingPipeline);
	AZO_RHI_MAP_RESOURCE_TYPE(pipeline_cache_handle, ePipelineCache);
	AZO_RHI_MAP_RESOURCE_TYPE(acceleration_structure_handle, eAccelerationStructure);
	AZO_RHI_MAP_RESOURCE_TYPE(query_pool_handle, eQueryPool);
	AZO_RHI_MAP_RESOURCE_TYPE(timeline_handle, eTimeline);
	AZO_RHI_MAP_RESOURCE_TYPE(binary_semaphore_handle, eBinarySemaphore);

#undef AZO_RHI_MAP_RESOURCE_TYPE

	template <class Tag, class Payload>
	class resource_tables final
	{
	public:
		resource_tables() = default;

		resource_tables(const resource_tables &)			 = delete;
		resource_tables & operator=(const resource_tables &) = delete;
		resource_tables(resource_tables &&)					 = delete;
		resource_tables & operator=(resource_tables &&)		 = delete;
		~resource_tables()									 = default;

		void rebind(const std::uint32_t deviceTag) AZO_NOEXCEPT
		{
			for (slot_map<Tag, Payload> & table : m_tables)
			{
				table.rebind(deviceTag);
			}
		}

		[[nodiscard]] slot_map<Tag, Payload> & For(const resource_type type) AZO_NOEXCEPT
		{
			return azo::rhi::detail_rhi::at(m_tables, static_cast<std::size_t>(std::to_underlying(type)));
		}

		[[nodiscard]] const slot_map<Tag, Payload> & For(const resource_type type) const AZO_NOEXCEPT
		{
			return azo::rhi::detail_rhi::at(m_tables, static_cast<std::size_t>(std::to_underlying(type)));
		}

		template <class HandleT>
		[[nodiscard]] HandleT store(Payload payload)
		{
			const azo::handle<Tag> slot = For(resource_type_of<HandleT>::Value).store(std::move(payload));

			return HandleT{
				.index		= slot.index,
				.generation = slot.generation,
			};
		}

		template <class HandleT>
		[[nodiscard]] Payload * resolve(const HandleT handle, const bool validate) AZO_NOEXCEPT
		{
			return For(resource_type_of<HandleT>::Value).resolve(erase<HandleT>(handle), validate);
		}

		[[nodiscard]] Payload * resolve(const resource_type type, const raw_handle handle, const bool validate) AZO_NOEXCEPT
		{
			return For(type).resolve(
				azo::handle<Tag>{
					.index		= handle.index,
					.generation = handle.generation,
				},
				validate);
		}

		[[nodiscard]] bool retire(const resource_type type, const raw_handle handle, const bool validate) AZO_NOEXCEPT
		{
			return For(type).retire(
				azo::handle<Tag>{
					.index		= handle.index,
					.generation = handle.generation,
				},
				validate);
		}

		void reset() AZO_NOEXCEPT
		{
			for (slot_map<Tag, Payload> & table : m_tables)
			{
				table.reset();
			}
		}

		[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT
		{
			std::size_t live = 0;
			for (const slot_map<Tag, Payload> & table : m_tables)
			{
				live += table.live_count();
			}

			return live;
		}

	private:
		template <class HandleT>
		[[nodiscard]] static azo::handle<Tag> erase(const HandleT handle) AZO_NOEXCEPT
		{
			return azo::handle<Tag>{
				.index		= handle.index,
				.generation = handle.generation,
			};
		}

		azo::array<slot_map<Tag, Payload>, ResourceTypeCount> m_tables;
	};

} // namespace azo::rhi::detail_rhi

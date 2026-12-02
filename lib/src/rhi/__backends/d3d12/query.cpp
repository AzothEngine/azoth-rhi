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

#ifdef _WIN32

	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	bool d3d12_cmd_reset_query_pool(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.resetQueryPool");
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resetQueryPool with an invalid handle");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (firstQuery > slot->queryCount || queryCount > slot->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resetQueryPool runs past the end of the pool");
		}

		return succeed(error);
	}

	// Copy command lists can write timestamps only to a copy-queue timestamp heap.
	// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_query_heap_type#constants
	[[nodiscard]] ID3D12QueryHeap * timestamp_heap_for(const d3d12_command_list * list, const query_pool_slot * slot) AZO_NOEXCEPT
	{
		return list->type == D3D12_COMMAND_LIST_TYPE_COPY ? slot->copyHeap.Get() : slot->heap.Get();
	}

	bool d3d12_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.setPassTimestamps");

		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		return set_pass_timestamps_by_writes(list->passScope,
			writes,
			sampled,
			[impl, error](const query_pool_handle pool, const std::uint32_t query) AZO_NOEXCEPT
			{
				return d3d12_cmd_write_timestamp(impl, pool, query, stage::eAllCommands, error);
			});
	}

	bool d3d12_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, [[maybe_unused]] flags<stage> stage, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "writeTimestamp with an invalid query pool");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "writeTimestamp names a query past the end of the pool");
		}

		ID3D12QueryHeap * heap = timestamp_heap_for(list, slot);
		if (heap == nullptr)
		{
			return fail(error, error_code::eUnsupportedFeature, "this adapter does not support timestamp queries on a copy queue");
		}

		list->list->EndQuery(heap, D3D12_QUERY_TYPE_TIMESTAMP, query);

		return succeed(error);
	}

	bool d3d12_cmd_begin_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "beginQuery with an invalid query pool");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "beginQuery names a query past the end of the pool");
		}

		list->list->BeginQuery(slot->heap.Get(), map_query_type(slot->type), query);

		return succeed(error);
	}

	bool d3d12_cmd_end_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "endQuery with an invalid query pool");
		}

		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

		if (query >= slot->queryCount)
		{
			return fail(error, error_code::eInvalidArgument, "endQuery names a query past the end of the pool");
		}

		list->list->EndQuery(slot->heap.Get(), map_query_type(slot->type), query);

		return succeed(error);
	}

	bool d3d12_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.resolveQueryData");
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		query_pool_slot * slot = resolve_query_pool(list->owner, pool);
		buffer_slot * dstSlot  = resolve_buffer(list->owner, dst);
		if (slot == nullptr || dstSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "resolveQueryData with an invalid handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (firstQuery > slot->queryCount || queryCount > slot->queryCount - firstQuery)
		{
			return fail(error, error_code::eInvalidArgument, "resolveQueryData runs past the end of the pool");
		}

		ID3D12QueryHeap * heap = slot->type == query_type::eTimestamp ? timestamp_heap_for(list, slot) : slot->heap.Get();
		if (heap == nullptr)
		{
			return fail(error, error_code::eUnsupportedFeature, "this adapter does not support timestamp queries on a copy queue");
		}

		list->list->ResolveQueryData(heap, map_query_type(slot->type), firstQuery, queryCount, dstSlot->resource.Get(), dstOffset);

		return succeed(error);
	}

	#if defined(AZOTH_RHI_ENABLE_PIX)
	[[nodiscard]] UINT pix_color(std::uint32_t rgba) AZO_NOEXCEPT
	{
		return PIX_COLOR(static_cast<BYTE>((rgba >> 24) & 0xFFu), static_cast<BYTE>((rgba >> 16) & 0xFFu), static_cast<BYTE>((rgba >> 8) & 0xFFu));
	}
	#endif

	bool d3d12_cmd_begin_debug_label(void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

	#if defined(AZOTH_RHI_ENABLE_PIX)
		if (list->owner->debugLabels)
		{
			PIXBeginEvent(list->list.Get(), pix_color(color), "%s", name != nullptr ? name : "");
		}
	#endif

		return succeed(error);
	}

	bool d3d12_cmd_end_debug_label(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		auto * list = static_cast<d3d12_command_list *>(impl);
		if (!list_takes(list, record_scope::eAnywhere, error))
		{
			return false;
		}

	#if defined(AZOTH_RHI_ENABLE_PIX)
		if (list->owner->debugLabels)
		{
			PIXEndEvent(list->list.Get());
		}
	#endif

		return succeed(error);
	}

	bool d3d12_queue_begin_debug_label(
		[[maybe_unused]] void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT
	{
	#if defined(AZOTH_RHI_ENABLE_PIX)
		auto * queue = static_cast<d3d12_queue *>(impl);
		if (queue->owner->debugLabels)
		{
			PIXBeginEvent(queue->queue.Get(), pix_color(color), "%s", name != nullptr ? name : "");
		}
	#endif

		return succeed(error);
	}

	bool d3d12_queue_end_debug_label([[maybe_unused]] void * impl, rhi::error * error) AZO_NOEXCEPT
	{
	#if defined(AZOTH_RHI_ENABLE_PIX)
		auto * queue = static_cast<d3d12_queue *>(impl);
		if (queue->owner->debugLabels)
		{
			PIXEndEvent(queue->queue.Get());
		}
	#endif

		return succeed(error);
	}

	bool d3d12_cmd_begin_native_mutation(void * impl, graphics_api_id api, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != d3d12_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native mutation requested for a different graphics API");
		}

		if (!list_takes(static_cast<d3d12_command_list *>(impl), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

	bool d3d12_cmd_end_native_mutation(void * impl, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!list_takes(static_cast<d3d12_command_list *>(impl), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

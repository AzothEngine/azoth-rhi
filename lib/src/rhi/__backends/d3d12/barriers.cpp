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

	#include "azoth/base/pp/discard.hpp"
	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/small_vector.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <new>

namespace azo::rhi::d3d12
{
	constexpr UINT AllSubresources = 0xffffffffu;

	[[nodiscard]] texture_view_slot * resolve_texture_view(d3d12_device * device, texture_view_handle handle) AZO_NOEXCEPT
	{
		return device->textureViewSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] query_pool_slot * resolve_query_pool(d3d12_device * device, query_pool_handle handle) AZO_NOEXCEPT
	{
		return device->queryPoolSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] D3D12_QUERY_TYPE map_query_type(query_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case query_type::eOcclusion:		  return D3D12_QUERY_TYPE_OCCLUSION;
		case query_type::ePipelineStatistics: return D3D12_QUERY_TYPE_PIPELINE_STATISTICS;
		case query_type::eTimestamp:		  return D3D12_QUERY_TYPE_TIMESTAMP;
		}

		return D3D12_QUERY_TYPE_TIMESTAMP;
	}

	[[nodiscard]] D3D12_QUERY_HEAP_TYPE map_query_heap_type(query_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case query_type::eOcclusion:		  return D3D12_QUERY_HEAP_TYPE_OCCLUSION;
		case query_type::ePipelineStatistics: return D3D12_QUERY_HEAP_TYPE_PIPELINE_STATISTICS;
		case query_type::eTimestamp:		  return D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
		}

		return D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	}

	[[nodiscard]] UINT subresource_index(const texture_subresource & sub, std::uint32_t mipLevels) AZO_NOEXCEPT
	{
		return sub.mip + sub.layer * mipLevels;
	}

	[[nodiscard]] ID3D12CommandSignature * get_command_signature(
		d3d12_command_list * list, D3D12_INDIRECT_ARGUMENT_TYPE type, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getCommandSignature");
		d3d12_command_pool * pool = list->pool;
		if (pool == nullptr)
		{
			fail(error, error_code::eInvalidState, "an indirect command signature needs the command list's pool, which is gone");
			return nullptr;
		}

		for (const command_signature_entry & entry : pool->commandSignatures)
		{
			if (entry.type == type && entry.stride == stride)
			{
				return entry.signature.Get();
			}
		}

		D3D12_INDIRECT_ARGUMENT_DESC arg{};
		arg.Type = type;

		D3D12_COMMAND_SIGNATURE_DESC desc{};
		desc.ByteStride		  = stride;
		desc.NumArgumentDescs = 1;
		desc.pArgumentDescs	  = &arg;

		ComPtr<ID3D12CommandSignature> signature;
		const HRESULT hr = pool->owner->device->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(signature.GetAddressOf()));
		if (FAILED(hr))
		{
			fail_native(error, hr, "ID3D12Device::CreateCommandSignature failed");
			return nullptr;
		}

		if (!detail_rhi::try_push_back(pool->commandSignatures,
				command_signature_entry{
					.type	   = type,
					.stride	   = stride,
					.signature = signature,
				}))
		{
			fail(error, error_code::eOutOfHostMemory, "the command pool could not store another indirect command signature");
			return nullptr;
		}

		return signature.Get();
	}

	query_pool_handle d3d12_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createQueryPool");

		auto * device = static_cast<d3d12_device *>(impl);

		if (desc.queryCount == 0)
		{
			return fail_value<query_pool_handle>(error, error_code::eInvalidArgument, "query pool creation asked for no queries");
		}

		D3D12_QUERY_HEAP_DESC heapDesc{};
		heapDesc.Type  = map_query_heap_type(desc.type);
		heapDesc.Count = desc.queryCount;
		ComPtr<ID3D12QueryHeap> heap;
		const HRESULT hr = device->device->CreateQueryHeap(&heapDesc, IID_PPV_ARGS(heap.GetAddressOf()));
		if (FAILED(hr))
		{
			return fail_value_native<query_pool_handle>(error, hr, "ID3D12Device::CreateQueryHeap failed");
		}

		ComPtr<ID3D12QueryHeap> copyHeap;
		if (desc.type == query_type::eTimestamp && device->copyQueueTimestamps)
		{
			D3D12_QUERY_HEAP_DESC copyDesc{};
			copyDesc.Type		 = D3D12_QUERY_HEAP_TYPE_COPY_QUEUE_TIMESTAMP;
			copyDesc.Count		 = desc.queryCount;
			const HRESULT copyHr = device->device->CreateQueryHeap(&copyDesc, IID_PPV_ARGS(copyHeap.GetAddressOf()));
			if (FAILED(copyHr))
			{
				return fail_value_native<query_pool_handle>(error, copyHr, "ID3D12Device::CreateQueryHeap failed for the copy queue timestamp heap");
			}
		}

		return return_value(device->queryPoolSlots.store(query_pool_slot{
								.heap		= std::move(heap),
								.copyHeap	= std::move(copyHeap),
								.type		= desc.type,
								.queryCount = desc.queryCount,
							}),
			error);
	}

	bool d3d12_destroy_query_pool(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyQueryPool");
		const query_pool_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		query_pool_slot * slot = device->queryPoolSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid query pool handle");
		}

		slot->heap.Reset();
		slot->copyHeap.Reset();
		AZO_DISCARD(device->queryPoolSlots.retire(slotHandle, true));

		return succeed(error);
	}

	bool d3d12_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.barriers");
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		const queue_type queue = list->queueType;

		azo::small_vector<D3D12_GLOBAL_BARRIER, 4> globals;
		azo::small_vector<D3D12_BUFFER_BARRIER, 8> buffers;
		azo::small_vector<D3D12_TEXTURE_BARRIER, 8> textures;
		globals.reserve(barriers.memory.size());
		buffers.reserve(barriers.buffers.size());
		textures.reserve(barriers.textures.size());

		for (const auto & m : barriers.memory)
		{
			globals.push_back(D3D12_GLOBAL_BARRIER{
				.SyncBefore	  = map_barrier_sync(m.before.stages, m.before.use, queue),
				.SyncAfter	  = map_barrier_sync(m.after.stages, m.after.use, queue),
				.AccessBefore = map_barrier_access(m.before.use, queue),
				.AccessAfter  = map_barrier_access(m.after.use, queue),
			});
		}

		for (const buffer_barrier & b : barriers.buffers)
		{
			buffer_slot * slot = resolve_buffer(device, b.buffer);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "buffer barrier with an invalid buffer handle");
			}

			const detail_rhi::work_verdict verdict = detail_rhi::judge_buffer_range(b.offset, b.size, slot->size);
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BufferRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const D3D12_BARRIER_ACCESS accessBefore = clamp_access_to_heap(map_barrier_access(b.before.use, queue), slot->heapType);
			const D3D12_BARRIER_ACCESS accessAfter	= clamp_access_to_heap(map_barrier_access(b.after.use, queue), slot->heapType);

			if (slot->desc.usage.contains(buffer_usage::eAccelerationStructureStorage) &&
				(!access_legal_on_acceleration_structure(accessBefore) || !access_legal_on_acceleration_structure(accessAfter)))
			{
				return fail(error, error_code::eInvalidArgument, "a barrier on an acceleration structure buffer named a use it can never be in");
			}

			buffers.push_back(D3D12_BUFFER_BARRIER{
				.SyncBefore	  = map_barrier_sync(b.before.stages, b.before.use, queue),
				.SyncAfter	  = map_barrier_sync(b.after.stages, b.after.use, queue),
				.AccessBefore = accessBefore,
				.AccessAfter  = accessAfter,
				.pResource	  = slot->resource.Get(),
				.Offset		  = 0,
				.Size		  = std::numeric_limits<UINT64>::max(),
			});
		}

		for (const texture_barrier & t : barriers.textures)
		{
			texture_slot * slot = resolve_texture(device, t.texture);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "texture barrier with an invalid texture handle");
			}

			const detail_rhi::work_verdict verdict = detail_rhi::judge_subresource_range(t.range, slot->mipLevels, slot->arrayLayers);
			if (verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::SubresourceRangeRule);
			}

			if (verdict == detail_rhi::work_verdict::eNothingToDo)
			{
				continue;
			}

			const detail_rhi::resolved_subresource_range range = detail_rhi::resolve_subresource_range(t.range, slot->mipLevels, slot->arrayLayers);

			const bool whole = detail_rhi::covers_whole_texture(range, slot->mipLevels, slot->arrayLayers);

			D3D12_BARRIER_SUBRESOURCE_RANGE subresources{ .IndexOrFirstMipLevel = AllSubresources };
			if (!whole)
			{
				subresources = D3D12_BARRIER_SUBRESOURCE_RANGE{
					.IndexOrFirstMipLevel = range.baseMip,
					.NumMipLevels		  = range.mipCount,
					.FirstArraySlice	  = range.baseLayer,
					.NumArraySlices		  = range.layerCount,
					.FirstPlane			  = 0,
					.NumPlanes			  = 1,
				};
			}

			// A shared texture crosses in the common layout no matter what the caller names.
			const bool crossesIn  = t.ownership.op == ownership_op::eAcquireFromExternal;
			const bool crossesOut = t.ownership.op == ownership_op::eReleaseToExternal;

			const D3D12_BARRIER_LAYOUT before = crossesIn ? D3D12_BARRIER_LAYOUT_COMMON : map_barrier_layout(t.before.use, queue);
			const D3D12_BARRIER_LAYOUT after  = crossesOut ? D3D12_BARRIER_LAYOUT_COMMON : map_barrier_layout(t.after.use, queue);
			textures.push_back(D3D12_TEXTURE_BARRIER{
				.SyncBefore	  = map_barrier_sync(t.before.stages, t.before.use, queue),
				.SyncAfter	  = map_barrier_sync(t.after.stages, t.after.use, queue),
				.AccessBefore = crossesIn ? D3D12_BARRIER_ACCESS_COMMON : map_barrier_access(t.before.use, queue),
				.AccessAfter  = crossesOut ? D3D12_BARRIER_ACCESS_COMMON : map_barrier_access(t.after.use, queue),
				.LayoutBefore = before,
				.LayoutAfter  = after,
				.pResource	  = slot->resource.Get(),
				.Subresources = subresources,
				.Flags		  = texture_barrier_flags(before),
			});
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		azo::array<D3D12_BARRIER_GROUP, 3> groups{};
		UINT32 groupCount = 0;
		if (!globals.empty())
		{
			groups[groupCount].Type			   = D3D12_BARRIER_TYPE_GLOBAL;
			groups[groupCount].NumBarriers	   = static_cast<UINT32>(globals.size());
			groups[groupCount].pGlobalBarriers = globals.data();
			++groupCount;
		}

		if (!buffers.empty())
		{
			groups[groupCount].Type			   = D3D12_BARRIER_TYPE_BUFFER;
			groups[groupCount].NumBarriers	   = static_cast<UINT32>(buffers.size());
			groups[groupCount].pBufferBarriers = buffers.data();
			++groupCount;
		}

		if (!textures.empty())
		{
			groups[groupCount].Type				= D3D12_BARRIER_TYPE_TEXTURE;
			groups[groupCount].NumBarriers		= static_cast<UINT32>(textures.size());
			groups[groupCount].pTextureBarriers = textures.data();
			++groupCount;
		}

		if (groupCount != 0)
		{
			list->list7->Barrier(groupCount, groups.data());
		}

		return succeed(error);
	}

	bool d3d12_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.aliasBarriers");
		auto * list			   = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device  = list->owner;
		const queue_type queue = list->queueType;

		azo::small_vector<D3D12_TEXTURE_BARRIER, 8> textures;
		textures.reserve(barriers.size());

		const auto liveBuffer = [device](const buffer_handle handle)
		{
			return !handle.is_valid() || resolve_buffer(device, handle) != nullptr;
		};

		const auto liveTexture = [device](const texture_handle handle)
		{
			return !handle.is_valid() || resolve_texture(device, handle) != nullptr;
		};

		for (const alias_barrier & alias : barriers)
		{
			if (!liveBuffer(alias.beforeBuffer) || !liveBuffer(alias.afterBuffer))
			{
				return fail(error, error_code::eInvalidHandle, "alias barrier with an invalid buffer handle");
			}

			if (!liveTexture(alias.beforeTexture) || !liveTexture(alias.afterTexture))
			{
				return fail(error, error_code::eInvalidHandle, "alias barrier with an invalid texture handle");
			}

			if (!alias.afterTexture.is_valid())
			{
				continue;
			}

			texture_slot * slot = resolve_texture(device, alias.afterTexture);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "alias barrier with an invalid texture handle");
			}

			const D3D12_BARRIER_LAYOUT before = map_barrier_layout(resource_use::eDiscard, queue);
			textures.push_back(D3D12_TEXTURE_BARRIER{
				.SyncBefore	  = D3D12_BARRIER_SYNC_ALL,
				.SyncAfter	  = D3D12_BARRIER_SYNC_ALL,
				.AccessBefore = D3D12_BARRIER_ACCESS_NO_ACCESS,
				.AccessAfter  = D3D12_BARRIER_ACCESS_COMMON,
				.LayoutBefore = before,
				.LayoutAfter  = map_barrier_layout(resource_use::eNone, queue),
				.pResource	  = slot->resource.Get(),
				.Subresources = D3D12_BARRIER_SUBRESOURCE_RANGE{ .IndexOrFirstMipLevel = AllSubresources },
				.Flags		  = texture_barrier_flags(before),
			});
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (barriers.empty())
		{
			return succeed(error);
		}

		const D3D12_GLOBAL_BARRIER global
		{
			.SyncBefore	  = D3D12_BARRIER_SYNC_ALL,
			.SyncAfter	  = D3D12_BARRIER_SYNC_ALL,
			.AccessBefore = D3D12_BARRIER_ACCESS_COMMON,
			.AccessAfter  = D3D12_BARRIER_ACCESS_COMMON,
		};

		azo::array<D3D12_BARRIER_GROUP, 2> groups{};
		UINT32 groupCount				   = 0;
		groups[groupCount].Type			   = D3D12_BARRIER_TYPE_GLOBAL;
		groups[groupCount].NumBarriers	   = 1;
		groups[groupCount].pGlobalBarriers = &global;
		++groupCount;
		if (!textures.empty())
		{
			groups[groupCount].Type				= D3D12_BARRIER_TYPE_TEXTURE;
			groups[groupCount].NumBarriers		= static_cast<UINT32>(textures.size());
			groups[groupCount].pTextureBarriers = textures.data();
			++groupCount;
		}

		list->list7->Barrier(groupCount, groups.data());

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif

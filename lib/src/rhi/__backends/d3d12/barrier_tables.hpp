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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/core/stl/array.hpp"

#ifndef NOMINMAX
	#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
	#define WIN32_LEAN_AND_MEAN
#endif

#include <d3d12.h>


namespace azo::rhi::d3d12
{

	[[nodiscard]] constexpr D3D12_BARRIER_SYNC clamp_sync_to_queue(const D3D12_BARRIER_SYNC sync, const queue_type queue) AZO_NOEXCEPT
	{
		D3D12_BARRIER_SYNC clamped = sync;
		switch (queue)
		{
		case queue_type::eGraphics: return sync;
		case queue_type::eCompute:
			clamped = clamped &
					  (D3D12_BARRIER_SYNC_ALL | D3D12_BARRIER_SYNC_COMPUTE_SHADING | D3D12_BARRIER_SYNC_RAYTRACING | D3D12_BARRIER_SYNC_COPY |
						  D3D12_BARRIER_SYNC_EXECUTE_INDIRECT | D3D12_BARRIER_SYNC_ALL_SHADING | D3D12_BARRIER_SYNC_NON_PIXEL_SHADING |
						  D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW | D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE |
						  D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO);
			break;
		case queue_type::eCopy: clamped = clamped & (D3D12_BARRIER_SYNC_ALL | D3D12_BARRIER_SYNC_COPY); break;
		}

		return clamped == D3D12_BARRIER_SYNC_NONE ? D3D12_BARRIER_SYNC_ALL : clamped;
	}

	[[nodiscard]] constexpr D3D12_BARRIER_ACCESS clamp_access_to_queue(const D3D12_BARRIER_ACCESS access, const queue_type queue) AZO_NOEXCEPT
	{
		switch (queue)
		{
		case queue_type::eGraphics: return access;
		case queue_type::eCompute:
			return access & (D3D12_BARRIER_ACCESS_CONSTANT_BUFFER | D3D12_BARRIER_ACCESS_UNORDERED_ACCESS | D3D12_BARRIER_ACCESS_SHADER_RESOURCE |
								D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT | D3D12_BARRIER_ACCESS_COPY_DEST | D3D12_BARRIER_ACCESS_COPY_SOURCE |
								D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ | D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE);
		case queue_type::eCopy: return access & (D3D12_BARRIER_ACCESS_COPY_DEST | D3D12_BARRIER_ACCESS_COPY_SOURCE);
		}

		return access;
	}

	[[nodiscard]] constexpr D3D12_BARRIER_ACCESS clamp_access_to_heap(const D3D12_BARRIER_ACCESS access, const D3D12_HEAP_TYPE heap) AZO_NOEXCEPT
	{
		if (access == D3D12_BARRIER_ACCESS_NO_ACCESS)
		{
			return access;
		}

		switch (heap)
		{
		case D3D12_HEAP_TYPE_UPLOAD:
			return access & (D3D12_BARRIER_ACCESS_VERTEX_BUFFER | D3D12_BARRIER_ACCESS_CONSTANT_BUFFER | D3D12_BARRIER_ACCESS_INDEX_BUFFER |
								D3D12_BARRIER_ACCESS_SHADER_RESOURCE | D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT | D3D12_BARRIER_ACCESS_COPY_SOURCE);
		case D3D12_HEAP_TYPE_READBACK: return access & D3D12_BARRIER_ACCESS_COPY_DEST;
		default:					   return access;
		}
	}

	[[nodiscard]] constexpr bool access_legal_on_acceleration_structure(const D3D12_BARRIER_ACCESS access) AZO_NOEXCEPT
	{
		constexpr D3D12_BARRIER_ACCESS allowed =
			D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ | D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE;

		return access == D3D12_BARRIER_ACCESS_NO_ACCESS || (access & allowed) == access;
	}

	[[nodiscard]] constexpr D3D12_BARRIER_LAYOUT clamp_layout_to_queue(const D3D12_BARRIER_LAYOUT layout, const queue_type queue) AZO_NOEXCEPT
	{
		if (queue != queue_type::eCompute)
		{
			return layout;
		}

		switch (layout)
		{
		case D3D12_BARRIER_LAYOUT_UNDEFINED:
		case D3D12_BARRIER_LAYOUT_COMMON:
		case D3D12_BARRIER_LAYOUT_GENERIC_READ:
		case D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS:
		case D3D12_BARRIER_LAYOUT_SHADER_RESOURCE:
		case D3D12_BARRIER_LAYOUT_COPY_SOURCE:
		case D3D12_BARRIER_LAYOUT_COPY_DEST:		return layout;
		default:									return D3D12_BARRIER_LAYOUT_COMMON;
		}
	}

	[[nodiscard]] constexpr D3D12_BARRIER_SYNC derive_barrier_sync(const flags<resource_use> use) AZO_NOEXCEPT
	{
		D3D12_BARRIER_SYNC sync = D3D12_BARRIER_SYNC_NONE;

		if (use.contains(resource_use::eIndirectArgs))
		{
			sync = sync | D3D12_BARRIER_SYNC_EXECUTE_INDIRECT;
		}

		if (use.contains(resource_use::eVertexBuffer))
		{
			sync = sync | D3D12_BARRIER_SYNC_VERTEX_SHADING;
		}

		if (use.contains(resource_use::eIndexBuffer))
		{
			sync = sync | D3D12_BARRIER_SYNC_INDEX_INPUT;
		}

		if (use.contains(resource_use::eUniformRead) || use.contains(resource_use::eSampledRead) || use.contains(resource_use::eStorageRead) ||
			use.contains(resource_use::eStorageWrite))
		{
			sync = sync | D3D12_BARRIER_SYNC_ALL_SHADING;
		}

		if (use.contains(resource_use::eStorageRead) || use.contains(resource_use::eStorageWrite))
		{
			sync = sync | D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW;
		}

		if (use.contains(resource_use::eColorTarget))
		{
			sync = sync | D3D12_BARRIER_SYNC_RENDER_TARGET;
		}

		if (use.contains(resource_use::eDepthStencilTarget) || use.contains(resource_use::eDepthStencilRead))
		{
			sync = sync | D3D12_BARRIER_SYNC_DEPTH_STENCIL;
		}

		if (use.contains(resource_use::eCopySrc) || use.contains(resource_use::eCopyDst))
		{
			sync = sync | D3D12_BARRIER_SYNC_COPY;
		}

		if (use.contains(resource_use::eResolveSrc) || use.contains(resource_use::eResolveDst))
		{
			sync = sync | D3D12_BARRIER_SYNC_RESOLVE;
		}

		if (use.contains(resource_use::eAccelBuildInput))
		{
			sync = sync | D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE;
		}

		if (use.contains(resource_use::eAccelWrite))
		{
			sync = sync | D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE |
				   D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO;
		}

		if (use.contains(resource_use::eAccelRead))
		{
			sync = sync | D3D12_BARRIER_SYNC_RAYTRACING | D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE;
		}

		if (use.contains(resource_use::eAccelBuildScratch))
		{
			sync = sync | D3D12_BARRIER_SYNC_ALL;
		}

		return sync == D3D12_BARRIER_SYNC_NONE ? D3D12_BARRIER_SYNC_ALL : sync;
	}

	[[nodiscard]] constexpr D3D12_BARRIER_SYNC sync_reachable_from(const D3D12_BARRIER_SYNC sync, const D3D12_BARRIER_ACCESS access) AZO_NOEXCEPT
	{
		if (access == D3D12_BARRIER_ACCESS_COMMON || access == D3D12_BARRIER_ACCESS_NO_ACCESS)
		{
			return sync;
		}

		struct reach final
		{
			D3D12_BARRIER_SYNC scope;
			D3D12_BARRIER_ACCESS reaching;
		};

		constexpr azo::array restricted
		{
			reach{ D3D12_BARRIER_SYNC_INDEX_INPUT, D3D12_BARRIER_ACCESS_INDEX_BUFFER },
			reach{ D3D12_BARRIER_SYNC_RENDER_TARGET, D3D12_BARRIER_ACCESS_RENDER_TARGET },
			reach{ D3D12_BARRIER_SYNC_DEPTH_STENCIL, D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE | D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ },
			reach{ D3D12_BARRIER_SYNC_COPY, D3D12_BARRIER_ACCESS_COPY_SOURCE | D3D12_BARRIER_ACCESS_COPY_DEST },
			reach{ D3D12_BARRIER_SYNC_RESOLVE, D3D12_BARRIER_ACCESS_RESOLVE_SOURCE | D3D12_BARRIER_ACCESS_RESOLVE_DEST },
			reach{ D3D12_BARRIER_SYNC_EXECUTE_INDIRECT, D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT },
			reach{ D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW, D3D12_BARRIER_ACCESS_UNORDERED_ACCESS },
		};

		D3D12_BARRIER_SYNC reachable = sync;
		for (const reach & entry : restricted)
		{
			if ((reachable & entry.scope) != D3D12_BARRIER_SYNC_NONE && (access & entry.reaching) == D3D12_BARRIER_ACCESS_COMMON)
			{
				reachable = reachable & ~entry.scope;
			}
		}

		return reachable == D3D12_BARRIER_SYNC_NONE ? D3D12_BARRIER_SYNC_ALL : reachable;
	}

	[[nodiscard]] constexpr D3D12_BARRIER_ACCESS map_barrier_access(flags<resource_use> use, queue_type queue) AZO_NOEXCEPT;

	[[nodiscard]] constexpr D3D12_BARRIER_SYNC map_barrier_sync(const flags<stage> stages, const flags<resource_use> use, const queue_type queue) AZO_NOEXCEPT
	{
		if (stages.empty())
		{
			return clamp_sync_to_queue(sync_reachable_from(derive_barrier_sync(use), map_barrier_access(use, queue)), queue);
		}

		D3D12_BARRIER_SYNC sync = D3D12_BARRIER_SYNC_NONE;

		if (stages.contains(stage::eIndirectFetch))
		{
			sync = sync | D3D12_BARRIER_SYNC_EXECUTE_INDIRECT;
		}

		if (stages.contains(stage::eVertexWork))
		{
			sync = sync | D3D12_BARRIER_SYNC_VERTEX_SHADING | D3D12_BARRIER_SYNC_INDEX_INPUT;
		}

		if (stages.contains(stage::eFragmentShading))
		{
			sync = sync | D3D12_BARRIER_SYNC_PIXEL_SHADING;
		}

		if (stages.contains(stage::eDepthStencil))
		{
			sync = sync | D3D12_BARRIER_SYNC_DEPTH_STENCIL;
		}

		if (stages.contains(stage::eColorOutput))
		{
			sync = sync | D3D12_BARRIER_SYNC_RENDER_TARGET;
		}

		if (stages.contains(stage::eCompute))
		{
			sync = sync | D3D12_BARRIER_SYNC_COMPUTE_SHADING;
		}

		if (stages.contains(stage::eCopy))
		{
			sync = sync | D3D12_BARRIER_SYNC_COPY;
		}

		// UAV clears have a separate synchronization scope from shader accesses.
		// https://microsoft.github.io/DirectX-Specs/d3d/D3D12EnhancedBarriers.html#d3d12_barrier_sync_clear_unordered_access_view
		if (use.contains(resource_use::eStorageRead) || use.contains(resource_use::eStorageWrite))
		{
			sync = sync | D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW;
		}

		if (stages.contains(stage::eResolve))
		{
			sync = sync | D3D12_BARRIER_SYNC_RESOLVE;
		}

		if (stages.contains(stage::eRayTracing))
		{
			sync = sync | D3D12_BARRIER_SYNC_RAYTRACING;
		}

		if (stages.contains(stage::eAccelBuild))
		{
			sync = sync | D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE |
				   D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO;
		}

		if (stages.contains(stage::eAllGraphics))
		{
			sync = sync | D3D12_BARRIER_SYNC_DRAW;
		}

		if (stages.contains(stage::eAllCommands))
		{
			sync = sync | D3D12_BARRIER_SYNC_ALL;
		}

		if (use.contains(resource_use::eAccelBuildScratch))
		{
			sync = sync | D3D12_BARRIER_SYNC_ALL;
		}

		return clamp_sync_to_queue(
			sync_reachable_from(sync == D3D12_BARRIER_SYNC_NONE ? derive_barrier_sync(use) : sync, map_barrier_access(use, queue)), queue);
	}

	[[nodiscard]] constexpr D3D12_BARRIER_ACCESS map_barrier_access(const flags<resource_use> use, const queue_type queue) AZO_NOEXCEPT
	{
		if (use.contains(resource_use::eDiscard))
		{
			return D3D12_BARRIER_ACCESS_NO_ACCESS;
		}

		D3D12_BARRIER_ACCESS access = D3D12_BARRIER_ACCESS_COMMON;

		if (use.contains(resource_use::eIndirectArgs))
		{
			access = access | D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT;
		}

		if (use.contains(resource_use::eVertexBuffer))
		{
			access = access | D3D12_BARRIER_ACCESS_VERTEX_BUFFER;
		}

		if (use.contains(resource_use::eIndexBuffer))
		{
			access = access | D3D12_BARRIER_ACCESS_INDEX_BUFFER;
		}

		if (use.contains(resource_use::eUniformRead))
		{
			access = access | D3D12_BARRIER_ACCESS_CONSTANT_BUFFER;
		}

		if (use.contains(resource_use::eSampledRead))
		{
			access = access | D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
		}

		if (use.contains(resource_use::eStorageRead) || use.contains(resource_use::eStorageWrite))
		{
			access = access | D3D12_BARRIER_ACCESS_UNORDERED_ACCESS;
		}

		if (use.contains(resource_use::eColorTarget))
		{
			access = access | D3D12_BARRIER_ACCESS_RENDER_TARGET;
		}

		if (use.contains(resource_use::eDepthStencilTarget))
		{
			access = access | D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE;
		}

		if (use.contains(resource_use::eDepthStencilRead))
		{
			access = access | D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ;
		}

		if (use.contains(resource_use::eCopySrc))
		{
			access = access | D3D12_BARRIER_ACCESS_COPY_SOURCE;
		}

		if (use.contains(resource_use::eCopyDst))
		{
			access = access | D3D12_BARRIER_ACCESS_COPY_DEST;
		}

		if (use.contains(resource_use::eResolveSrc))
		{
			access = access | D3D12_BARRIER_ACCESS_RESOLVE_SOURCE;
		}

		if (use.contains(resource_use::eResolveDst))
		{
			access = access | D3D12_BARRIER_ACCESS_RESOLVE_DEST;
		}

		if (use.contains(resource_use::eAccelBuildInput))
		{
			access = access | D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
		}

		if (use.contains(resource_use::eAccelRead))
		{
			access = access | D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ;
		}

		if (use.contains(resource_use::eAccelWrite))
		{
			access = access | D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE;
		}

		if (use.contains(resource_use::eAccelBuildScratch))
		{
			access = access | D3D12_BARRIER_ACCESS_UNORDERED_ACCESS;
		}

		return clamp_access_to_queue(access, queue);
	}

	[[nodiscard]] constexpr D3D12_BARRIER_LAYOUT map_barrier_layout(const flags<resource_use> use, const queue_type queue) AZO_NOEXCEPT
	{
		if (queue == queue_type::eCopy)
		{
			return D3D12_BARRIER_LAYOUT_COMMON;
		}

		if (use.contains(resource_use::eDiscard))
		{
			return D3D12_BARRIER_LAYOUT_UNDEFINED;
		}

		if (use.contains(resource_use::ePresent))
		{
			return D3D12_BARRIER_LAYOUT_PRESENT;
		}

		if (use.contains(resource_use::eStorageRead) || use.contains(resource_use::eStorageWrite))
		{
			return D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS;
		}

		if (use.contains(resource_use::eDepthStencilRead) && use.contains(resource_use::eSampledRead))
		{
			return clamp_layout_to_queue(D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_READ, queue);
		}

		D3D12_BARRIER_LAYOUT chosen = D3D12_BARRIER_LAYOUT_COMMON;
		int distinct				= 0;
		bool write					= false;

		if (use.contains(resource_use::eColorTarget))
		{
			chosen = D3D12_BARRIER_LAYOUT_RENDER_TARGET;
			write  = true;
			++distinct;
		}

		if (use.contains(resource_use::eDepthStencilTarget))
		{
			chosen = D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE;
			write  = true;
			++distinct;
		}

		if (use.contains(resource_use::eDepthStencilRead))
		{
			chosen = D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_READ;
			++distinct;
		}

		if (use.contains(resource_use::eSampledRead))
		{
			chosen = D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
			++distinct;
		}

		if (use.contains(resource_use::eCopySrc))
		{
			chosen = D3D12_BARRIER_LAYOUT_COPY_SOURCE;
			++distinct;
		}

		if (use.contains(resource_use::eCopyDst))
		{
			chosen = D3D12_BARRIER_LAYOUT_COPY_DEST;
			write  = true;
			++distinct;
		}

		if (use.contains(resource_use::eResolveSrc))
		{
			chosen = D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE;
			++distinct;
		}

		if (use.contains(resource_use::eResolveDst))
		{
			chosen = D3D12_BARRIER_LAYOUT_RESOLVE_DEST;
			write  = true;
			++distinct;
		}

		if (distinct <= 1)
		{
			return clamp_layout_to_queue(chosen, queue);
		}

		return clamp_layout_to_queue(write ? D3D12_BARRIER_LAYOUT_COMMON : D3D12_BARRIER_LAYOUT_GENERIC_READ, queue);
	}

	[[nodiscard]] constexpr D3D12_TEXTURE_BARRIER_FLAGS texture_barrier_flags(const D3D12_BARRIER_LAYOUT before) AZO_NOEXCEPT
	{
		return before == D3D12_BARRIER_LAYOUT_UNDEFINED ? D3D12_TEXTURE_BARRIER_FLAG_DISCARD : D3D12_TEXTURE_BARRIER_FLAG_NONE;
	}

	[[nodiscard]] constexpr bool sync_clamp_restricts(const D3D12_BARRIER_SYNC sync, const queue_type queue) AZO_NOEXCEPT
	{
		const D3D12_BARRIER_SYNC clamped = clamp_sync_to_queue(sync, queue);

		return (clamped & sync) == clamped || clamped == D3D12_BARRIER_SYNC_ALL;
	}

	[[nodiscard]] constexpr bool access_clamp_restricts(const D3D12_BARRIER_ACCESS access, const queue_type queue) AZO_NOEXCEPT
	{
		return (clamp_access_to_queue(access, queue) & access) == clamp_access_to_queue(access, queue);
	}

	[[nodiscard]] constexpr bool heap_clamp_restricts(const D3D12_BARRIER_ACCESS access, const D3D12_HEAP_TYPE heap) AZO_NOEXCEPT
	{
		return (clamp_access_to_heap(access, heap) & access) == clamp_access_to_heap(access, heap);
	}

	[[nodiscard]] constexpr bool layout_clamp_restricts(const D3D12_BARRIER_LAYOUT layout, const queue_type queue) AZO_NOEXCEPT
	{
		const D3D12_BARRIER_LAYOUT clamped = clamp_layout_to_queue(layout, queue);

		return clamped == layout || clamped == D3D12_BARRIER_LAYOUT_COMMON;
	}

	static_assert(map_barrier_sync(stage::eCopy, resource_use::eNone, queue_type::eGraphics) == D3D12_BARRIER_SYNC_COPY &&
					  derive_barrier_sync(resource_use::eCopyDst) == D3D12_BARRIER_SYNC_COPY &&
					  derive_barrier_sync(resource_use::eCopySrc) == D3D12_BARRIER_SYNC_COPY &&
					  (derive_barrier_sync(resource_use::eStorageWrite) & D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW) ==
						  D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW &&
					  (map_barrier_sync(stage::eCopy, resource_use::eStorageWrite, queue_type::eGraphics) & D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW) ==
						  D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,
		"CLEAR_UNORDERED_ACCESS_VIEW is reachable from D3D12_BARRIER_ACCESS_UNORDERED_ACCESS alone");

	static_assert(map_barrier_sync(stage::eVertexWork, resource_use::eNone, queue_type::eGraphics) ==
					  (D3D12_BARRIER_SYNC_VERTEX_SHADING | D3D12_BARRIER_SYNC_INDEX_INPUT),
		"index fetch is a sync scope separate from vertex shading, and stage::eVertexWork is documented as covering both");

	static_assert(map_barrier_sync(stage::eNone, resource_use::eVertexBuffer, queue_type::eGraphics) == D3D12_BARRIER_SYNC_VERTEX_SHADING &&
					  map_barrier_sync(stage::eNone, resource_use::eIndexBuffer, queue_type::eGraphics) == D3D12_BARRIER_SYNC_INDEX_INPUT &&
					  map_barrier_sync(stage::eVertexWork, resource_use::eVertexBuffer, queue_type::eGraphics) == D3D12_BARRIER_SYNC_VERTEX_SHADING &&
					  map_barrier_sync(flags<stage>(stage::eVertexWork), flags<resource_use>(resource_use::eVertexBuffer) | resource_use::eIndexBuffer,
						  queue_type::eGraphics) == (D3D12_BARRIER_SYNC_VERTEX_SHADING | D3D12_BARRIER_SYNC_INDEX_INPUT),
		"index input is reachable from D3D12_BARRIER_ACCESS_INDEX_BUFFER alone, so a vertex buffer never names it");

	static_assert(map_barrier_sync(stage::eCopy, resource_use::eStorageWrite, queue_type::eGraphics) == D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW &&
					  map_barrier_sync(stage::eCopy, resource_use::eCopyDst, queue_type::eGraphics) == D3D12_BARRIER_SYNC_COPY &&
					  map_barrier_sync(stage::eColorOutput, resource_use::eSampledRead, queue_type::eGraphics) == D3D12_BARRIER_SYNC_ALL &&
					  map_barrier_sync(stage::eIndirectFetch, resource_use::eIndirectArgs, queue_type::eGraphics) == D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
		"sync scopes the access bits cannot reach are dropped, and an empty result becomes the universal scope");

	static_assert(derive_barrier_sync(resource_use::eAccelBuildInput) == D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE &&
					  map_barrier_access(resource_use::eAccelBuildInput, queue_type::eGraphics) == D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
		"a build input is a shader resource read in the build scope");

	static_assert(map_barrier_sync(stage::eAccelBuild, resource_use::eNone, queue_type::eGraphics) ==
						  (D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE |
							  D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO) &&
					  derive_barrier_sync(resource_use::eAccelWrite) ==
						  (D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE |
							  D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO),
		"build, copy and emit-postbuild are three sync scopes, and stage::eAccelBuild is documented as covering build, update, copy and compaction");

	static_assert(map_barrier_access(resource_use::eAccelBuildInput, queue_type::eGraphics) == D3D12_BARRIER_ACCESS_SHADER_RESOURCE &&
					  (map_barrier_access(resource_use::eAccelBuildInput, queue_type::eGraphics) &
						  D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ) == D3D12_BARRIER_ACCESS_COMMON,
		"a build reads its geometry as a shader resource and not through the acceleration-structure access");

	static_assert(map_barrier_sync(flags<stage>(stage::eHost) | stage::eCompute, resource_use::eNone, queue_type::eGraphics) ==
						  map_barrier_sync(stage::eCompute, resource_use::eNone, queue_type::eGraphics) &&
					  map_barrier_access(flags<resource_use>(resource_use::eHostRead) | resource_use::eSampledRead, queue_type::eGraphics) ==
						  map_barrier_access(resource_use::eSampledRead, queue_type::eGraphics) &&
					  map_barrier_access(resource_use::eHostWrite, queue_type::eGraphics) == D3D12_BARRIER_ACCESS_COMMON,
		"D3D12 has no host scope on either axis, so naming one adds nothing");

	static_assert(clamp_sync_to_queue(D3D12_BARRIER_SYNC_COPY, queue_type::eCopy) == D3D12_BARRIER_SYNC_COPY &&
					  clamp_sync_to_queue(D3D12_BARRIER_SYNC_ALL, queue_type::eCopy) == D3D12_BARRIER_SYNC_ALL &&
					  clamp_sync_to_queue(D3D12_BARRIER_SYNC_COPY | D3D12_BARRIER_SYNC_PIXEL_SHADING, queue_type::eCopy) == D3D12_BARRIER_SYNC_COPY &&
					  clamp_sync_to_queue(D3D12_BARRIER_SYNC_RENDER_TARGET, queue_type::eCopy) == D3D12_BARRIER_SYNC_ALL &&
					  clamp_access_to_queue(D3D12_BARRIER_ACCESS_COPY_DEST, queue_type::eCopy) == D3D12_BARRIER_ACCESS_COPY_DEST &&
					  clamp_access_to_queue(D3D12_BARRIER_ACCESS_COPY_SOURCE, queue_type::eCopy) == D3D12_BARRIER_ACCESS_COPY_SOURCE &&
					  clamp_access_to_queue(D3D12_BARRIER_ACCESS_RENDER_TARGET, queue_type::eCopy) == D3D12_BARRIER_ACCESS_COMMON,
		"a copy queue admits only the copy and all sync scopes and the two copy accesses, and everything else falls back");

	static_assert(clamp_sync_to_queue(D3D12_BARRIER_SYNC_PIXEL_SHADING, queue_type::eCompute) == D3D12_BARRIER_SYNC_ALL &&
					  clamp_sync_to_queue(D3D12_BARRIER_SYNC_RENDER_TARGET | D3D12_BARRIER_SYNC_COMPUTE_SHADING, queue_type::eCompute) ==
						  D3D12_BARRIER_SYNC_COMPUTE_SHADING &&
					  clamp_access_to_queue(D3D12_BARRIER_ACCESS_RENDER_TARGET | D3D12_BARRIER_ACCESS_UNORDERED_ACCESS, queue_type::eCompute) ==
						  D3D12_BARRIER_ACCESS_UNORDERED_ACCESS &&
					  clamp_access_to_queue(D3D12_BARRIER_ACCESS_VERTEX_BUFFER, queue_type::eCompute) == D3D12_BARRIER_ACCESS_COMMON &&
					  clamp_layout_to_queue(D3D12_BARRIER_LAYOUT_RENDER_TARGET, queue_type::eCompute) == D3D12_BARRIER_LAYOUT_COMMON &&
					  clamp_layout_to_queue(D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE, queue_type::eCompute) == D3D12_BARRIER_LAYOUT_COMMON &&
					  clamp_layout_to_queue(D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS, queue_type::eCompute) == D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
		"a compute queue has no raster scopes, no vertex or index access and none of the render-target or depth-stencil layouts");

	static_assert(map_barrier_layout(resource_use::eDiscard, queue_type::eCopy) == D3D12_BARRIER_LAYOUT_COMMON &&
					  map_barrier_layout(resource_use::eDiscard, queue_type::eGraphics) == D3D12_BARRIER_LAYOUT_UNDEFINED &&
					  map_barrier_layout(resource_use::eCopyDst, queue_type::eCopy) == D3D12_BARRIER_LAYOUT_COMMON,
		"a copy queue transitions no layouts, so a discard there maps to common");

	static_assert(clamp_access_to_heap(D3D12_BARRIER_ACCESS_COPY_SOURCE, D3D12_HEAP_TYPE_UPLOAD) == D3D12_BARRIER_ACCESS_COPY_SOURCE &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_CONSTANT_BUFFER, D3D12_HEAP_TYPE_UPLOAD) == D3D12_BARRIER_ACCESS_CONSTANT_BUFFER &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_COPY_DEST, D3D12_HEAP_TYPE_UPLOAD) == D3D12_BARRIER_ACCESS_COMMON &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_UNORDERED_ACCESS, D3D12_HEAP_TYPE_UPLOAD) == D3D12_BARRIER_ACCESS_COMMON &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_COPY_DEST, D3D12_HEAP_TYPE_READBACK) == D3D12_BARRIER_ACCESS_COPY_DEST &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_COPY_SOURCE, D3D12_HEAP_TYPE_READBACK) == D3D12_BARRIER_ACCESS_COMMON &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_SHADER_RESOURCE, D3D12_HEAP_TYPE_READBACK) == D3D12_BARRIER_ACCESS_COMMON &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_RENDER_TARGET, D3D12_HEAP_TYPE_DEFAULT) == D3D12_BARRIER_ACCESS_RENDER_TARGET &&
					  clamp_access_to_heap(D3D12_BARRIER_ACCESS_NO_ACCESS, D3D12_HEAP_TYPE_UPLOAD) == D3D12_BARRIER_ACCESS_NO_ACCESS,
		"an upload heap buffer is read and copied from, a readback heap buffer is only copied into, and a device-local one is restricted by its queue alone");

	static_assert(texture_barrier_flags(map_barrier_layout(resource_use::eDiscard, queue_type::eGraphics)) == D3D12_TEXTURE_BARRIER_FLAG_DISCARD &&
					  texture_barrier_flags(map_barrier_layout(resource_use::eDiscard, queue_type::eCopy)) == D3D12_TEXTURE_BARRIER_FLAG_NONE &&
					  texture_barrier_flags(map_barrier_layout(resource_use::eCopyDst, queue_type::eGraphics)) == D3D12_TEXTURE_BARRIER_FLAG_NONE,
		"only an undefined before-layout discards, and a copy queue never names undefined");

	static_assert(access_legal_on_acceleration_structure(map_barrier_access(resource_use::eAccelRead, queue_type::eCompute)) &&
					  access_legal_on_acceleration_structure(map_barrier_access(resource_use::eAccelWrite, queue_type::eCompute)) &&
					  access_legal_on_acceleration_structure(map_barrier_access(resource_use::eDiscard, queue_type::eCompute)) &&
					  access_legal_on_acceleration_structure(D3D12_BARRIER_ACCESS_COMMON) &&
					  !access_legal_on_acceleration_structure(map_barrier_access(resource_use::eStorageWrite, queue_type::eCompute)) &&
					  !access_legal_on_acceleration_structure(map_barrier_access(resource_use::eAccelBuildInput, queue_type::eCompute)) &&
					  !access_legal_on_acceleration_structure(map_barrier_access(resource_use::eCopySrc, queue_type::eCopy)),
		"only the acceleration-structure accesses and common are legal on an acceleration-structure buffer");

	static_assert(map_barrier_access(resource_use::eAccelBuildScratch, queue_type::eGraphics) == D3D12_BARRIER_ACCESS_UNORDERED_ACCESS &&
					  map_barrier_access(resource_use::eAccelBuildScratch, queue_type::eCompute) == D3D12_BARRIER_ACCESS_UNORDERED_ACCESS &&
					  !access_legal_on_acceleration_structure(map_barrier_access(resource_use::eAccelBuildScratch, queue_type::eGraphics)),
		"a build scratch requires the unordered access state");

	static_assert(
		derive_barrier_sync(resource_use::eAccelBuildScratch) == D3D12_BARRIER_SYNC_ALL &&
			(map_barrier_sync(stage::eAccelBuild, resource_use::eAccelBuildScratch, queue_type::eGraphics) & D3D12_BARRIER_SYNC_ALL) ==
				D3D12_BARRIER_SYNC_ALL &&
			(map_barrier_sync(stage::eCompute, resource_use::eAccelBuildScratch, queue_type::eCompute) & D3D12_BARRIER_SYNC_ALL) == D3D12_BARRIER_SYNC_ALL,
		"a build scratch uses the universal scope, because no build scope is legal with unordered access");

	static_assert(sync_clamp_restricts(D3D12_BARRIER_SYNC_RENDER_TARGET, queue_type::eCopy) &&
					  sync_clamp_restricts(D3D12_BARRIER_SYNC_PIXEL_SHADING | D3D12_BARRIER_SYNC_COPY, queue_type::eCompute) &&
					  sync_clamp_restricts(D3D12_BARRIER_SYNC_DRAW, queue_type::eCompute) &&
					  access_clamp_restricts(D3D12_BARRIER_ACCESS_RENDER_TARGET | D3D12_BARRIER_ACCESS_SHADER_RESOURCE, queue_type::eCompute) &&
					  access_clamp_restricts(D3D12_BARRIER_ACCESS_INDEX_BUFFER, queue_type::eCopy) &&
					  heap_clamp_restricts(D3D12_BARRIER_ACCESS_COPY_DEST | D3D12_BARRIER_ACCESS_SHADER_RESOURCE, D3D12_HEAP_TYPE_UPLOAD) &&
					  heap_clamp_restricts(D3D12_BARRIER_ACCESS_RESOLVE_DEST, D3D12_HEAP_TYPE_READBACK) &&
					  layout_clamp_restricts(D3D12_BARRIER_LAYOUT_RESOLVE_DEST, queue_type::eCompute) &&
					  layout_clamp_restricts(D3D12_BARRIER_LAYOUT_SHADER_RESOURCE, queue_type::eCompute),
		"a clamp restricts and never substitutes");

} // namespace azo::rhi::d3d12

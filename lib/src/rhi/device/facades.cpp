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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/allocation_tracker.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/core/stl/array.hpp"

#include "device/granted_features.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string_view>

namespace azo::rhi
{

	namespace
	{

		void fail(rhi::error * error, const error_code code, const char * message) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = code,
					.message = message,
				};
			}
		}

		constexpr const char * NoPresent		   = "this backend cannot create swapchains";
		constexpr const char * NoPlacedMemory	   = "this backend cannot place resources into memory the caller granted";
		constexpr const char * NoRayTracing		   = "this backend has no ray tracing";
		constexpr const char * NoQuery			   = "this backend has no timestamp or occlusion queries";
		constexpr const char * NoPipelineCache	   = "this backend cannot serialize compiled pipelines";
		constexpr const char * NoResidency		   = "this backend reports no memory budget and takes no residency priority";
		constexpr const char * NoIntrospection	   = "this backend does not report what a resource was created with";
		constexpr const char * NoAdoption		   = "this backend cannot take a native object made on it, nor hand back the one a handle stands for";
		constexpr const char * NoExternalSharing   = "this backend cannot move memory or synchronization across an API, device, or process boundary";
		constexpr const char * NoSparse			   = "this backend cannot bind sparse resources";
		constexpr const char * NoAliasing		   = "this backend cannot place resources, so it has nothing to alias";
		constexpr const char * NoRayTracingCommand = "this backend has no ray tracing to record";
		constexpr const char * NoQueryCommand	   = "this backend has no queries to record";
		constexpr const char * NoIndirect		   = "this backend cannot draw or dispatch from a buffer";
		constexpr const char * NoIndirectCount	   = "this backend cannot take an indirect draw count from a buffer";
		constexpr const char * NoNativeEscape	   = "this backend hands out no native command buffer";

		template <class ValueT>
		[[nodiscard]] ValueT decline(rhi::error * error, const char * what) AZO_NOEXCEPT
		{
			fail(error, error_code::eUnsupportedFeature, what);

			return ValueT{};
		}

		template <class Tag>
		[[nodiscard]] bool produced(const azo::handle<Tag> & handle) AZO_NOEXCEPT
		{
			return handle.is_valid();
		}

		[[nodiscard]] bool produced(const bool answered) AZO_NOEXCEPT
		{
			return answered;
		}

		template <class T>
		[[nodiscard]] bool produced(const T * block) AZO_NOEXCEPT
		{
			return block != nullptr;
		}

		[[nodiscard]] bool produced(const mapped_memory & mapped) AZO_NOEXCEPT
		{
			return mapped.data != nullptr;
		}

		[[nodiscard]] bool produced(const acquire_result & acquired) AZO_NOEXCEPT
		{
			return acquired.status != swapchain_status::eError;
		}

		[[nodiscard]] bool produced(const present_result & presented) AZO_NOEXCEPT
		{
			return presented.status != swapchain_status::eError;
		}

		template <class Tag>
		void discard(azo::handle<Tag> & handle) AZO_NOEXCEPT
		{
			handle = {};
		}

		void discard(bool & answered) AZO_NOEXCEPT
		{
			answered = false;
		}

		template <class T>
		void discard(const T *& block) AZO_NOEXCEPT
		{
			block = nullptr;
		}

		void discard(mapped_memory & mapped) AZO_NOEXCEPT
		{
			mapped = {};
		}

		void discard(acquire_result & acquired) AZO_NOEXCEPT
		{
			acquired = acquire_result{ .status = swapchain_status::eError };
		}

		void discard(present_result & presented) AZO_NOEXCEPT
		{
			presented = present_result{ .status = swapchain_status::eError };
		}

		template <class ValueT>
		void settle(ValueT & value, rhi::error & error) AZO_NOEXCEPT
		{
			if (produced(value) && error.code == error_code::eOk)
			{
				return;
			}

			discard(value);

			if (error.code == error_code::eOk)
			{
				error = rhi::error{
					.code	 = error_code::eUnknown,
					.message = "the backend produced nothing and reported no reason",
				};
			}
		}

		template <class ValueT>
		[[nodiscard]] rhi::result<ValueT> as_result(ValueT value, const rhi::error & error) AZO_NOEXCEPT
		{
			if (error.code != error_code::eOk)
			{
				return error;
			}

			return value;
		}

		[[nodiscard]] bool reserve_span(rhi::device device, device_memory_allocator * allocator, const memory_info & info, const heap_type heapType,
			const bool forBuffer, c_string debugName, memory_span & out, rhi::error * error)
		{
			const memory_request request
			{
				.size		   = info.size,
				.alignment	   = info.alignment,
				.heapType	   = heapType,
				.forBuffer	   = forBuffer,
				.forTexture	   = !forBuffer,
				.allowAliasing = false,
				.debugName	   = debugName,
			};

			detail_rhi::check_no_guard_held();

			if (!allocator->allocate(device, request, out) || !out.is_valid())
			{
				fail(error, error_code::eOutOfDeviceMemory, "the installed device memory allocator refused the request");
				return false;
			}

			if (info.alignment != 0 && out.offset % info.alignment != 0)
			{
				detail_rhi::check_no_guard_held();

				allocator->free(device, out);
				out = {};

				fail(error, error_code::eInvalidArgument, "the device memory allocator returned an offset that does not satisfy the requested alignment");

				return false;
			}

			if (out.size < info.size)
			{
				detail_rhi::check_no_guard_held();

				allocator->free(device, out);
				out = {};

				fail(error, error_code::eOutOfDeviceMemory, "the device memory allocator returned a span smaller than the resource needs");

				return false;
			}

			return true;
		}

		[[nodiscard]] bool record_span(
			backend_block_set & blocks, const resource_type type, const std::uint32_t index, const std::uint32_t generation, const memory_span & span) AZO_NOEXCEPT
		{
			return blocks.tracker().record(type,
				raw_handle{
					.index		= index,
					.generation = generation,
				},
				span);
		}

		[[nodiscard]] bool take_retired_span(backend_block_set & blocks, const resource_type type, const std::uint32_t index, const std::uint32_t generation,
			const destroy_desc & desc, memory_span & out)
		{
			if (blocks.allocator() == nullptr)
			{
				return false;
			}

			return blocks.tracker().retire(type,
				raw_handle{
					.index		= index,
					.generation = generation,
				},
				desc,
				out);
		}

		template <class Collect>
		[[nodiscard]] bool collect_every_kind(backend_block_set & blocks, rhi::error * error, Collect collect) AZO_NOEXCEPT
		{
			bool collected = true;
			for (std::size_t kind = 0; kind < ResourceTypeCount; ++kind)
			{
				const auto type = static_cast<resource_type>(kind);

				rhi::error kindError{};
				const std::scoped_lock guard(blocks.guard(type));

				if (!collect(type, error != nullptr ? &kindError : nullptr))
				{
					if (collected && error != nullptr)
					{
						*error = kindError;
					}

					collected = false;
				}
			}

			return collected;
		}

		void release_completed(const queue_blocks & blocks) AZO_NOEXCEPT
		{
			const deferred_release_api * const deferred = blocks.deviceBlocks->device().deferredRelease;
			if (deferred == nullptr || !deferred->hasPendingReleases(blocks.deviceImpl))
			{
				return;
			}

			for (std::size_t kind = 0; kind < ResourceTypeCount; ++kind)
			{
				const auto type = static_cast<resource_type>(kind);

				// Submission can defer cleanup when a resource guard is busy.
				const std::unique_lock guard(blocks.deviceBlocks->guard(type), std::try_to_lock);
				if (guard.owns_lock())
				{
					deferred->releaseCompleted(blocks.deviceImpl, type);
				}
			}
		}

		void free_spans(rhi::device device, device_memory_allocator * allocator, const azo::vector<memory_span> & spans) AZO_NOEXCEPT
		{
			if (allocator == nullptr)
			{
				return;
			}

			detail_rhi::check_no_guard_held();

			for (const memory_span & span : spans)
			{
				allocator->free(device, span);
			}
		}

		template <resource_type Type, typename Handle>
		bool destroy_resource(device & dev, backend_block_set & blocks, void * impl, Handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			// Only buffers and textures require explicit memory span retirement.
			constexpr bool retiresMemory = Type == resource_type::eBuffer || Type == resource_type::eTexture;

			// Clear any previous error state if error reporting was requested.
			if (error != nullptr)
			{
				*error = {};
			}

			memory_span released{};
			bool hasSpan   = false;
			bool destroyed = false;

			{
				const std::scoped_lock guard(blocks.guard(Type));

				// Delegate resource destruction to the active graphics backend.
				destroyed = blocks.device().core->destroy(impl,
					Type,
					{
						.index		= handle.index,
						.generation = handle.generation,
					},
					desc,
					error);

				if constexpr (retiresMemory)
				{
					if (destroyed)
					{
						// Retrieve any memory span eligible for immediate release.
						hasSpan = take_retired_span(blocks, Type, handle.index, handle.generation, desc, released);
					}
				}
			}

			if constexpr (retiresMemory)
			{
				if (hasSpan)
				{
					detail_rhi::check_no_guard_held();

					// Free the allocation outside the critical section to avoid lock-order inversions and reduce contention.
					blocks.allocator()->free(dev, released);
				}
			}

			return destroyed;
		}

	} // namespace

	void unique_instance::reset() AZO_NOEXCEPT
	{
		if (m_impl != nullptr)
		{
			const detail_rhi::lifetime_lock lifetime;
			m_dispatch->destroyInstance(m_impl);
		}

		m_impl = nullptr;
	}

	graphics_api_id instance::get_graphics_api_id() const AZO_NOEXCEPT
	{
		return m_dispatch->getGraphicsApiId(m_impl);
	}

	bool instance::enumerate_adapters(std::span<adapter_info> adapters, std::uint32_t & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return enumerate_adapters(adapters, out, error);
	}

	bool instance::enumerate_adapters(std::span<adapter_info> adapters, std::uint32_t & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = 0;
		error = {};

		bool answered = m_dispatch->enumerateAdapters(m_impl, adapters, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<std::uint32_t> instance::enumerate_adapters_with_result(std::span<adapter_info> adapters) const AZO_NOEXCEPT
	{
		std::uint32_t out = 0;
		rhi::error error{};
		AZO_DISCARD(enumerate_adapters(adapters, out, error));

		return as_result(out, error);
	}

	bool instance::query_external_handle_support(const external_handle_support_desc & desc, external_handle_support & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return query_external_handle_support(desc, out, error);
	}

	bool instance::query_external_handle_support(const external_handle_support_desc & desc, external_handle_support & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		const auto * block = detail_rhi::query_block<external_capability_api>(m_impl);
		if (block == nullptr || block->queryExternalHandleSupport == nullptr)
		{
			return true;
		}

		bool answered = block->queryExternalHandleSupport(m_impl, desc, &out, &error);
		settle(answered, error);

		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<external_handle_support> instance::query_external_handle_support_with_result(const external_handle_support_desc & desc) const AZO_NOEXCEPT
	{
		external_handle_support out{};
		rhi::error error{};
		AZO_DISCARD(query_external_handle_support(desc, out, error));

		return as_result(out, error);
	}

	graphics_api_id device::get_graphics_api_id() const AZO_NOEXCEPT
	{
		return m_blocks->device().core->getGraphicsApiId(m_impl);
	}

	std::string_view device::get_graphics_api_name() const AZO_NOEXCEPT
	{
		return m_blocks->device().core->getGraphicsApiName(m_impl);
	}

	buffer_handle device::create_buffer(const buffer_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_buffer(desc, error);
	}

	buffer_handle device::create_buffer(const buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		buffer_handle produced = createBufferRouted(desc, &error);
		settle(produced, error);

		return produced;
	}

	buffer_handle device::createBufferRouted(const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!detail_rhi::grants(m_blocks->caps(), desc, error))
		{
			return {};
		}

		if (!m_blocks->allocates_placed())
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));
			return m_blocks->device().core->createBuffer(m_impl, desc, error);
		}

		memory_info info{};
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));

			if (!m_blocks->device().placedMemory->getBufferMemoryInfo(m_impl, desc, &info, error))
			{
				return {};
			}
		}

		memory_span span{};
		if (!reserve_span(*this, m_blocks->allocator(), info, heap_type_for_usage(desc.memory), true, desc.debugName, span, error))
		{
			return {};
		}

		const placed_buffer_desc placed
		{
			.buffer = desc,
			.heap	= span.heap,
			.offset = span.offset,
		};

		buffer_handle handle{};
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));
			handle = m_blocks->device().placedMemory->createPlacedBuffer(m_impl, placed, error);

			if (handle.is_valid() && !record_span(*m_blocks, resource_type::eBuffer, handle.index, handle.generation, span))
			{
				AZO_DISCARD(m_blocks->device().core->destroy(m_impl,
					resource_type::eBuffer,
					{
						.index		= handle.index,
						.generation = handle.generation,
					},
					destroy_desc{},
					nullptr));

				handle = {};

				fail(error, error_code::eOutOfHostMemory, "the allocation tracker could not record the span backing this buffer");
			}
		}

		if (!handle.is_valid())
		{
			detail_rhi::check_no_guard_held();
			m_blocks->allocator()->free(*this, span);
		}

		return handle;
	}

	rhi::result<buffer_handle> device::create_buffer_with_result(const buffer_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_buffer(desc, error), error);
	}

	texture_handle device::create_texture(const texture_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_texture(desc, error);
	}

	texture_handle device::create_texture(const texture_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		texture_handle produced = createTextureRouted(desc, &error);
		settle(produced, error);

		return produced;
	}

	texture_handle device::createTextureRouted(const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!detail_rhi::grants(m_blocks->caps(), desc, error))
		{
			return {};
		}

		if (!m_blocks->allocates_placed())
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));
			return m_blocks->device().core->createTexture(m_impl, desc, error);
		}

		memory_info info{};
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));

			if (!m_blocks->device().placedMemory->getTextureMemoryInfo(m_impl, desc, &info, error))
			{
				return {};
			}
		}

		memory_span span{};
		if (!reserve_span(*this, m_blocks->allocator(), info, heap_type_for_usage(desc.memory), false, desc.debugName, span, error))
		{
			return {};
		}

		const placed_texture_desc placed
		{
			.texture = desc,
			.heap	 = span.heap,
			.offset	 = span.offset,
		};

		texture_handle handle{};
		{
			const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));
			handle = m_blocks->device().placedMemory->createPlacedTexture(m_impl, placed, error);

			if (handle.is_valid() && !record_span(*m_blocks, resource_type::eTexture, handle.index, handle.generation, span))
			{
				AZO_DISCARD(m_blocks->device().core->destroy(m_impl,
					resource_type::eTexture,
					{
						.index		= handle.index,
						.generation = handle.generation,
					},
					destroy_desc{},
					nullptr));

				handle = {};

				fail(error, error_code::eOutOfHostMemory, "the allocation tracker could not record the span backing this texture");
			}
		}

		if (!handle.is_valid())
		{
			detail_rhi::check_no_guard_held();
			m_blocks->allocator()->free(*this, span);
		}

		return handle;
	}

	rhi::result<texture_handle> device::create_texture_with_result(const texture_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_texture(desc, error), error);
	}

	texture_view_handle device::create_texture_view(texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_texture_view(texture, desc, error);
	}

	texture_view_handle device::create_texture_view(texture_handle texture, const texture_view_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTextureView));
		texture_view_handle produced = m_blocks->device().core->createTextureView(m_impl, texture, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<texture_view_handle> device::create_texture_view_with_result(texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_texture_view(texture, desc, error), error);
	}

	sampler_handle device::create_sampler(const sampler_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_sampler(desc, error);
	}

	sampler_handle device::create_sampler(const sampler_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eSampler));
		sampler_handle produced = m_blocks->device().core->createSampler(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<sampler_handle> device::create_sampler_with_result(const sampler_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_sampler(desc, error), error);
	}

	heap_handle device::create_heap(const heap_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_heap(desc, error);
	}

	heap_handle device::create_heap(const heap_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().placedMemory == nullptr)
		{
			return decline<heap_handle>(&error, NoPlacedMemory);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eHeap));
		heap_handle produced = m_blocks->device().placedMemory->createHeap(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<heap_handle> device::create_heap_with_result(const heap_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_heap(desc, error), error);
	}

	buffer_handle device::create_placed_buffer(const placed_buffer_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_placed_buffer(desc, error);
	}

	buffer_handle device::create_placed_buffer(const placed_buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().placedMemory == nullptr)
		{
			return decline<buffer_handle>(&error, NoPlacedMemory);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.buffer, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));
		buffer_handle produced = m_blocks->device().placedMemory->createPlacedBuffer(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<buffer_handle> device::create_placed_buffer_with_result(const placed_buffer_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_placed_buffer(desc, error), error);
	}

	texture_handle device::create_placed_texture(const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_placed_texture(desc, error);
	}

	texture_handle device::create_placed_texture(const placed_texture_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().placedMemory == nullptr)
		{
			return decline<texture_handle>(&error, NoPlacedMemory);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.texture, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));
		texture_handle produced = m_blocks->device().placedMemory->createPlacedTexture(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<texture_handle> device::create_placed_texture_with_result(const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_placed_texture(desc, error), error);
	}

	bool device::get_texture_memory_info(const texture_desc & desc, memory_info & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_texture_memory_info(desc, out, error);
	}

	bool device::get_texture_memory_info(const texture_desc & desc, memory_info & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().placedMemory == nullptr)
		{
			return decline<bool>(&error, NoPlacedMemory);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return false;
		}

		bool answered = m_blocks->device().placedMemory->getTextureMemoryInfo(m_impl, desc, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<memory_info> device::get_texture_memory_info_with_result(const texture_desc & desc) const AZO_NOEXCEPT
	{
		memory_info out{};
		rhi::error error{};
		AZO_DISCARD(get_texture_memory_info(desc, out, error));

		return as_result(out, error);
	}

	bool device::get_buffer_memory_info(const buffer_desc & desc, memory_info & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_buffer_memory_info(desc, out, error);
	}

	bool device::get_buffer_memory_info(const buffer_desc & desc, memory_info & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().placedMemory == nullptr)
		{
			return decline<bool>(&error, NoPlacedMemory);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return false;
		}

		bool answered = m_blocks->device().placedMemory->getBufferMemoryInfo(m_impl, desc, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<memory_info> device::get_buffer_memory_info_with_result(const buffer_desc & desc) const AZO_NOEXCEPT
	{
		memory_info out{};
		rhi::error error{};
		AZO_DISCARD(get_buffer_memory_info(desc, out, error));

		return as_result(out, error);
	}

	descriptor_set_layout_handle device::create_descriptor_set_layout(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_descriptor_set_layout(desc, error);
	}

	descriptor_set_layout_handle device::create_descriptor_set_layout(const descriptor_set_layout_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSetLayout));
		descriptor_set_layout_handle produced = m_blocks->device().core->createDescriptorSetLayout(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<descriptor_set_layout_handle> device::create_descriptor_set_layout_with_result(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_descriptor_set_layout(desc, error), error);
	}

	pipeline_layout_handle device::create_pipeline_layout(const pipeline_layout_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_pipeline_layout(desc, error);
	}

	pipeline_layout_handle device::create_pipeline_layout(const pipeline_layout_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::ePipelineLayout));
		pipeline_layout_handle produced = m_blocks->device().core->createPipelineLayout(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<pipeline_layout_handle> device::create_pipeline_layout_with_result(const pipeline_layout_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_pipeline_layout(desc, error), error);
	}

	graphics_pipeline_handle device::create_graphics_pipeline(const graphics_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_graphics_pipeline(desc, error);
	}

	graphics_pipeline_handle device::create_graphics_pipeline(const graphics_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eGraphicsPipeline));
		graphics_pipeline_handle produced = m_blocks->device().core->createGraphicsPipeline(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<graphics_pipeline_handle> device::create_graphics_pipeline_with_result(const graphics_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_graphics_pipeline(desc, error), error);
	}

	compute_pipeline_handle device::create_compute_pipeline(const compute_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_compute_pipeline(desc, error);
	}

	compute_pipeline_handle device::create_compute_pipeline(const compute_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eComputePipeline));
		compute_pipeline_handle produced = m_blocks->device().core->createComputePipeline(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<compute_pipeline_handle> device::create_compute_pipeline_with_result(const compute_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_compute_pipeline(desc, error), error);
	}

	ray_tracing_pipeline_handle device::create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_ray_tracing_pipeline(desc, error);
	}

	ray_tracing_pipeline_handle device::create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().rayTracing == nullptr)
		{
			return decline<ray_tracing_pipeline_handle>(&error, NoRayTracing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eRayTracingPipeline));
		ray_tracing_pipeline_handle produced = m_blocks->device().rayTracing->createRayTracingPipeline(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<ray_tracing_pipeline_handle> device::create_ray_tracing_pipeline_with_result(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_ray_tracing_pipeline(desc, error), error);
	}

	pipeline_cache_handle device::create_pipeline_cache(const pipeline_cache_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_pipeline_cache(desc, error);
	}

	pipeline_cache_handle device::create_pipeline_cache(const pipeline_cache_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().pipelineCache == nullptr)
		{
			return decline<pipeline_cache_handle>(&error, NoPipelineCache);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::ePipelineCache));
		pipeline_cache_handle produced = m_blocks->device().pipelineCache->createPipelineCache(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<pipeline_cache_handle> device::create_pipeline_cache_with_result(const pipeline_cache_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_pipeline_cache(desc, error), error);
	}

	bool device::get_pipeline_cache_data(pipeline_cache_handle cache, pipeline_cache_data & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_pipeline_cache_data(cache, out, error);
	}

	bool device::get_pipeline_cache_data(pipeline_cache_handle cache, pipeline_cache_data & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().pipelineCache == nullptr)
		{
			return decline<bool>(&error, NoPipelineCache);
		}

		bool answered = m_blocks->device().pipelineCache->getPipelineCacheData(m_impl, cache, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<pipeline_cache_data> device::get_pipeline_cache_data_with_result(pipeline_cache_handle cache) AZO_NOEXCEPT
	{
		pipeline_cache_data out{};
		rhi::error error{};
		AZO_DISCARD(get_pipeline_cache_data(cache, out, error));

		return as_result(out, error);
	}

	acceleration_structure_handle device::create_acceleration_structure(const acceleration_structure_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_acceleration_structure(desc, error);
	}

	acceleration_structure_handle device::create_acceleration_structure(const acceleration_structure_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().rayTracing == nullptr)
		{
			return decline<acceleration_structure_handle>(&error, NoRayTracing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eAccelerationStructure));
		acceleration_structure_handle produced = m_blocks->device().rayTracing->createAccelerationStructure(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<acceleration_structure_handle> device::create_acceleration_structure_with_result(const acceleration_structure_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_acceleration_structure(desc, error), error);
	}

	query_pool_handle device::create_query_pool(const query_pool_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_query_pool(desc, error);
	}

	query_pool_handle device::create_query_pool(const query_pool_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().query == nullptr)
		{
			return decline<query_pool_handle>(&error, NoQuery);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eQueryPool));
		query_pool_handle produced = m_blocks->device().query->createQueryPool(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<query_pool_handle> device::create_query_pool_with_result(const query_pool_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_query_pool(desc, error), error);
	}

	timeline_handle device::create_timeline(const timeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_timeline(desc, error);
	}

	timeline_handle device::create_timeline(const timeline_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eTimeline));
		timeline_handle produced = m_blocks->device().core->createTimeline(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<timeline_handle> device::create_timeline_with_result(const timeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_timeline(desc, error), error);
	}

	binary_semaphore_handle device::create_binary_semaphore(const binary_semaphore_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_binary_semaphore(desc, error);
	}

	binary_semaphore_handle device::create_binary_semaphore(const binary_semaphore_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eBinarySemaphore));
		binary_semaphore_handle produced = m_blocks->device().core->createBinarySemaphore(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<binary_semaphore_handle> device::create_binary_semaphore_with_result(const binary_semaphore_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_binary_semaphore(desc, error), error);
	}

	descriptor_arena device::create_descriptor_arena(const descriptor_arena_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_descriptor_arena(desc, error);
	}

	descriptor_arena device::create_descriptor_arena(const descriptor_arena_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->object_guard());
		void * impl		   = m_blocks->device().core->createDescriptorArena(m_impl, desc, &error);
		const auto * block = detail_rhi::checked_block<descriptor_arena_api>(impl, &error);
		settle(block, error);

		return block != nullptr ? detail_rhi::facade_builder::make_descriptor_arena(impl, block, m_blocks) : descriptor_arena{};
	}

	rhi::result<descriptor_arena> device::create_descriptor_arena_with_result(const descriptor_arena_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_descriptor_arena(desc, error), error);
	}

	command_pool device::create_command_pool(const command_pool_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_command_pool(desc, error);
	}

	command_pool device::create_command_pool(const command_pool_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->object_guard());
		void * impl		   = m_blocks->device().core->createCommandPool(m_impl, desc, &error);
		const auto * block = detail_rhi::checked_block<command_pool_api>(impl, &error);
		settle(block, error);

		return block != nullptr ? detail_rhi::facade_builder::make_command_pool(impl, block, m_blocks, desc.queueType) : command_pool{};
	}

	rhi::result<command_pool> device::create_command_pool_with_result(const command_pool_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_command_pool(desc, error), error);
	}

	rhi::swapchain device::create_swapchain(const swapchain_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return create_swapchain(desc, error);
	}

	rhi::swapchain device::create_swapchain(const swapchain_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().present == nullptr)
		{
			return decline<rhi::swapchain>(&error, NoPresent);
		}

		const std::scoped_lock guard(m_blocks->object_guard());
		void * impl		   = m_blocks->device().present->createSwapchain(m_impl, desc, &error);
		const auto * block = detail_rhi::checked_block<swapchain_api>(impl, &error);
		settle(block, error);

		return block != nullptr ? detail_rhi::facade_builder::make_swapchain(impl, block) : rhi::swapchain{};
	}

	rhi::result<rhi::swapchain> device::create_swapchain_with_result(const swapchain_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(create_swapchain(desc, error), error);
	}

	queue device::get_queue(queue_type type, std::uint32_t index) AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_queue(type, index, error);
	}

	queue device::get_queue(queue_type type, std::uint32_t index, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->object_guard());
		void * impl					= m_blocks->device().core->getQueue(m_impl, type, index, &error);
		const queue_blocks * blocks = detail_rhi::checked_queue(impl, &error) ? m_blocks->queue(impl) : nullptr;
		settle(blocks, error);

		return blocks != nullptr ? detail_rhi::facade_builder::make_queue(impl, blocks) : queue{};
	}

	rhi::result<queue> device::get_queue_with_result(queue_type type, std::uint32_t index) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(get_queue(type, index, error), error);
	}

	std::uint32_t device::get_queue_count(queue_type type) const AZO_NOEXCEPT
	{
		const device_caps & caps = m_blocks->device().core->getCaps(m_impl);
		switch (type)
		{
		case queue_type::eGraphics: return caps.graphicsQueueCount;
		case queue_type::eCompute:	return caps.computeQueueCount;
		case queue_type::eCopy:		return caps.copyQueueCount;
		}

		return 0;
	}

	mapped_memory device::map(buffer_handle buffer, const map_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return map(buffer, desc, error);
	}

	mapped_memory device::map(buffer_handle buffer, const map_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error				   = {};
		mapped_memory produced = m_blocks->device().core->map(m_impl, buffer, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<mapped_memory> device::map_with_result(buffer_handle buffer, const map_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(map(buffer, desc, error), error);
	}

	bool device::unmap(buffer_handle buffer) AZO_NOEXCEPT
	{
		return m_blocks->device().core->unmap(m_impl, buffer, nullptr);
	}

	bool device::unmap(buffer_handle buffer, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->device().core->unmap(m_impl, buffer, &error);
	}

	bool device::flush_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT
	{
		return m_blocks->device().core->flushMappedRange(m_impl, buffer, offset, size, nullptr);
	}

	bool device::flush_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->device().core->flushMappedRange(m_impl, buffer, offset, size, &error);
	}

	bool device::invalidate_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT
	{
		return m_blocks->device().core->invalidateMappedRange(m_impl, buffer, offset, size, nullptr);
	}

	bool device::invalidate_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->device().core->invalidateMappedRange(m_impl, buffer, offset, size, &error);
	}

	bool device::update_descriptors(std::span<const descriptor_write_buffer> writes) AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsBuffer(m_impl, writes, nullptr);
	}

	bool device::update_descriptors(std::span<const descriptor_write_buffer> writes, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsBuffer(m_impl, writes, &error);
	}

	bool device::update_descriptors(std::span<const descriptor_write_texture> writes) AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsTexture(m_impl, writes, nullptr);
	}

	bool device::update_descriptors(std::span<const descriptor_write_texture> writes, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsTexture(m_impl, writes, &error);
	}

	bool device::update_descriptors(std::span<const descriptor_write_sampler> writes) AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsSampler(m_impl, writes, nullptr);
	}

	bool device::update_descriptors(std::span<const descriptor_write_sampler> writes, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().core->updateDescriptorsSampler(m_impl, writes, &error);
	}

	bool device::update_descriptors(std::span<const descriptor_write_acceleration_structure> writes) AZO_NOEXCEPT
	{
		if (m_blocks->device().rayTracing == nullptr)
		{
			return decline<bool>(nullptr, NoRayTracing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().rayTracing->updateDescriptorsAccelerationStructure(m_impl, writes, nullptr);
	}

	bool device::update_descriptors(std::span<const descriptor_write_acceleration_structure> writes, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().rayTracing == nullptr)
		{
			return decline<bool>(&error, NoRayTracing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_blocks->device().rayTracing->updateDescriptorsAccelerationStructure(m_impl, writes, &error);
	}

	bool device::query_memory_budget(heap_type heap, memory_budget_info & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return query_memory_budget(heap, out, error);
	}

	bool device::query_memory_budget(heap_type heap, memory_budget_info & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().residency == nullptr)
		{
			return decline<bool>(&error, NoResidency);
		}

		bool answered = m_blocks->device().residency->queryMemoryBudget(m_impl, heap, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<memory_budget_info> device::query_memory_budget_with_result(heap_type heap) const AZO_NOEXCEPT
	{
		memory_budget_info out{};
		rhi::error error{};
		AZO_DISCARD(query_memory_budget(heap, out, error));

		return as_result(out, error);
	}

	bool device::set_residency_priority(std::span<const residency_priority_desc> priorities) AZO_NOEXCEPT
	{
		return m_blocks->device().residency != nullptr ? m_blocks->device().residency->setResidencyPriority(m_impl, priorities, nullptr)
													   : decline<bool>(nullptr, NoResidency);
	}

	bool device::set_residency_priority(std::span<const residency_priority_desc> priorities, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->device().residency != nullptr ? m_blocks->device().residency->setResidencyPriority(m_impl, priorities, &error)
													   : decline<bool>(&error, NoResidency);
	}

	bool device::calibrate_timestamp(queue_type queueType, timestamp_calibration & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return calibrate_timestamp(queueType, out, error);
	}

	bool device::calibrate_timestamp(queue_type queueType, timestamp_calibration & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().query == nullptr)
		{
			return decline<bool>(&error, NoQuery);
		}

		if (!detail_rhi::grants_calibration(m_blocks->caps(), &error))
		{
			return false;
		}

		bool answered = m_blocks->device().query->calibrateTimestamp(m_impl, queueType, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<timestamp_calibration> device::calibrate_timestamp_with_result(queue_type queueType) const AZO_NOEXCEPT
	{
		timestamp_calibration out{};
		rhi::error error{};
		AZO_DISCARD(calibrate_timestamp(queueType, out, error));

		return as_result(out, error);
	}

	const device_caps & device::get_caps() const AZO_NOEXCEPT
	{
		return m_blocks->caps();
	}

	format_support device::get_format_support(rhi::format format) const AZO_NOEXCEPT
	{
		format_support support = m_blocks->device().core->getFormatSupport(m_impl, format);

		if (!m_blocks->caps().supportsScaledBlit)
		{
			support.blitSrc = false;
			support.blitDst = false;
		}

		return detail_rhi::granted_format_support(m_blocks->caps(), support);
	}

	const adapter_info & device::get_adapter_info() const AZO_NOEXCEPT
	{
		return m_blocks->device().core->getAdapterInfo(m_impl);
	}

	bool device::get_texture_info(const texture_handle texture, texture_info & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_texture_info(texture, out, error);
	}

	bool device::get_texture_info(const texture_handle texture, texture_info & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().introspection == nullptr)
		{
			return decline<bool>(&error, NoIntrospection);
		}

		bool answered = m_blocks->device().introspection->getTextureInfo(m_impl, texture, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<texture_info> device::get_texture_info_with_result(const texture_handle texture) const AZO_NOEXCEPT
	{
		texture_info out{};
		rhi::error error{};
		AZO_DISCARD(get_texture_info(texture, out, error));

		return as_result(out, error);
	}

	bool device::get_buffer_info(const buffer_handle buffer, buffer_info & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_buffer_info(buffer, out, error);
	}

	bool device::get_buffer_info(const buffer_handle buffer, buffer_info & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		if (m_blocks->device().introspection == nullptr)
		{
			return decline<bool>(&error, NoIntrospection);
		}

		bool answered = m_blocks->device().introspection->getBufferInfo(m_impl, buffer, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<buffer_info> device::get_buffer_info_with_result(const buffer_handle buffer) const AZO_NOEXCEPT
	{
		buffer_info out{};
		rhi::error error{};
		AZO_DISCARD(get_buffer_info(buffer, out, error));

		return as_result(out, error);
	}

	validation_message_counts device::get_validation_message_counts() const AZO_NOEXCEPT
	{
		return m_blocks->device().core->getValidationMessageCounts(m_impl);
	}

	bool device::destroy(buffer_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eBuffer>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(texture_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eTexture>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(texture_view_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eTextureView>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(sampler_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eSampler>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(heap_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eHeap>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(descriptor_set_layout_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eDescriptorSetLayout>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(descriptor_set_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eDescriptorSet>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(pipeline_layout_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::ePipelineLayout>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(graphics_pipeline_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eGraphicsPipeline>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(compute_pipeline_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eComputePipeline>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(ray_tracing_pipeline_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eRayTracingPipeline>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(pipeline_cache_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::ePipelineCache>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(acceleration_structure_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eAccelerationStructure>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(query_pool_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eQueryPool>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(timeline_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eTimeline>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::destroy(binary_semaphore_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return destroy_resource<resource_type::eBinarySemaphore>(*this, *m_blocks, m_impl, handle, desc, error);
	}

	bool device::collect_garbage() AZO_NOEXCEPT
	{
		const core_device_api * core = m_blocks->device().core;

		azo::vector<memory_span> released;
		const bool collected = collect_every_kind(*m_blocks,
			nullptr,
			[&](const resource_type type, rhi::error * kindError) AZO_NOEXCEPT
			{
				m_blocks->tracker().take_all(type, released);
				return core->collectGarbage(m_impl, type, kindError);
			});

		free_spans(*this, m_blocks->allocator(), released);

		return collected;
	}

	bool device::collect_garbage(rhi::error & error) AZO_NOEXCEPT
	{
		error						 = {};
		const core_device_api * core = m_blocks->device().core;

		azo::vector<memory_span> released;
		const bool collected = collect_every_kind(*m_blocks,
			&error,
			[&](const resource_type type, rhi::error * kindError) AZO_NOEXCEPT
			{
				m_blocks->tracker().take_all(type, released);
				return core->collectGarbage(m_impl, type, kindError);
			});

		free_spans(*this, m_blocks->allocator(), released);

		return collected;
	}

	bool device::collect_garbage(timeline_handle timeline, std::uint64_t completedValue) AZO_NOEXCEPT
	{
		const core_device_api * core = m_blocks->device().core;

		azo::vector<memory_span> released;
		const bool collected = collect_every_kind(*m_blocks,
			nullptr,
			[&](const resource_type type, rhi::error * kindError) AZO_NOEXCEPT
			{
				m_blocks->tracker().take_releasable(type, timeline, completedValue, released);
				return core->collectGarbageTimeline(m_impl, type, timeline, completedValue, kindError);
			});

		free_spans(*this, m_blocks->allocator(), released);

		return collected;
	}

	bool device::collect_garbage(timeline_handle timeline, std::uint64_t completedValue, rhi::error & error) AZO_NOEXCEPT
	{
		error						 = {};
		const core_device_api * core = m_blocks->device().core;

		azo::vector<memory_span> released;
		const bool collected = collect_every_kind(*m_blocks,
			&error,
			[&](const resource_type type, rhi::error * kindError) AZO_NOEXCEPT
			{
				m_blocks->tracker().take_releasable(type, timeline, completedValue, released);
				return core->collectGarbageTimeline(m_impl, type, timeline, completedValue, kindError);
			});

		free_spans(*this, m_blocks->allocator(), released);

		return collected;
	}

	buffer_handle device::adoptBufferRaw(graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<buffer_handle>(error, NoAdoption);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.desc, error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));

		return m_blocks->device().adoption->adoptBuffer(m_impl, api, nativeImport, desc, error);
	}

	texture_handle device::adoptTextureRaw(graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<texture_handle>(error, NoAdoption);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.desc, error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));

		return m_blocks->device().adoption->adoptTexture(m_impl, api, nativeImport, desc, error);
	}

	bool device::getNativeBufferRaw(graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeBuffer(m_impl, api, buffer, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	bool device::getNativeTextureRaw(graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeTexture(m_impl, api, texture, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	bool device::export_buffer(buffer_handle buffer, external_handle_type type, external_handle & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return export_buffer(buffer, type, out, error);
	}

	bool device::export_buffer(buffer_handle buffer, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));
		bool exported = m_blocks->device().externalSharing->exportBuffer(m_impl, buffer, type, &out, &error);
		settle(exported, error);

		if (!exported)
		{
			out = {};
		}

		return exported;
	}

	rhi::result<external_handle> device::export_buffer_with_result(buffer_handle buffer, external_handle_type type) AZO_NOEXCEPT
	{
		external_handle out{};
		rhi::error error{};
		AZO_DISCARD(export_buffer(buffer, type, out, error));

		return as_result(out, error);
	}

	bool device::export_heap(heap_handle heap, external_handle_type type, external_handle & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return export_heap(heap, type, out, error);
	}

	bool device::export_heap(heap_handle heap, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eHeap));
		bool exported = m_blocks->device().externalSharing->exportHeap(m_impl, heap, type, &out, &error);
		settle(exported, error);

		if (!exported)
		{
			out = {};
		}

		return exported;
	}

	rhi::result<external_handle> device::export_heap_with_result(heap_handle heap, external_handle_type type) AZO_NOEXCEPT
	{
		external_handle out{};
		rhi::error error{};
		AZO_DISCARD(export_heap(heap, type, out, error));

		return as_result(out, error);
	}

	bool device::export_texture(texture_handle texture, external_handle_type type, external_handle & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return export_texture(texture, type, out, error);
	}

	bool device::export_texture(texture_handle texture, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));
		bool exported = m_blocks->device().externalSharing->exportTexture(m_impl, texture, type, &out, &error);
		settle(exported, error);

		if (!exported)
		{
			out = {};
		}

		return exported;
	}

	rhi::result<external_handle> device::export_texture_with_result(texture_handle texture, external_handle_type type) AZO_NOEXCEPT
	{
		external_handle out{};
		rhi::error error{};
		AZO_DISCARD(export_texture(texture, type, out, error));

		return as_result(out, error);
	}

	bool device::export_timeline(timeline_handle timeline, external_handle_type type, external_handle & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return export_timeline(timeline, type, out, error);
	}

	bool device::export_timeline(timeline_handle timeline, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTimeline));
		bool exported = m_blocks->device().externalSharing->exportTimeline(m_impl, timeline, type, &out, &error);
		settle(exported, error);

		if (!exported)
		{
			out = {};
		}

		return exported;
	}

	rhi::result<external_handle> device::export_timeline_with_result(timeline_handle timeline, external_handle_type type) AZO_NOEXCEPT
	{
		external_handle out{};
		rhi::error error{};
		AZO_DISCARD(export_timeline(timeline, type, out, error));

		return as_result(out, error);
	}

	bool device::export_binary_semaphore(binary_semaphore_handle semaphore, external_handle_type type, external_handle & out) AZO_NOEXCEPT
	{
		rhi::error error{};

		return export_binary_semaphore(semaphore, type, out, error);
	}

	bool device::export_binary_semaphore(binary_semaphore_handle semaphore, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBinarySemaphore));
		bool exported = m_blocks->device().externalSharing->exportBinarySemaphore(m_impl, semaphore, type, &out, &error);
		settle(exported, error);

		if (!exported)
		{
			out = {};
		}

		return exported;
	}

	rhi::result<external_handle> device::export_binary_semaphore_with_result(binary_semaphore_handle semaphore, external_handle_type type) AZO_NOEXCEPT
	{
		external_handle out{};
		rhi::error error{};
		AZO_DISCARD(export_binary_semaphore(semaphore, type, out, error));

		return as_result(out, error);
	}

	buffer_handle device::import_buffer(const external_buffer_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return import_buffer(desc, error);
	}

	buffer_handle device::import_buffer(const external_buffer_import_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<buffer_handle>(&error, NoExternalSharing);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBuffer));
		buffer_handle produced = m_blocks->device().externalSharing->importBuffer(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<buffer_handle> device::import_buffer_with_result(const external_buffer_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(import_buffer(desc, error), error);
	}

	heap_handle device::import_heap(const external_heap_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return import_heap(desc, error);
	}

	heap_handle device::import_heap(const external_heap_import_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<heap_handle>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eHeap));
		heap_handle produced = m_blocks->device().externalSharing->importHeap(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<heap_handle> device::import_heap_with_result(const external_heap_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(import_heap(desc, error), error);
	}

	texture_handle device::import_texture(const external_texture_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return import_texture(desc, error);
	}

	texture_handle device::import_texture(const external_texture_import_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<texture_handle>(&error, NoExternalSharing);
		}

		if (!detail_rhi::grants(m_blocks->caps(), desc.desc, &error))
		{
			return {};
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTexture));
		texture_handle produced = m_blocks->device().externalSharing->importTexture(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<texture_handle> device::import_texture_with_result(const external_texture_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(import_texture(desc, error), error);
	}

	timeline_handle device::import_timeline(const external_timeline_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return import_timeline(desc, error);
	}

	timeline_handle device::import_timeline(const external_timeline_import_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<timeline_handle>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTimeline));
		timeline_handle produced = m_blocks->device().externalSharing->importTimeline(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<timeline_handle> device::import_timeline_with_result(const external_timeline_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(import_timeline(desc, error), error);
	}

	binary_semaphore_handle device::import_binary_semaphore(const external_binary_semaphore_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return import_binary_semaphore(desc, error);
	}

	binary_semaphore_handle device::import_binary_semaphore(const external_binary_semaphore_import_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<binary_semaphore_handle>(&error, NoExternalSharing);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBinarySemaphore));
		binary_semaphore_handle produced = m_blocks->device().externalSharing->importBinarySemaphore(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<binary_semaphore_handle> device::import_binary_semaphore_with_result(const external_binary_semaphore_import_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(import_binary_semaphore(desc, error), error);
	}

	bool device::close_exported_handle(const external_handle & handle) AZO_NOEXCEPT
	{
		rhi::error error{};

		return close_exported_handle(handle, error);
	}

	bool device::close_exported_handle(const external_handle & handle, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->device().externalSharing == nullptr)
		{
			return decline<bool>(&error, NoExternalSharing);
		}

		bool closed = m_blocks->device().externalSharing->closeExportedHandle(m_impl, handle, &error);
		settle(closed, error);

		return closed;
	}

	texture_view_handle device::adoptTextureViewRaw(
		graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<texture_view_handle>(error, NoAdoption);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTextureView));

		return m_blocks->device().adoption->adoptTextureView(m_impl, api, nativeImport, desc, error);
	}

	sampler_handle device::adoptSamplerRaw(graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<sampler_handle>(error, NoAdoption);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eSampler));

		return m_blocks->device().adoption->adoptSampler(m_impl, api, nativeImport, desc, error);
	}

	bool device::getNativeTextureViewRaw(graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeTextureView(m_impl, api, view, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	bool device::getNativeSamplerRaw(graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeSampler(m_impl, api, sampler, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	timeline_handle device::adoptTimelineRaw(graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<timeline_handle>(error, NoAdoption);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eTimeline));

		return m_blocks->device().adoption->adoptTimeline(m_impl, api, nativeImport, desc, error);
	}

	binary_semaphore_handle device::adoptBinarySemaphoreRaw(
		graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (m_blocks->device().adoption == nullptr)
		{
			return decline<binary_semaphore_handle>(error, NoAdoption);
		}

		const std::scoped_lock guard(m_blocks->guard(resource_type::eBinarySemaphore));

		return m_blocks->device().adoption->adoptBinarySemaphore(m_impl, api, nativeImport, desc, error);
	}

	bool device::getNativeTimelineRaw(graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeTimeline(m_impl, api, timeline, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	bool device::getNativeBinarySemaphoreRaw(graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->device().adoption != nullptr ? m_blocks->device().adoption->getNativeBinarySemaphore(m_impl, api, semaphore, outNativeImport, error)
													  : decline<bool>(error, NoAdoption);
	}

	queue_type queue::get_type() const AZO_NOEXCEPT
	{
		return m_blocks->core->getType(m_impl);
	}

	bool queue::submit(const submit_desc & desc) AZO_NOEXCEPT
	{
		const bool submitted = m_blocks->core->submit(m_impl, desc, nullptr);
		release_completed(*m_blocks);

		return submitted;
	}

	bool queue::submit(const submit_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		const bool submitted = m_blocks->core->submit(m_impl, desc, &error);
		release_completed(*m_blocks);

		return submitted;
	}

	bool queue::wait_idle() AZO_NOEXCEPT
	{
		return m_blocks->core->waitIdle(m_impl, nullptr);
	}

	bool queue::wait_idle(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->core->waitIdle(m_impl, &error);
	}

	bool queue::wait(timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds) AZO_NOEXCEPT
	{
		return m_blocks->core->wait(m_impl, timeline, value, timeoutNanoseconds, nullptr);
	}

	bool queue::wait(timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->core->wait(m_impl, timeline, value, timeoutNanoseconds, &error);
	}

	bool queue::signal(timeline_handle timeline, std::uint64_t value) AZO_NOEXCEPT
	{
		return m_blocks->core->signal(m_impl, timeline, value, nullptr);
	}

	bool queue::signal(timeline_handle timeline, std::uint64_t value, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->core->signal(m_impl, timeline, value, &error);
	}

	bool queue::bind_sparse(const sparse_bind_desc & desc) AZO_NOEXCEPT
	{
		return m_blocks->sparse != nullptr ? m_blocks->sparse->bindSparse(m_impl, desc, nullptr) : decline<bool>(nullptr, NoSparse);
	}

	bool queue::bind_sparse(const sparse_bind_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->sparse != nullptr ? m_blocks->sparse->bindSparse(m_impl, desc, &error) : decline<bool>(&error, NoSparse);
	}

	bool queue::begin_debug_label(const char * name, std::uint32_t color) AZO_NOEXCEPT
	{
		return m_blocks->core->beginDebugLabel(m_impl, name, color, nullptr);
	}

	bool queue::begin_debug_label(const char * name, std::uint32_t color, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->core->beginDebugLabel(m_impl, name, color, &error);
	}

	bool queue::end_debug_label() AZO_NOEXCEPT
	{
		return m_blocks->core->endDebugLabel(m_impl, nullptr);
	}

	bool queue::end_debug_label(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->core->endDebugLabel(m_impl, &error);
	}

	bool queue::get_completed_value(timeline_handle timeline, std::uint64_t & out) const AZO_NOEXCEPT
	{
		rhi::error error{};

		return get_completed_value(timeline, out, error);
	}

	bool queue::get_completed_value(timeline_handle timeline, std::uint64_t & out, rhi::error & error) const AZO_NOEXCEPT
	{
		out	  = 0;
		error = {};

		bool answered = m_blocks->core->getCompletedValue(m_impl, timeline, &out, &error);
		settle(answered, error);
		if (!answered)
		{
			out = {};
		}

		return answered;
	}

	rhi::result<std::uint64_t> queue::get_completed_value_with_result(timeline_handle timeline) const AZO_NOEXCEPT
	{
		std::uint64_t out = 0;
		rhi::error error{};
		AZO_DISCARD(get_completed_value(timeline, out, error));

		return as_result(out, error);
	}

	command_list command_pool::allocate(const char * debugName) AZO_NOEXCEPT
	{
		rhi::error error{};

		return allocate(debugName, error);
	}

	command_list command_pool::allocate(const char * debugName, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->object_guard());
		void * impl = m_dispatch->core->allocate(m_impl, debugName, &error);
		const command_list_blocks * blocks = detail_rhi::checked_command_list(impl, &error) ? m_blocks->command_list(impl, m_dispatch->queueType) : nullptr;
		settle(blocks, error);

		return blocks != nullptr ? detail_rhi::facade_builder::make_command_list(impl, blocks) : command_list{};
	}

	rhi::result<command_list> command_pool::allocate_with_result(const char * debugName) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(allocate(debugName, error), error);
	}

	bool command_pool::reset(retire_point safeAfter) AZO_NOEXCEPT
	{
		return m_dispatch->core->reset(m_impl, safeAfter, nullptr);
	}

	bool command_pool::reset(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_dispatch->core->reset(m_impl, safeAfter, &error);
	}

	queue_type command_list::queue_type() const AZO_NOEXCEPT
	{
		return m_blocks->queueType;
	}

	bool command_list::begin() AZO_NOEXCEPT
	{
		return m_blocks->render->begin(m_impl, nullptr);
	}

	bool command_list::begin(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->begin(m_impl, &error);
	}

	bool command_list::end() AZO_NOEXCEPT
	{
		return m_blocks->render->end(m_impl, nullptr);
	}

	bool command_list::end(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->end(m_impl, &error);
	}

	bool command_list::barriers(const barrier_batch & barriers) AZO_NOEXCEPT
	{
		return m_blocks->render->barriers(m_impl, barriers, nullptr);
	}

	bool command_list::barriers(const barrier_batch & barriers, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->barriers(m_impl, barriers, &error);
	}

	bool command_list::transition(const texture_handle texture, const flags<resource_use> fromUse, const flags<resource_use> toUse) AZO_NOEXCEPT
	{
		rhi::error ignored{};

		return transition(texture, fromUse, toUse, ignored);
	}

	bool command_list::transition(const texture_handle texture, const flags<resource_use> fromUse, const flags<resource_use> toUse, rhi::error & error) AZO_NOEXCEPT
	{
		const azo::array textures
		{
			texture_barrier{
				.texture = texture,
				.before	 = { .use = fromUse },
				.after	 = { .use = toUse },
				.range	 = {
					.aspects	= AllAspects,
					.mipCount	= AllMips,
					.layerCount = AllLayers,
				},
			},
		};

		return barriers(barrier_batch{ .textures = textures }, error);
	}

	bool command_list::transition(const buffer_handle buffer, const flags<resource_use> fromUse, const flags<resource_use> toUse) AZO_NOEXCEPT
	{
		rhi::error ignored{};

		return transition(buffer, fromUse, toUse, ignored);
	}

	bool command_list::transition(const buffer_handle buffer, const flags<resource_use> fromUse, const flags<resource_use> toUse, rhi::error & error) AZO_NOEXCEPT
	{
		const azo::array buffers
		{
			buffer_barrier{
				.buffer = buffer,
				.before = { .use = fromUse },
				.after	= { .use = toUse },
			},
		};

		return barriers(barrier_batch{ .buffers = buffers }, error);
	}

	bool command_list::alias_barriers(std::span<const alias_barrier> barriers) AZO_NOEXCEPT
	{
		return m_blocks->aliasing != nullptr ? m_blocks->aliasing->aliasBarriers(m_impl, barriers, nullptr) : decline<bool>(nullptr, NoAliasing);
	}

	bool command_list::alias_barriers(std::span<const alias_barrier> barriers, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->aliasing != nullptr ? m_blocks->aliasing->aliasBarriers(m_impl, barriers, &error) : decline<bool>(&error, NoAliasing);
	}

	bool command_list::begin_rendering(const begin_rendering_desc & desc) AZO_NOEXCEPT
	{
		return beginRendering(desc, nullptr);
	}

	bool command_list::begin_rendering(const begin_rendering_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return beginRendering(desc, &error);
	}

	bool command_list::beginRendering(const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
#ifdef AZOTH_RHI_ENABLE_PROFILING
		if (auto * profiler = get_profiler(); profiler != nullptr && desc.timestamps == nullptr)
		{
			rendering_timestamp_writes writes{};
			if (profiler->prepare_rendering_timestamps(*this, writes))
			{
				auto measured		= desc;
				measured.timestamps = &writes;
				const bool success	= detail_rhi::grants(*m_blocks->caps, measured, error) && m_blocks->render->beginRendering(m_impl, measured, error);
				profiler->begin_rendering_result(*this, success);
				return success;
			}
		}
#endif

		return detail_rhi::grants(*m_blocks->caps, desc, error) && m_blocks->render->beginRendering(m_impl, desc, error);
	}

	bool command_list::setPassTimestamps(const rendering_timestamp_writes * writes, bool * sampled) AZO_NOEXCEPT
	{
		if (sampled != nullptr)
		{
			*sampled = false;
		}

		return m_impl != nullptr && m_blocks->passTimestamps != nullptr && m_blocks->passTimestamps->setPassTimestamps(m_impl, writes, sampled, nullptr);
	}

	bool profiler::set_pass_timestamps(command_list & list, const rendering_timestamp_writes * writes, bool * sampled) AZO_NOEXCEPT
	{
		return list.setPassTimestamps(writes, sampled);
	}

	void command_list::pushProfileZone(void * context, const void * location) AZO_NOEXCEPT
	{
		if (m_impl != nullptr && m_blocks->profileZones != nullptr)
		{
			m_blocks->profileZones->pushProfileZone(m_impl, context, location);
		}
	}

	void command_list::popProfileZone() AZO_NOEXCEPT
	{
		if (m_impl != nullptr && m_blocks->profileZones != nullptr)
		{
			m_blocks->profileZones->popProfileZone(m_impl);
		}
	}

	void profiler::push_profile_zone(command_list & list, void * context, const void * location) AZO_NOEXCEPT
	{
		list.pushProfileZone(context, location);
	}

	void profiler::pop_profile_zone(command_list & list) AZO_NOEXCEPT
	{
		list.popProfileZone();
	}

	bool command_list::end_rendering() AZO_NOEXCEPT
	{
		return endRendering(nullptr);
	}

	bool command_list::end_rendering(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return endRendering(&error);
	}

	bool command_list::endRendering(rhi::error * error) AZO_NOEXCEPT
	{
		const bool success = m_blocks->render->endRendering(m_impl, error);
#ifdef AZOTH_RHI_ENABLE_PROFILING
		if (auto * profiler = get_profiler(); profiler != nullptr)
		{
			profiler->end_rendering_result(*this, success);
		}
#endif

		return success;
	}

	bool command_list::set_graphics_pipeline(graphics_pipeline_handle pipeline) AZO_NOEXCEPT
	{
		return m_blocks->render->setGraphicsPipeline(m_impl, pipeline, nullptr);
	}

	bool command_list::set_graphics_pipeline(graphics_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setGraphicsPipeline(m_impl, pipeline, &error);
	}

	bool command_list::set_compute_pipeline(compute_pipeline_handle pipeline) AZO_NOEXCEPT
	{
		return m_blocks->render->setComputePipeline(m_impl, pipeline, nullptr);
	}

	bool command_list::set_compute_pipeline(compute_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setComputePipeline(m_impl, pipeline, &error);
	}

	bool command_list::set_ray_tracing_pipeline(ray_tracing_pipeline_handle pipeline) AZO_NOEXCEPT
	{
		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->setRayTracingPipeline(m_impl, pipeline, nullptr)
											   : decline<bool>(nullptr, NoRayTracingCommand);
	}

	bool command_list::set_ray_tracing_pipeline(ray_tracing_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->setRayTracingPipeline(m_impl, pipeline, &error)
											   : decline<bool>(&error, NoRayTracingCommand);
	}

	bool command_list::bind_descriptor_set(
		pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set, std::span<const dynamic_descriptor_offset> dynamicOffsets) AZO_NOEXCEPT
	{
		return m_blocks->render->bindDescriptorSet(m_impl, layout, setIndex, set, dynamicOffsets, nullptr);
	}

	bool command_list::bind_descriptor_set(pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->bindDescriptorSet(m_impl, layout, setIndex, set, dynamicOffsets, &error);
	}

	bool command_list::push_constants(
		pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size, const void * data) AZO_NOEXCEPT
	{
		return m_blocks->render->pushConstants(m_impl, layout, stages, offset, size, data, nullptr);
	}

	bool command_list::push_constants(
		pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size, const void * data, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->pushConstants(m_impl, layout, stages, offset, size, data, &error);
	}

	bool command_list::set_viewport(const rhi::viewport & viewport) AZO_NOEXCEPT
	{
		return m_blocks->render->setViewport(m_impl, viewport, nullptr);
	}

	bool command_list::set_viewport(const rhi::viewport & viewport, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setViewport(m_impl, viewport, &error);
	}

	bool command_list::set_scissor(const rect_2d & scissor) AZO_NOEXCEPT
	{
		return m_blocks->render->setScissor(m_impl, scissor, nullptr);
	}

	bool command_list::set_scissor(const rect_2d & scissor, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setScissor(m_impl, scissor, &error);
	}

	bool command_list::set_blend_constants(float r, float g, float b, float a) AZO_NOEXCEPT
	{
		return m_blocks->render->setBlendConstants(m_impl, r, g, b, a, nullptr);
	}

	bool command_list::set_blend_constants(float r, float g, float b, float a, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setBlendConstants(m_impl, r, g, b, a, &error);
	}

	bool command_list::set_stencil_reference(std::uint32_t reference) AZO_NOEXCEPT
	{
		return m_blocks->render->setStencilReference(m_impl, reference, nullptr);
	}

	bool command_list::set_stencil_reference(std::uint32_t reference, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setStencilReference(m_impl, reference, &error);
	}

	bool command_list::set_depth_bias(float constantFactor, float clamp, float slopeFactor) AZO_NOEXCEPT
	{
		return m_blocks->render->setDepthBias(m_impl, constantFactor, clamp, slopeFactor, nullptr);
	}

	bool command_list::set_depth_bias(float constantFactor, float clamp, float slopeFactor, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setDepthBias(m_impl, constantFactor, clamp, slopeFactor, &error);
	}

	bool command_list::set_vertex_buffer(std::uint32_t slot, buffer_handle buffer, std::uint64_t offset) AZO_NOEXCEPT
	{
		return m_blocks->render->setVertexBuffer(m_impl, slot, buffer, offset, nullptr);
	}

	bool command_list::set_vertex_buffer(std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setVertexBuffer(m_impl, slot, buffer, offset, &error);
	}

	bool command_list::set_index_buffer(buffer_handle buffer, std::uint64_t offset, bool index32) AZO_NOEXCEPT
	{
		return m_blocks->render->setIndexBuffer(m_impl, buffer, offset, index32, nullptr);
	}

	bool command_list::set_index_buffer(buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->setIndexBuffer(m_impl, buffer, offset, index32, &error);
	}

	bool command_list::draw(std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance) AZO_NOEXCEPT
	{
		return m_blocks->render->draw(m_impl, vertexCount, instanceCount, firstVertex, firstInstance, nullptr);
	}

	bool command_list::draw(
		std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->draw(m_impl, vertexCount, instanceCount, firstVertex, firstInstance, &error);
	}

	bool command_list::draw_indexed(
		std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset, std::uint32_t firstInstance) AZO_NOEXCEPT
	{
		return m_blocks->render->drawIndexed(m_impl, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance, nullptr);
	}

	bool command_list::draw_indexed(std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->drawIndexed(m_impl, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance, &error);
	}

	bool command_list::draw_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride) AZO_NOEXCEPT
	{
		return m_blocks->indirect != nullptr ? m_blocks->indirect->drawIndirect(m_impl, args, offset, drawCount, stride, nullptr)
											 : decline<bool>(nullptr, NoIndirect);
	}

	bool command_list::draw_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->indirect != nullptr ? m_blocks->indirect->drawIndirect(m_impl, args, offset, drawCount, stride, &error)
											 : decline<bool>(&error, NoIndirect);
	}

	bool command_list::draw_indexed_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride) AZO_NOEXCEPT
	{
		return m_blocks->indirect != nullptr ? m_blocks->indirect->drawIndexedIndirect(m_impl, args, offset, drawCount, stride, nullptr)
											 : decline<bool>(nullptr, NoIndirect);
	}

	bool command_list::draw_indexed_indirect(
		buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->indirect != nullptr ? m_blocks->indirect->drawIndexedIndirect(m_impl, args, offset, drawCount, stride, &error)
											 : decline<bool>(&error, NoIndirect);
	}

	bool command_list::draw_indirect_count(
		buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset, std::uint32_t maxDrawCount, std::uint32_t stride) AZO_NOEXCEPT
	{
		return m_blocks->indirectCount != nullptr
				   ? m_blocks->indirectCount->drawIndirectCount(m_impl, args, argsOffset, count, countOffset, maxDrawCount, stride, nullptr)
				   : decline<bool>(nullptr, NoIndirectCount);
	}

	bool command_list::draw_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->indirectCount != nullptr
				   ? m_blocks->indirectCount->drawIndirectCount(m_impl, args, argsOffset, count, countOffset, maxDrawCount, stride, &error)
				   : decline<bool>(&error, NoIndirectCount);
	}

	bool command_list::draw_indexed_indirect_count(
		buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset, std::uint32_t maxDrawCount, std::uint32_t stride) AZO_NOEXCEPT
	{
		return m_blocks->indirectCount != nullptr
				   ? m_blocks->indirectCount->drawIndexedIndirectCount(m_impl, args, argsOffset, count, countOffset, maxDrawCount, stride, nullptr)
				   : decline<bool>(nullptr, NoIndirectCount);
	}

	bool command_list::draw_indexed_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->indirectCount != nullptr
				   ? m_blocks->indirectCount->drawIndexedIndirectCount(m_impl, args, argsOffset, count, countOffset, maxDrawCount, stride, &error)
				   : decline<bool>(&error, NoIndirectCount);
	}

	bool command_list::dispatch(std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ) AZO_NOEXCEPT
	{
		return m_blocks->render->dispatch(m_impl, groupCountX, groupCountY, groupCountZ, nullptr);
	}

	bool command_list::dispatch(std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->dispatch(m_impl, groupCountX, groupCountY, groupCountZ, &error);
	}

	bool command_list::dispatch_indirect(buffer_handle args, std::uint64_t offset) AZO_NOEXCEPT
	{
		return m_blocks->indirect != nullptr ? m_blocks->indirect->dispatchIndirect(m_impl, args, offset, nullptr) : decline<bool>(nullptr, NoIndirect);
	}

	bool command_list::dispatch_indirect(buffer_handle args, std::uint64_t offset, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->indirect != nullptr ? m_blocks->indirect->dispatchIndirect(m_impl, args, offset, &error) : decline<bool>(&error, NoIndirect);
	}

	bool command_list::build_acceleration_structures(std::span<const acceleration_structure_build_desc> builds) AZO_NOEXCEPT
	{
		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->buildAccelerationStructures(m_impl, builds, nullptr)
											   : decline<bool>(nullptr, NoRayTracingCommand);
	}

	bool command_list::build_acceleration_structures(std::span<const acceleration_structure_build_desc> builds, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->buildAccelerationStructures(m_impl, builds, &error)
											   : decline<bool>(&error, NoRayTracingCommand);
	}

	bool command_list::copy_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src) AZO_NOEXCEPT
	{
		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->copyAccelerationStructure(m_impl, dst, src, nullptr)
											   : decline<bool>(nullptr, NoRayTracingCommand);
	}

	bool command_list::copy_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->copyAccelerationStructure(m_impl, dst, src, &error)
											   : decline<bool>(&error, NoRayTracingCommand);
	}

	bool command_list::compact_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src) AZO_NOEXCEPT
	{
		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->compactAccelerationStructure(m_impl, dst, src, nullptr)
											   : decline<bool>(nullptr, NoRayTracingCommand);
	}

	bool command_list::compact_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->compactAccelerationStructure(m_impl, dst, src, &error)
											   : decline<bool>(&error, NoRayTracingCommand);
	}

	bool command_list::trace_rays(const shader_binding_table_desc & sbt, std::uint32_t width, std::uint32_t height, std::uint32_t depth) AZO_NOEXCEPT
	{
		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->traceRays(m_impl, sbt, width, height, depth, nullptr)
											   : decline<bool>(nullptr, NoRayTracingCommand);
	}

	bool command_list::trace_rays(
		const shader_binding_table_desc & sbt, std::uint32_t width, std::uint32_t height, std::uint32_t depth, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->rayTracing != nullptr ? m_blocks->rayTracing->traceRays(m_impl, sbt, width, height, depth, &error)
											   : decline<bool>(&error, NoRayTracingCommand);
	}

	bool command_list::copy_buffer(buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size) AZO_NOEXCEPT
	{
		return m_blocks->render->copyBuffer(m_impl, dst, dstOffset, src, srcOffset, size, nullptr);
	}

	bool command_list::copy_buffer(
		buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->copyBuffer(m_impl, dst, dstOffset, src, srcOffset, size, &error);
	}

	bool command_list::copy_buffer_to_texture(texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions) AZO_NOEXCEPT
	{
		return m_blocks->render->copyBufferToTexture(m_impl, dst, src, regions, nullptr);
	}

	bool command_list::copy_buffer_to_texture(texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->copyBufferToTexture(m_impl, dst, src, regions, &error);
	}

	bool command_list::copy_texture_to_buffer(buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions) AZO_NOEXCEPT
	{
		return m_blocks->render->copyTextureToBuffer(m_impl, dst, src, regions, nullptr);
	}

	bool command_list::copy_texture_to_buffer(buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->copyTextureToBuffer(m_impl, dst, src, regions, &error);
	}

	bool command_list::copy_texture(texture_handle dst, texture_handle src, std::span<const texture_copy> regions) AZO_NOEXCEPT
	{
		return m_blocks->render->copyTexture(m_impl, dst, src, regions, nullptr);
	}

	bool command_list::copy_texture(texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->copyTexture(m_impl, dst, src, regions, &error);
	}

	bool command_list::clear_buffer(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value) AZO_NOEXCEPT
	{
		return m_blocks->render->clearBuffer(m_impl, buffer, offset, size, value, nullptr);
	}

	bool command_list::clear_buffer(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->clearBuffer(m_impl, buffer, offset, size, value, &error);
	}

	bool command_list::clear_texture(texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges) AZO_NOEXCEPT
	{
		return m_blocks->render->clearTexture(m_impl, texture, color, ranges, nullptr);
	}

	bool command_list::clear_texture(
		texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->clearTexture(m_impl, texture, color, ranges, &error);
	}

	bool command_list::resolve_texture(texture_handle dst, texture_handle src, std::span<const texture_resolve> regions) AZO_NOEXCEPT
	{
		return m_blocks->render->resolveTexture(m_impl, dst, src, regions, nullptr);
	}

	bool command_list::resolve_texture(texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->resolveTexture(m_impl, dst, src, regions, &error);
	}

	bool command_list::blit(texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter) AZO_NOEXCEPT
	{
		return m_blocks->render->blit(m_impl, dst, src, regions, filter, nullptr);
	}

	bool command_list::blit(texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->blit(m_impl, dst, src, regions, filter, &error);
	}

	bool command_list::generate_mips(texture_handle texture) AZO_NOEXCEPT
	{
		return m_blocks->render->generateMips(m_impl, texture, nullptr);
	}

	bool command_list::generate_mips(texture_handle texture, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->generateMips(m_impl, texture, &error);
	}

	bool command_list::reset_query_pool(query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount) AZO_NOEXCEPT
	{
		return m_blocks->query != nullptr ? m_blocks->query->resetQueryPool(m_impl, pool, firstQuery, queryCount, nullptr)
										  : decline<bool>(nullptr, NoQueryCommand);
	}

	bool command_list::reset_query_pool(query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->query != nullptr ? m_blocks->query->resetQueryPool(m_impl, pool, firstQuery, queryCount, &error)
										  : decline<bool>(&error, NoQueryCommand);
	}

	bool command_list::write_timestamp(query_pool_handle pool, std::uint32_t query, flags<stage> stage) AZO_NOEXCEPT
	{
		if (m_blocks->query == nullptr)
		{
			return decline<bool>(nullptr, NoQueryCommand);
		}

		return detail_rhi::grants(*m_blocks->caps, device_feature::eTimestampQueries, nullptr) &&
			   m_blocks->query->writeTimestamp(m_impl, pool, query, stage, nullptr);
	}

	bool command_list::write_timestamp(query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		if (m_blocks->query == nullptr)
		{
			return decline<bool>(&error, NoQueryCommand);
		}

		return detail_rhi::grants(*m_blocks->caps, device_feature::eTimestampQueries, &error) &&
			   m_blocks->query->writeTimestamp(m_impl, pool, query, stage, &error);
	}

	bool command_list::begin_query(query_pool_handle pool, std::uint32_t query) AZO_NOEXCEPT
	{
		return m_blocks->query != nullptr ? m_blocks->query->beginQuery(m_impl, pool, query, nullptr) : decline<bool>(nullptr, NoQueryCommand);
	}

	bool command_list::begin_query(query_pool_handle pool, std::uint32_t query, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->query != nullptr ? m_blocks->query->beginQuery(m_impl, pool, query, &error) : decline<bool>(&error, NoQueryCommand);
	}

	bool command_list::end_query(query_pool_handle pool, std::uint32_t query) AZO_NOEXCEPT
	{
		return m_blocks->query != nullptr ? m_blocks->query->endQuery(m_impl, pool, query, nullptr) : decline<bool>(nullptr, NoQueryCommand);
	}

	bool command_list::end_query(query_pool_handle pool, std::uint32_t query, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->query != nullptr ? m_blocks->query->endQuery(m_impl, pool, query, &error) : decline<bool>(&error, NoQueryCommand);
	}

	bool command_list::resolve_query_data(
		query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst, std::uint64_t dstOffset) AZO_NOEXCEPT
	{
		return m_blocks->query != nullptr ? m_blocks->query->resolveQueryData(m_impl, pool, firstQuery, queryCount, dst, dstOffset, nullptr)
										  : decline<bool>(nullptr, NoQueryCommand);
	}

	bool command_list::resolve_query_data(
		query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst, std::uint64_t dstOffset, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->query != nullptr ? m_blocks->query->resolveQueryData(m_impl, pool, firstQuery, queryCount, dst, dstOffset, &error)
										  : decline<bool>(&error, NoQueryCommand);
	}

	bool command_list::begin_debug_label(const char * name, std::uint32_t color) AZO_NOEXCEPT
	{
		return m_blocks->render->beginDebugLabel(m_impl, name, color, nullptr);
	}

	bool command_list::begin_debug_label(const char * name, std::uint32_t color, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->beginDebugLabel(m_impl, name, color, &error);
	}

	bool command_list::end_debug_label() AZO_NOEXCEPT
	{
		return m_blocks->render->endDebugLabel(m_impl, nullptr);
	}

	bool command_list::end_debug_label(rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_blocks->render->endDebugLabel(m_impl, &error);
	}

	bool command_list::beginNativeMutation(graphics_api_id api, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->nativeEscape != nullptr ? m_blocks->nativeEscape->beginNativeMutation(m_impl, api, desc, error) : decline<bool>(error, NoNativeEscape);
	}

	bool command_list::endNativeMutation(const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return m_blocks->nativeEscape != nullptr ? m_blocks->nativeEscape->endNativeMutation(m_impl, desc, error) : decline<bool>(error, NoNativeEscape);
	}

	acquire_result swapchain::acquire_next_image(std::uint64_t timeoutNanoseconds) AZO_NOEXCEPT
	{
		rhi::error error{};

		return acquire_next_image(timeoutNanoseconds, error);
	}

	acquire_result swapchain::acquire_next_image(std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT
	{
		error					= {};
		acquire_result produced = m_dispatch->acquireNextImage(m_impl, timeoutNanoseconds, &error);
		settle(produced, error);

		if (produced.status == swapchain_status::eOk || produced.status == swapchain_status::eSuboptimal)
		{
			produced.texture		= m_dispatch->getBackBuffer(m_impl, produced.imageIndex);
			produced.view			= m_dispatch->getBackBufferView(m_impl, produced.imageIndex);
			produced.renderFinished = m_dispatch->getPerImagePresentSemaphore(m_impl, produced.imageIndex);
		}

		return produced;
	}

	rhi::result<acquire_result> swapchain::acquire_next_image_with_result(std::uint64_t timeoutNanoseconds) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(acquire_next_image(timeoutNanoseconds, error), error);
	}

	present_result swapchain::present(rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished) AZO_NOEXCEPT
	{
		rhi::error error{};

		return present(queue, imageIndex, renderFinished, error);
	}

	present_result swapchain::present(rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, rhi::error & error) AZO_NOEXCEPT
	{
		error					= {};
		present_result produced = m_dispatch->present(m_impl, imageIndex, renderFinished, detail_rhi::facade_builder::impl_of(queue), &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<present_result> swapchain::present_with_result(rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(present(queue, imageIndex, renderFinished, error), error);
	}

	texture_handle swapchain::get_back_buffer(std::uint32_t imageIndex) const AZO_NOEXCEPT
	{
		return m_dispatch->getBackBuffer(m_impl, imageIndex);
	}

	texture_view_handle swapchain::get_back_buffer_view(std::uint32_t imageIndex) const AZO_NOEXCEPT
	{
		return m_dispatch->getBackBufferView(m_impl, imageIndex);
	}

	binary_semaphore_handle swapchain::get_per_image_present_semaphore(std::uint32_t imageIndex) const AZO_NOEXCEPT
	{
		return m_dispatch->getPerImagePresentSemaphore(m_impl, imageIndex);
	}

	rhi::format swapchain::get_format() const AZO_NOEXCEPT
	{
		return m_dispatch->getFormat(m_impl);
	}

	bool swapchain::supports_readback() const AZO_NOEXCEPT
	{
		return m_dispatch->supportsReadback(m_impl);
	}

	std::uint32_t swapchain::get_image_count() const AZO_NOEXCEPT
	{
		return m_dispatch->getImageCount(m_impl);
	}

	std::uint32_t swapchain::get_width() const AZO_NOEXCEPT
	{
		return m_dispatch->getWidth(m_impl);
	}

	std::uint32_t swapchain::get_height() const AZO_NOEXCEPT
	{
		return m_dispatch->getHeight(m_impl);
	}

	bool swapchain::resize(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT
	{
		return m_dispatch->resize(m_impl, width, height, nullptr);
	}

	bool swapchain::resize(std::uint32_t width, std::uint32_t height, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return m_dispatch->resize(m_impl, width, height, &error);
	}

	bool swapchain::set_present_mode(present_mode mode) AZO_NOEXCEPT
	{
		return m_dispatch->setPresentMode(m_impl, mode, nullptr);
	}

	present_mode swapchain::get_present_mode() const AZO_NOEXCEPT
	{
		return m_dispatch->getPresentMode(m_impl);
	}

	descriptor_set_handle descriptor_arena::allocate(const descriptor_set_alloc_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return allocate(desc, error);
	}

	descriptor_set_handle descriptor_arena::allocate(const descriptor_set_alloc_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));
		descriptor_set_handle produced = m_dispatch->allocate(m_impl, desc, &error);
		settle(produced, error);

		return produced;
	}

	rhi::result<descriptor_set_handle> descriptor_arena::allocate_with_result(const descriptor_set_alloc_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};

		return as_result(allocate(desc, error), error);
	}

	bool descriptor_arena::reset(retire_point safeAfter) AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_dispatch->reset(m_impl, safeAfter, nullptr);
	}

	bool descriptor_arena::reset(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};
		const std::scoped_lock guard(m_blocks->guard(resource_type::eDescriptorSet));

		return m_dispatch->reset(m_impl, safeAfter, &error);
	}

	void unique_device::reset() AZO_NOEXCEPT
	{
		if (m_impl != nullptr && m_blocks != nullptr)
		{
			{
				const detail_rhi::lifetime_lock lifetime;
				m_blocks->device().core->destroyDevice(m_impl);
			}

			m_blocks->tracker().forget();

			detail_rhi::release_device_blocks(m_blocks);
		}

		m_impl	 = nullptr;
		m_blocks = nullptr;
	}

	namespace
	{

		[[nodiscard]] void * create_backend_instance(
			graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis, const instance_desc & desc, rhi::error & error)
		{
			for (graphics_api_id id : preferredApis)
			{
				const backend_create_info * backend = detail_rhi::registry_access::find(registry, id);
				if (backend == nullptr || backend->createInstance == nullptr)
				{
					continue;
				}

				void * instanceImpl = nullptr;
				{
					const detail_rhi::lifetime_lock lifetime;
					instanceImpl = backend->createInstance(&desc, &error);
				}

				if (instanceImpl == nullptr && error.code == error_code::eOk)
				{
					error = rhi::error{
						.code	 = error_code::eUnknown,
						.message = "backend returned a null instance",
					};
				}

				return instanceImpl;
			}

			error = rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "none of the preferred graphics API backends are registered",
			};

			return nullptr;
		}

		[[nodiscard]] const instance_api * block_or_release(void * instanceImpl, rhi::error & error)
		{
			const auto * block = detail_rhi::checked_block<instance_api>(instanceImpl, &error);
			if (block != nullptr)
			{
				return block;
			}

			if (const auto * partial = detail_rhi::query_block<instance_api>(instanceImpl); partial != nullptr && partial->destroyInstance != nullptr)
			{
				const detail_rhi::lifetime_lock lifetime;
				partial->destroyInstance(instanceImpl);
			}

			return nullptr;
		}

		[[nodiscard]] rhi::result<unique_device> create_device_on(
			const backend_create_info & backend, const instance_desc & instanceDesc, const device_desc & desc)
		{
			rhi::error error{};

			void * instanceImpl = nullptr;
			{
				const detail_rhi::lifetime_lock lifetime;
				instanceImpl = backend.createInstance(&instanceDesc, &error);
			}

			if (instanceImpl == nullptr)
			{
				return error.code == error_code::eOk ? rhi::error{
					.code	 = error_code::eUnknown,
					.message = "backend returned a null instance",
				}
													 : error;
			}

			const instance_api * dispatch = block_or_release(instanceImpl, error);
			if (dispatch == nullptr)
			{
				return error;
			}

			void * deviceImpl = nullptr;
			{
				const detail_rhi::lifetime_lock lifetime;
				deviceImpl = dispatch->createDevice(instanceImpl, desc, &error);
			}

			if (deviceImpl == nullptr)
			{
				const detail_rhi::lifetime_lock lifetime;
				dispatch->destroyInstance(instanceImpl);
				return error.code == error_code::eOk ? rhi::error{
					.code	 = error_code::eUnknown,
					.message = "backend returned a null device",
				}
													 : error;
			}

			backend_block_set * blocks = detail_rhi::resolve_device_blocks(deviceImpl, desc, &error);
			if (blocks == nullptr)
			{
				detail_rhi::release_undrivable_device(deviceImpl);

				const detail_rhi::lifetime_lock lifetime;
				dispatch->destroyInstance(instanceImpl);
				return error;
			}

			return detail_rhi::facade_builder::make_unique_device(deviceImpl, blocks);
		}

	} // namespace

	rhi::result<unique_instance> create_instance(graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis, const instance_desc & desc)
	{
		rhi::error error{};
		void * instanceImpl = create_backend_instance(registry, preferredApis, desc, error);
		if (instanceImpl == nullptr)
		{
			return error;
		}

		const instance_api * dispatch = block_or_release(instanceImpl, error);
		if (dispatch == nullptr)
		{
			return error;
		}

		return detail_rhi::facade_builder::make_unique_instance(instanceImpl, dispatch);
	}

	rhi::result<unique_device> create_device(graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis, const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		const instance_desc instanceDesc = instance_desc_for_device(desc);

		rhi::error refusal{};
		bool anyTried = false;

		for (const graphics_api_id id : preferredApis)
		{
			const backend_create_info * backend = detail_rhi::registry_access::find(registry, id);
			if (backend == nullptr || backend->createInstance == nullptr)
			{
				continue;
			}

			rhi::result<unique_device> device = create_device_on(*backend, instanceDesc, desc);
			if (device)
			{
				return device;
			}

			if (!anyTried)
			{
				refusal	 = device.get_error();
				anyTried = true;
			}
		}

		if (!anyTried)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "none of the preferred graphics API backends are registered",
			};
		}

		return refusal;
	}

} // namespace azo::rhi

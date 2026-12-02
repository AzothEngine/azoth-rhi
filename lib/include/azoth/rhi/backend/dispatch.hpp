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

#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/allocation_tracker.hpp"
#include "azoth/rhi/backend/blocks/command_list.hpp"	 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/command_pool.hpp"	 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/common.hpp"			 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp" // IWYU pragma: export
#include "azoth/rhi/backend/blocks/device.hpp"			 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/instance.hpp"		 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/native_object.hpp"	 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/queue.hpp"			 // IWYU pragma: export
#include "azoth/rhi/backend/blocks/swapchain.hpp"		 // IWYU pragma: export
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/debug_break.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/core/stl/array.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
// ReSharper disable once CppUnusedIncludeDirective
#include <cstdint>
#include <mutex>
#include <span>
#include <utility>

namespace azo::rhi
{

	inline constexpr bool HandleAlreadyChecked = false;

	struct queue_plan final
	{
		std::uint32_t graphicsCount = 0;
		std::uint32_t computeCount	= 0;
		std::uint32_t copyCount		= 0;
		bool computeDedicated		= false;
		bool copyDedicated			= false;
	};

	[[nodiscard]] inline queue_plan plan_queues(std::span<const queue_request> queues) AZO_NOEXCEPT
	{
		if (queues.empty())
		{
			return queue_plan{
				.graphicsCount = 1,
				.computeCount  = 1,
				.copyCount	   = 1,
			};
		}

		queue_plan plan{};
		for (const queue_request & request : queues)
		{
			const std::uint32_t count = request.minCount == 0 ? 1u : request.minCount;
			switch (request.type)
			{
			case queue_type::eGraphics: plan.graphicsCount = (std::max)(plan.graphicsCount, count); break;
			case queue_type::eCompute:
				plan.computeCount	  = (std::max)(plan.computeCount, count);
				plan.computeDedicated = plan.computeDedicated || request.requireDedicatedQueue;
				break;
			case queue_type::eCopy:
				plan.copyCount	   = (std::max)(plan.copyCount, count);
				plan.copyDedicated = plan.copyDedicated || request.requireDedicatedQueue;
				break;
			}
		}

		return plan;
	}

	[[nodiscard]] inline std::uint32_t queue_count_for_type(const device_caps & caps, queue_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case queue_type::eGraphics: return caps.graphicsQueueCount;
		case queue_type::eCompute:	return caps.computeQueueCount;
		case queue_type::eCopy:		return caps.copyQueueCount;
		}

		return 0;
	}

	template <typename Block>
	struct interface_traits;

	template <>
	struct interface_traits<native_object_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.nativeObject");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<instance_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.instance");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<core_device_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.core");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<present_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.present");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<placed_memory_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.placedMemory");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<ray_tracing_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.rayTracing");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<query_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.query");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<pipeline_cache_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.pipelineCache");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<residency_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.residency");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<deferred_release_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.deferredRelease");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<resource_introspection_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.resourceIntrospection");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<adoption_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.adoption");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<external_sharing_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.externalSharing");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<external_capability_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.externalCapability");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<queue_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.queue");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<sparse_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.sparse");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<command_pool_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.commandPool");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<descriptor_arena_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.descriptorArena");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<render_command_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.render");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<aliasing_command_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.aliasing");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<ray_tracing_command_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.rayTracingCommand");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<query_command_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.queryCommand");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<pass_timestamp_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.passTimestamp");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<profile_zone_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.profileZone");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<indirect_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.indirect");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<indirect_count_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.indirectCount");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<native_escape_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.nativeEscape");
		static constexpr std::uint32_t Version = 1;
	};

	template <>
	struct interface_traits<swapchain_api> final
	{
		static constexpr interface_id Id	   = make_interface_id("azoth.rhi.block.swapchain");
		static constexpr std::uint32_t Version = 1;
	};

	template <typename Block, const Block & (*Table)() AZO_NOEXCEPT>
	struct published final
	{
		[[nodiscard]] static const void * match(const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			if (id != interface_traits<Block>::Id || minVersion > interface_traits<Block>::Version)
			{
				return nullptr;
			}

			return &Table();
		}
	};

	template <class... Blocks>
	[[nodiscard]] const void * query_published(void * /*unused*/, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		const void * found = nullptr;
		((found = found != nullptr ? found : Blocks::match(id, minVersion)), ...);

		return found;
	}

	template <class... Blocks>
	[[nodiscard]] const backend_object * publishing_object() AZO_NOEXCEPT
	{
		static constexpr backend_object object{ .queryInterface = &query_published<Blocks...> };

		return &object;
	}

	namespace detail_rhi
	{

		[[nodiscard]] AZO_RHI_API int & guards_held() AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API std::atomic<std::uint64_t> & reentrancy_violation_count() AZO_NOEXCEPT;

		[[nodiscard]] inline std::uint64_t reentrancy_violations() AZO_NOEXCEPT
		{
			return reentrancy_violation_count().load(std::memory_order_relaxed);
		}

		inline void check_no_guard_held() AZO_NOEXCEPT
		{
			if (guards_held() == 0)
			{
				return;
			}

			reentrancy_violation_count().fetch_add(1, std::memory_order_relaxed);
			AZO_RHI_DEBUG_BREAK();
		}

		[[nodiscard]] AZO_RHI_API AZO_RHI_PROFILE_LOCKABLE_TYPE(spin_lock) & lifetime_guard() AZO_NOEXCEPT;

		class lifetime_lock final
		{
		public:
			lifetime_lock() AZO_NOEXCEPT
			{
				++guards_held();
				lifetime_guard().lock();
			}

			~lifetime_lock() AZO_NOEXCEPT
			{
				lifetime_guard().unlock();
				--guards_held();
			}

			lifetime_lock(const lifetime_lock &)			 = delete;
			lifetime_lock & operator=(const lifetime_lock &) = delete;
			lifetime_lock(lifetime_lock &&)					 = delete;
			lifetime_lock & operator=(lifetime_lock &&)		 = delete;
		};

	} // namespace detail_rhi

	class device_lock final
	{
	public:
		device_lock() = default;

		device_lock(const device_lock &)			 = delete;
		device_lock & operator=(const device_lock &) = delete;
		device_lock(device_lock &&)					 = delete;
		device_lock & operator=(device_lock &&)		 = delete;
		~device_lock()								 = default;

		[[nodiscard]] bool bind(
			const threading_mode mode, const sync_ops * sync, rhi::profiler * const * deviceProfiler, [[maybe_unused]] const c_string name = nullptr) AZO_NOEXCEPT
		{
			m_mode			 = mode;
			m_deviceProfiler = deviceProfiler;
			AZO_RHI_PROFILE_LOCK_NAME(m_spin, name);
			if (mode != threading_mode::eCooperative)
			{
				return true;
			}

			m_sync = sync;
			m_host = sync->create(sync->context);

			return m_host != nullptr;
		}

		void release() AZO_NOEXCEPT
		{
			if (m_host != nullptr)
			{
				m_sync->destroy(m_sync->context, m_host);
				m_host = nullptr;
			}
		}

		void lock() AZO_NOEXCEPT
		{
			// A cooperative holder may release on another thread. A thread-local count cannot follow it.
			if (m_mode != threading_mode::eCooperative)
			{
				++detail_rhi::guards_held();
			}

			switch (m_mode)
			{
			case threading_mode::eSingleThreaded: return;
			case threading_mode::eThreads:		  m_spin.lock(); return;
			case threading_mode::eCooperative:
			{
				AZO_RHI_PROFILE_FIBER_SUSPENSION(*m_sync, m_deviceProfiler != nullptr ? *m_deviceProfiler : nullptr);
				m_sync->acquire(m_sync->context, m_host);
				return;
			}
			}
		}

		[[nodiscard]] bool try_lock() AZO_NOEXCEPT
		{
			bool acquired = true;
			switch (m_mode)
			{
			case threading_mode::eSingleThreaded: break;
			case threading_mode::eThreads:		  acquired = m_spin.try_lock(); break;
			case threading_mode::eCooperative:	  return m_sync->tryAcquire(m_sync->context, m_host);
			}

			if (acquired)
			{
				++detail_rhi::guards_held();
			}

			return acquired;
		}

		void unlock() AZO_NOEXCEPT
		{
			if (m_mode != threading_mode::eCooperative)
			{
				--detail_rhi::guards_held();
			}

			switch (m_mode)
			{
			case threading_mode::eSingleThreaded: return;
			case threading_mode::eThreads:		  m_spin.unlock(); return;
			case threading_mode::eCooperative:	  m_sync->release(m_sync->context, m_host); return;
			}
		}

	private:
		threading_mode m_mode					 = threading_mode::eThreads;
		const sync_ops * m_sync					 = nullptr;
		rhi::profiler * const * m_deviceProfiler = nullptr;
		void * m_host							 = nullptr;
		AZO_RHI_PROFILE_LOCKABLE(spin_lock, m_spin, "rhi.device.guard");
	};

	struct device_blocks final
	{
		const core_device_api * core					 = nullptr;
		const present_api * present						 = nullptr;
		const placed_memory_api * placedMemory			 = nullptr;
		const ray_tracing_api * rayTracing				 = nullptr;
		const query_api * query							 = nullptr;
		const pipeline_cache_api * pipelineCache		 = nullptr;
		const residency_api * residency					 = nullptr;
		const deferred_release_api * deferredRelease	 = nullptr;
		const resource_introspection_api * introspection = nullptr;
		const adoption_api * adoption					 = nullptr;
		const external_sharing_api * externalSharing	 = nullptr;
	};

	class backend_block_set;

	struct queue_blocks final
	{
		const queue_api * core			 = nullptr;
		const sparse_api * sparse		 = nullptr;
		backend_block_set * deviceBlocks = nullptr;
		void * deviceImpl				 = nullptr;
	};

	namespace detail_rhi
	{
		inline constexpr device_caps NothingGranted{};
	} // namespace detail_rhi

	struct command_pool_blocks final
	{
		const command_pool_api * core = nullptr;
		queue_type queueType		  = queue_type::eGraphics;
	};

	struct command_list_blocks final
	{
		const render_command_api * render		   = nullptr;
		const aliasing_command_api * aliasing	   = nullptr;
		const ray_tracing_command_api * rayTracing = nullptr;
		const query_command_api * query			   = nullptr;
		const pass_timestamp_api * passTimestamps  = nullptr;
		const profile_zone_api * profileZones	   = nullptr;
		const indirect_api * indirect			   = nullptr;
		const indirect_count_api * indirectCount   = nullptr;
		const native_escape_api * nativeEscape	   = nullptr;

		const device_caps * caps = &detail_rhi::NothingGranted;
		queue_type queueType	 = queue_type::eGraphics;
	};

	struct pass_timestamp_scope final
	{
		rendering_timestamp_writes writes{};
		bool open	 = false;
		bool sampled = false;
	};

	template <typename WriteTimestamp>
	[[nodiscard]] bool set_pass_timestamps_by_writes(
		pass_timestamp_scope & scope, const rendering_timestamp_writes * writes, bool * sampled, WriteTimestamp && write) AZO_NOEXCEPT
	{
		bool closed = true;
		if (scope.open)
		{
			scope.open = false;
			if (scope.sampled && scope.writes.endQuery != InvalidIndex)
			{
				closed = write(scope.writes.pool, scope.writes.endQuery);
			}
		}

		if (sampled != nullptr)
		{
			*sampled = closed && scope.sampled;
		}

		scope.sampled = false;

		if (writes == nullptr || !closed)
		{
			return closed;
		}

		if (writes->beginQuery != InvalidIndex && !write(writes->pool, writes->beginQuery))
		{
			return false;
		}

		scope = pass_timestamp_scope{
			.writes	 = *writes,
			.open	 = true,
			.sampled = true,
		};

		return true;
	}

	namespace detail_rhi
	{

		[[nodiscard]] inline const backend_object * object_of(void * impl) AZO_NOEXCEPT
		{
			return static_cast<const backend_object *>(*static_cast<const void * const *>(impl));
		}

		template <typename Block>
		[[nodiscard]] const Block * query_block(void * impl) AZO_NOEXCEPT
		{
			const backend_object * object = object_of(impl);
			if (object == nullptr || object->queryInterface == nullptr)
			{
				return nullptr;
			}

			const auto * block = static_cast<const Block *>(object->queryInterface(impl, interface_traits<Block>::Id, interface_traits<Block>::Version));
			if (block == nullptr || block->header.byteSize < sizeof(Block))
			{
				return nullptr;
			}

			return block;
		}

		[[nodiscard]] inline void * native_impl_of(void * impl) AZO_NOEXCEPT
		{
			constexpr int maxLayers = 8;

			for (int layer = 0; layer < maxLayers && impl != nullptr; ++layer)
			{
				const auto * block = query_block<native_object_api>(impl);
				if (block == nullptr || block->inner == nullptr)
				{
					return impl;
				}

				void * inner = block->inner(impl);
				if (inner == nullptr || inner == impl)
				{
					return impl;
				}

				impl = inner;
			}

			return impl;
		}

		template <typename Block>
		[[nodiscard]] void * native_impl_of(void * impl, const Block & expected) AZO_NOEXCEPT
		{
			void * native = native_impl_of(impl);

			return native != nullptr && query_block<Block>(native) == &expected ? native : nullptr;
		}

	} // namespace detail_rhi

	class backend_block_set final
	{
	public:
		backend_block_set(void * deviceImpl, const device_desc & desc) AZO_NOEXCEPT
			: m_threading(desc.threading),
			  m_sync(desc.sync),
			  m_allocator(desc.allocator != nullptr ? desc.allocator : get_device_memory_allocator()),
			  m_profiler(desc.profiler)
		{
			m_device.core			 = detail_rhi::query_block<core_device_api>(deviceImpl);
			m_device.present		 = detail_rhi::query_block<present_api>(deviceImpl);
			m_device.placedMemory	 = detail_rhi::query_block<placed_memory_api>(deviceImpl);
			m_device.rayTracing		 = detail_rhi::query_block<ray_tracing_api>(deviceImpl);
			m_device.query			 = detail_rhi::query_block<query_api>(deviceImpl);
			m_device.pipelineCache	 = detail_rhi::query_block<pipeline_cache_api>(deviceImpl);
			m_device.residency		 = detail_rhi::query_block<residency_api>(deviceImpl);
			m_device.deferredRelease = detail_rhi::query_block<deferred_release_api>(deviceImpl);
			m_device.introspection	 = detail_rhi::query_block<resource_introspection_api>(deviceImpl);
			m_device.adoption		 = detail_rhi::query_block<adoption_api>(deviceImpl);
			m_device.externalSharing = detail_rhi::query_block<external_sharing_api>(deviceImpl);
			m_commandList.caps		 = &m_caps;
			m_queue.deviceBlocks	 = this;
			m_queue.deviceImpl		 = deviceImpl;

			bindLocks();
			probeChildren(deviceImpl);
			deriveCaps(deviceImpl, desc);
		}

		~backend_block_set()
		{
			for (device_lock & lock : m_locks)
			{
				lock.release();
			}
		}

		backend_block_set(const backend_block_set &)			 = delete;
		backend_block_set & operator=(const backend_block_set &) = delete;
		backend_block_set(backend_block_set &&)					 = delete;
		backend_block_set & operator=(backend_block_set &&)		 = delete;

		[[nodiscard]] const device_blocks & device() const AZO_NOEXCEPT
		{
			return m_device;
		}

		[[nodiscard]] const queue_blocks * queue(void * queueImpl) AZO_NOEXCEPT
		{
			const std::scoped_lock lock(m_mutex);

			if (m_queue.core == nullptr)
			{
				m_queue.core   = detail_rhi::query_block<queue_api>(queueImpl);
				m_queue.sparse = detail_rhi::query_block<sparse_api>(queueImpl);
			}

			return m_queue.core != nullptr ? &m_queue : nullptr;
		}

		[[nodiscard]] const command_pool_blocks * command_pool(const command_pool_api * core, queue_type queueType) AZO_NOEXCEPT
		{
			const std::scoped_lock lock(m_mutex);
			auto & pool = m_commandPools[static_cast<std::size_t>(queueType)];
			if (pool.core == nullptr)
			{
				pool.core	   = core;
				pool.queueType = queueType;
			}

			return &pool;
		}

		[[nodiscard]] const command_list_blocks * command_list(void * listImpl, queue_type queueType = queue_type::eGraphics) AZO_NOEXCEPT
		{
			const std::scoped_lock lock(m_mutex);

			if (m_commandList.render == nullptr)
			{
				m_commandList.render		= detail_rhi::query_block<render_command_api>(listImpl);
				m_commandList.aliasing		= detail_rhi::query_block<aliasing_command_api>(listImpl);
				m_commandList.rayTracing	= detail_rhi::query_block<ray_tracing_command_api>(listImpl);
				m_commandList.query			= detail_rhi::query_block<query_command_api>(listImpl);
				m_commandList.passTimestamps = detail_rhi::query_block<pass_timestamp_api>(listImpl);
				m_commandList.profileZones = detail_rhi::query_block<profile_zone_api>(listImpl);
				m_commandList.indirect		= detail_rhi::query_block<indirect_api>(listImpl);
				m_commandList.indirectCount = detail_rhi::query_block<indirect_count_api>(listImpl);
				m_commandList.nativeEscape	= detail_rhi::query_block<native_escape_api>(listImpl);
			}

			auto & typed = m_commandLists[static_cast<std::size_t>(queueType)];
			if (typed.render == nullptr)
			{
				typed			= m_commandList;
				typed.queueType = queueType;
			}

			return typed.render != nullptr ? &typed : nullptr;
		}

		[[nodiscard]] const device_caps & caps() const AZO_NOEXCEPT
		{
			return m_caps;
		}

		[[nodiscard]] threading_mode threading() const AZO_NOEXCEPT
		{
			return m_threading;
		}

		[[nodiscard]] const sync_ops & sync() const AZO_NOEXCEPT
		{
			return m_sync;
		}

		[[nodiscard]] device_memory_allocator * allocator() const AZO_NOEXCEPT
		{
			return m_allocator;
		}

		[[nodiscard]] rhi::profiler * profiling() const AZO_NOEXCEPT
		{
			return m_profiler;
		}

		[[nodiscard]] bool allocates_placed() const AZO_NOEXCEPT
		{
			return m_allocator != nullptr && m_device.placedMemory != nullptr;
		}

		[[nodiscard]] detail_rhi::allocation_tracker & tracker() AZO_NOEXCEPT
		{
			return m_tracker;
		}

		[[nodiscard]] device_lock & guard(const resource_type type) AZO_NOEXCEPT
		{
			return azo::rhi::detail_rhi::at(m_locks, static_cast<std::size_t>(std::to_underlying(type)));
		}

		[[nodiscard]] device_lock & object_guard() AZO_NOEXCEPT
		{
			return azo::rhi::detail_rhi::at(m_locks, ObjectLock);
		}

		[[nodiscard]] bool unguarded() const AZO_NOEXCEPT
		{
			return m_threading == threading_mode::eSingleThreaded;
		}

	private:
		[[nodiscard]] static constexpr c_string lockName(const std::size_t index) AZO_NOEXCEPT
		{
			if (index == ObjectLock)
			{
				return "rhi.device.guard.objects";
			}

			switch (static_cast<resource_type>(index))
			{
			case resource_type::eBuffer:				return "rhi.device.guard.buffers";
			case resource_type::eTexture:				return "rhi.device.guard.textures";
			case resource_type::eTextureView:			return "rhi.device.guard.textureViews";
			case resource_type::eSampler:				return "rhi.device.guard.samplers";
			case resource_type::eHeap:					return "rhi.device.guard.heaps";
			case resource_type::eDescriptorSetLayout:	return "rhi.device.guard.descriptorSetLayouts";
			case resource_type::eDescriptorSet:			return "rhi.device.guard.descriptorSets";
			case resource_type::ePipelineLayout:		return "rhi.device.guard.pipelineLayouts";
			case resource_type::eGraphicsPipeline:		return "rhi.device.guard.graphicsPipelines";
			case resource_type::eComputePipeline:		return "rhi.device.guard.computePipelines";
			case resource_type::eRayTracingPipeline:	return "rhi.device.guard.rayTracingPipelines";
			case resource_type::ePipelineCache:			return "rhi.device.guard.pipelineCaches";
			case resource_type::eAccelerationStructure: return "rhi.device.guard.accelerationStructures";
			case resource_type::eQueryPool:				return "rhi.device.guard.queryPools";
			case resource_type::eTimeline:				return "rhi.device.guard.timelines";
			case resource_type::eBinarySemaphore:		return "rhi.device.guard.binarySemaphores";
			}

			return "rhi.device.guard";
		}

		void bindLocks() AZO_NOEXCEPT
		{
			for (std::size_t index = 0; index < LockCount; ++index)
			{
				AZO_DISCARD(azo::rhi::detail_rhi::at(m_locks, index).bind(m_threading, &m_sync, &m_profiler, lockName(index)));
			}
		}

		void probeChildren(void * deviceImpl) AZO_NOEXCEPT
		{
			if (m_device.core == nullptr)
			{
				return;
			}

			rhi::error ignored{};

			if (void * queueImpl = m_device.core->getQueue(deviceImpl, queue_type::eGraphics, 0, &ignored); queueImpl != nullptr)
			{
				AZO_DISCARD(queue(queueImpl));
			}

			void * poolImpl = m_device.core->createCommandPool(deviceImpl, command_pool_desc{}, &ignored);
			if (poolImpl == nullptr)
			{
				return;
			}

			const auto * pool = detail_rhi::query_block<command_pool_api>(poolImpl);
			if (pool == nullptr || pool->allocate == nullptr)
			{
				return;
			}

			if (void * listImpl = pool->allocate(poolImpl, nullptr, &ignored); listImpl != nullptr)
			{
				AZO_DISCARD(command_list(listImpl));
			}
		}

		void grantDeclaredFeatures(const device_desc & desc) AZO_NOEXCEPT
		{
			const auto declared = [&desc](const device_feature feature) AZO_NOEXCEPT
			{
				return std::ranges::contains(desc.requiredFeatures, feature) || std::ranges::contains(desc.preferredFeatures, feature);
			};

			m_caps.supportsTimestampQueries			 = m_caps.supportsTimestampQueries && declared(device_feature::eTimestampQueries);
			m_caps.supportsAnisotropy				 = m_caps.supportsAnisotropy && declared(device_feature::eSamplerAnisotropy);
			m_caps.supportsIndependentBlend			 = m_caps.supportsIndependentBlend && declared(device_feature::eIndependentBlend);
			m_caps.supportsDepthBounds				 = m_caps.supportsDepthBounds && declared(device_feature::eDepthBounds);
			m_caps.supportsPipelineStatisticsQueries = m_caps.supportsPipelineStatisticsQueries && declared(device_feature::ePipelineStatisticsQueries);
			m_caps.supportsMultiDrawIndirect		 = m_caps.supportsMultiDrawIndirect && declared(device_feature::eMultiDrawIndirect);
			m_caps.supportsDrawIndirectFirstInstance = m_caps.supportsDrawIndirectFirstInstance && declared(device_feature::eDrawIndirectFirstInstance);
			m_caps.supportsShaderDrawParameters		 = m_caps.supportsShaderDrawParameters && declared(device_feature::eShaderDrawParameters);
			m_caps.supportsTextureViewSwizzle		 = m_caps.supportsTextureViewSwizzle && declared(device_feature::eTextureViewSwizzle);
			m_caps.supportsCubeArrays				 = m_caps.supportsCubeArrays && declared(device_feature::eTextureCubeArray);
			// Every Y'CbCr format is multi-planar so granting conversion also grants the formats.
			m_caps.supportsMultiPlanarFormats =
				m_caps.supportsMultiPlanarFormats && (declared(device_feature::eMultiPlanarFormats) || declared(device_feature::eSamplerYcbcrConversion));
			m_caps.supportsSamplerYcbcrConversion = m_caps.supportsSamplerYcbcrConversion && declared(device_feature::eSamplerYcbcrConversion);

			auto granted = sparse_tier::eNone;
			if (declared(device_feature::eSparseResources) || declared(device_feature::eSparseBuffers))
			{
				granted = sparse_tier::eBuffers;
			}

			if (declared(device_feature::eSparseTextures))
			{
				granted = sparse_tier::eResidentTextures;
			}

			if (declared(device_feature::eSparseVolumes))
			{
				granted = sparse_tier::eResidentVolumes;
			}

			m_caps.sparseTier = (std::min)(m_caps.sparseTier, granted);

			if (m_caps.sparseTier == sparse_tier::eNone)
			{
				m_caps.sparseTileSizeBytes = 0;
			}

			m_caps.supportsTimestampWritesInScope = m_caps.supportsTimestampWritesInScope && m_caps.supportsTimestampQueries;
			m_caps.supportsTimestampCalibration	  = m_caps.supportsTimestampCalibration && m_caps.supportsTimestampQueries;
			m_caps.supportsOrderedTimestamps	  = m_caps.supportsOrderedTimestamps && m_caps.supportsTimestampQueries;
		}

		void deriveCaps(void * deviceImpl, const device_desc & desc) AZO_NOEXCEPT
		{
			if (m_device.core == nullptr)
			{
				return;
			}

			m_caps = m_device.core->getCaps(deviceImpl);

			m_caps.supportsSurfaces			 = m_device.present != nullptr;
			m_caps.supportsPlacedResources	 = m_device.placedMemory != nullptr;
			m_caps.supportsResourceAdoption	 = m_device.adoption != nullptr;
			m_caps.supportsPipelineCache	 = m_device.pipelineCache != nullptr;
			m_caps.supportsMemoryBudget		 = m_device.residency != nullptr;
			m_caps.supportsMultiDrawIndirect = m_commandList.indirect != nullptr && m_caps.supportsMultiDrawIndirect;
			m_caps.supportsIndirectCount	 = m_commandList.indirectCount != nullptr;

			if (m_queue.sparse == nullptr)
			{
				m_caps.sparseTier		   = sparse_tier::eNone;
				m_caps.sparseTileSizeBytes = 0;
			}

			m_caps.supportsRayTracing		= m_device.rayTracing != nullptr && m_commandList.rayTracing != nullptr;
			m_caps.supportsTimestampQueries = m_device.query != nullptr && m_commandList.query != nullptr;

			grantDeclaredFeatures(desc);
		}

		device_blocks m_device{};
		queue_blocks m_queue{};
		command_list_blocks m_commandList{};
		azo::array<command_pool_blocks, 3> m_commandPools{};
		azo::array<command_list_blocks, 3> m_commandLists{};
		device_caps m_caps{};

		device_memory_allocator * m_allocator = nullptr;
		rhi::profiler * m_profiler			  = nullptr;
		detail_rhi::allocation_tracker m_tracker;

		threading_mode m_threading = threading_mode::eThreads;
		sync_ops m_sync{};

		static constexpr std::size_t ObjectLock = ResourceTypeCount;
		static constexpr std::size_t LockCount	= ObjectLock + 1;

		azo::array<device_lock, LockCount> m_locks;

		AZO_RHI_PROFILE_LOCKABLE(spin_lock, m_mutex, "rhi.device.blocks");
	};

	namespace detail_rhi
	{

		struct facade_builder final
		{
			[[nodiscard]] static instance make_instance(void * impl, const instance_api * dispatch)
			{
				return instance{ impl, dispatch };
			}

			[[nodiscard]] static unique_instance make_unique_instance(void * impl, const instance_api * dispatch)
			{
				return unique_instance{ impl, dispatch };
			}

			[[nodiscard]] static device make_device(void * impl, backend_block_set * blocks)
			{
				return device{ impl, blocks };
			}

			[[nodiscard]] static unique_device make_unique_device(void * impl, backend_block_set * blocks)
			{
				return unique_device{ impl, blocks };
			}

			[[nodiscard]] static queue make_queue(void * impl, const queue_blocks * blocks)
			{
				return queue{ impl, blocks };
			}

			[[nodiscard]] static command_pool make_command_pool(
				void * impl, const command_pool_api * dispatch, backend_block_set * blocks, queue_type queueType = queue_type::eGraphics)
			{
				return command_pool{ impl, blocks->command_pool(dispatch, queueType), blocks };
			}

			[[nodiscard]] static command_list make_command_list(void * impl, const command_list_blocks * blocks)
			{
				return command_list{ impl, blocks };
			}

			[[nodiscard]] static rhi::swapchain make_swapchain(void * impl, const swapchain_api * dispatch)
			{
				return rhi::swapchain{ impl, dispatch };
			}

			[[nodiscard]] static descriptor_arena make_descriptor_arena(void * impl, const descriptor_arena_api * dispatch, backend_block_set * blocks)
			{
				return descriptor_arena{ impl, dispatch, blocks };
			}

			[[nodiscard]] static void * impl_of(const rhi::queue & queue) AZO_NOEXCEPT
			{
				return queue.m_impl;
			}

			[[nodiscard]] static void * impl_of(const rhi::instance & instance) AZO_NOEXCEPT
			{
				return instance.m_impl;
			}

			[[nodiscard]] static void * impl_of(const rhi::device & device) AZO_NOEXCEPT
			{
				return device.m_impl;
			}

			[[nodiscard]] static void * impl_of(const rhi::swapchain & swapchain) AZO_NOEXCEPT
			{
				return swapchain.m_impl;
			}

			[[nodiscard]] static void * impl_of(const command_list & commandList) AZO_NOEXCEPT
			{
				return commandList.m_impl;
			}

			[[nodiscard]] static void * impl_of(const command_pool & commandPool) AZO_NOEXCEPT
			{
				return commandPool.m_impl;
			}

			[[nodiscard]] static void * impl_of(const descriptor_arena & descriptorArena) AZO_NOEXCEPT
			{
				return descriptorArena.m_impl;
			}

			[[nodiscard]] static backend_block_set * blocks_of(const rhi::device & device) AZO_NOEXCEPT
			{
				return device.m_blocks;
			}
		};

		struct registry_access final
		{
			[[nodiscard]] static const backend_create_info * find(const graphics_api_registry & registry, graphics_api_id id) AZO_NOEXCEPT
			{
				for (const backend_create_info & entry : registry.m_entries)
				{
					if (entry.info.id == id)
					{
						return &entry;
					}
				}

				return nullptr;
			}

			static rhi::result<void> insert(graphics_api_registry & registry, const graphics_api_id id, const backend_create_info & createInfo)
			{
				return registry.insert(id, createInfo);
			}
		};

		template <class Facade>
		[[nodiscard]] void * unwrapped_impl_of(const Facade & facade) AZO_NOEXCEPT
		{
			return facade_builder::impl_of(facade);
		}

	} // namespace detail_rhi

} // namespace azo::rhi

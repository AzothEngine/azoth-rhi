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

#include "azoth/rhi/host/tracy_profiler.hpp"

#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/native/metal_native.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/flat_hash_map.hpp"
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/vector.hpp"

#include "host/tracy_metal.hpp"

#include <tracy/TracyC.h>

#include <tracy/Tracy.hpp>

#include <algorithm>
#include <atomic>
#include <bit>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	namespace
	{
		thread_local azo::small_vector<zone_token, 16> g_TlZoneStack;

		std::uint64_t connection_id()
		{
#ifdef TRACY_ON_DEMAND
			return tracy::GetProfiler().ConnectionId();
#else
			return 0;
#endif
		}

		bool connected()
		{
#ifdef TRACY_ON_DEMAND
			return tracy::GetProfiler().IsConnected();
#else
			return true;
#endif
		}

		std::size_t length(c_string text) AZO_NOEXCEPT
		{
			return text != nullptr ? std::strlen(text) : 0;
		}

		// Tracy carries text sizes in 16 bits and asserts below the maximum.
		constexpr std::size_t MaxTextSize = std::numeric_limits<std::uint16_t>::max() - 1;

		TracyCZoneCtx zone_context(const zone_token token) AZO_NOEXCEPT
		{
			TracyCZoneCtx zone{};
			zone.id		= static_cast<std::uint32_t>(token.value);
			zone.active = static_cast<std::int32_t>(token.value >> 32);

#ifdef TRACY_ON_DEMAND
			zone.connectionId = token.connection;
#endif

			return zone;
		}

		c_string try_intern_name(c_string name) AZO_NOEXCEPT;

		struct interned_location_key final
		{
			std::string_view name;
			std::string_view file;
			std::uint32_t line	= 0;
			std::uint32_t color = 0;
			bool zone			= false;

			bool operator==(const interned_location_key &) const AZO_NOEXCEPT = default;
		};

		struct interned_location_hash final
		{
			std::size_t operator()(const interned_location_key & key) const AZO_NOEXCEPT
			{
				std::size_t hash = std::hash<std::string_view>{}(key.name);
				hash			 = hash * 31 + std::hash<std::string_view>{}(key.file);
				hash			 = hash * 31 + key.line;
				hash			 = hash * 31 + key.color;

				return hash * 2 + static_cast<std::size_t>(key.zone);
			}
		};

		struct interned_locations final
		{
			spin_lock lock;
			azo::flat_hash_map<interned_location_key, ___tracy_source_location_data *, interned_location_hash> entries;
		};

		// Tracy keeps lock and zone source locations forever so the table and its entries are never freed.
		interned_locations & location_table() AZO_NOEXCEPT
		{
			static interned_locations * const table = new interned_locations{};

			return *table;
		}

		const ___tracy_source_location_data * intern_location(const zone_location & location, const bool zone) AZO_NOEXCEPT
		{
			const c_string name = location.name != nullptr ? location.name : "";
			const c_string file = location.file != nullptr ? location.file : "";
			interned_location_key key
			{
				.name  = name,
				.file  = file,
				.line  = location.line,
				.color = zone ? location.color : 0,
				.zone  = zone,
			};

			interned_locations & table = location_table();
			const std::scoped_lock lock(table.lock);

			if (const auto known = table.entries.find(key); known != table.entries.end())
			{
				return known->second;
			}

			auto * data = new (std::nothrow) ___tracy_source_location_data{};
			if (data == nullptr)
			{
				return nullptr;
			}

			const c_string internedName = try_intern_name(name);
			const c_string internedFile = try_intern_name(file);
			if (internedName == nullptr || internedFile == nullptr)
			{
				delete data;

				return nullptr;
			}

			key.name	   = internedName;
			key.file	   = internedFile;
			data->name	   = zone ? key.name.data() : nullptr;
			data->function = key.name.data();
			data->file	   = key.file.data();
			data->line	   = key.line;
			data->color	   = key.color;
			table.entries.emplace(key, data);

			return data;
		}

		const ___tracy_source_location_data * intern_lock_location(const zone_location & location) AZO_NOEXCEPT
		{
			return intern_location(location, false);
		}

		// All Tracy sinks share one client so a lock announced by one is valid in all.
		constexpr char LockOwnerKey = 0;

		__tracy_lockable_context_data * lock_context(lock_site & site) AZO_NOEXCEPT
		{
			const void * owner = site.owner.load(std::memory_order_acquire);
			if (owner == nullptr && site.owner.compare_exchange_strong(owner, &LockOwnerKey, std::memory_order_acq_rel, std::memory_order_acquire))
			{
				owner = &LockOwnerKey;
			}

			if (owner != &LockOwnerKey)
			{
				return nullptr;
			}

			void * handle = site.handle.load(std::memory_order_acquire);
			if (handle == nullptr)
			{
				const ___tracy_source_location_data * location = intern_lock_location(site.location);
				if (location == nullptr)
				{
					return nullptr;
				}

				__tracy_lockable_context_data * fresh = ___tracy_announce_lockable_ctx(location);
				if (site.handle.compare_exchange_strong(handle, fresh, std::memory_order_acq_rel, std::memory_order_acquire))
				{
					handle = fresh;
				}
				else
				{
					___tracy_terminate_lockable_ctx(fresh);
				}
			}

			return static_cast<__tracy_lockable_context_data *>(handle);
		}

		// The thread stays in the lock call between the two events so nothing overwrites the flag.
		thread_local bool g_TlLockReported = false;

		struct pool_name_node final
		{
			pool_name_node * next = nullptr;
			c_string text		  = nullptr;
		};

		// Nodes are only prepended and never freed so readers need no lock.
		std::atomic<pool_name_node *> g_PoolNames{ nullptr };

		c_string find_pool_name(const pool_name_node * first, const pool_name_node * stop, c_string name) AZO_NOEXCEPT
		{
			for (const pool_name_node * node = first; node != stop; node = node->next)
			{
				if (std::strcmp(node->text, name) == 0)
				{
					return node->text;
				}
			}

			return nullptr;
		}

		// Tracy keys pools and plots by name pointer.
		c_string try_intern_name(c_string name) AZO_NOEXCEPT
		{
			pool_name_node * head = g_PoolNames.load(std::memory_order_acquire);
			if (const c_string known = find_pool_name(head, nullptr, name); known != nullptr)
			{
				return known;
			}

			const std::size_t size = std::strlen(name) + 1;
			auto * text			   = new (std::nothrow) char[size];
			auto * node			   = new (std::nothrow) pool_name_node{};
			if (text == nullptr || node == nullptr)
			{
				delete[] text;
				delete node;

				return nullptr;
			}

			std::memcpy(text, name, size);
			node->text = text;
			node->next = head;

			while (!g_PoolNames.compare_exchange_weak(node->next, node, std::memory_order_acq_rel, std::memory_order_acquire))
			{
				if (const c_string raced = find_pool_name(node->next, head, name); raced != nullptr)
				{
					delete[] text;
					delete node;

					return raced;
				}

				head = node->next;
			}

			return text;
		}

		c_string intern_name(c_string name) AZO_NOEXCEPT
		{
			const c_string interned = try_intern_name(name);

			return interned != nullptr ? interned : name;
		}

#ifdef TRACY_FIBERS

		spin_lock g_FiberNameLock;
		azo::flat_hash_map<std::uint64_t, std::unique_ptr<azo::string>> g_FiberNames;

		c_string intern_fiber_name(const fiber_id fiber, const c_string name)
		{
			const std::scoped_lock lock(g_FiberNameLock);

			const auto existing = g_FiberNames.find(fiber.value);
			if (existing != g_FiberNames.end())
			{
				return existing->second->c_str();
			}

			auto stored = std::make_unique<azo::string>();
			if (name != nullptr)
			{
				*stored = name;
			}
			else
			{
				*stored = "azoth.rhi.fiber.";

				azo::array<char, 24> digits{};
				const std::to_chars_result written = std::to_chars(digits.data(), digits.data() + digits.size(), fiber.value);
				stored->append(digits.data(), static_cast<std::size_t>(written.ptr - digits.data()));
			}

			return g_FiberNames.emplace(fiber.value, std::move(stored)).first->second->c_str();
		}

#endif

	} // namespace

	struct tracy_profiler::gpu_state
	{
		static constexpr std::uint32_t MaxLists = 128;
		static constexpr std::uint32_t Invalid	= std::numeric_limits<std::uint32_t>::max();

		struct pair
		{
			std::string name;
			std::string file;
			std::uint32_t line		 = 0;
			std::uint32_t color		 = 0;
			std::uint32_t list		 = 0;
			std::uint32_t parent	 = Invalid;
			std::uint32_t beginOrder = 0;
			std::uint32_t endOrder	 = 0;
			std::uint32_t thread	 = 0;
			std::int64_t cpuBegin	 = 0;
			std::int64_t cpuEnd		 = 0;
			bool written			 = false;
			bool closed				 = false;
			bool resolved			 = false;
			bool rendered			 = false;
			bool claimed			 = false;
			bool inScope			 = false;
			bool clamped			 = false;
			std::uint32_t widened	 = Invalid;
		};

		struct list
		{
			std::atomic<const command_list *> commands{ nullptr };
			std::uint32_t top		= Invalid;
			std::uint32_t order		= 0;
			std::uint32_t skipped	= 0;
			std::uint32_t rendering = Invalid;
			std::uint32_t armed		= Invalid;
			std::uint32_t spare		= Invalid;
		};

		struct slot
		{
			std::unique_ptr<pair[]> pairs;
			azo::array<list, MaxLists> lists;
			azo::array<const command_list *, MaxLists> submitted{};
			std::atomic<std::uint32_t> count{ 0 };
			std::uint32_t submittedCount = 0;
			std::uint64_t connection	 = 0;
			bool recording				 = false;
			bool pending				 = false;
			bool publish				 = false;
			std::uint64_t minimumGpuTime = 0;
		};

		rhi::device device;
		query_pool_handle pool;
		buffer_handle readback;
		std::uint64_t * mapped = nullptr;
		std::unique_ptr<slot[]> slots;
		std::uint32_t slotCount			  = 0;
		std::uint32_t queriesPerSlot	  = 0;
		std::uint32_t active			  = Invalid;
		queue_type queueType			  = queue_type::eGraphics;
		std::uint8_t context			  = 0;
		std::uint32_t validBits			  = 64;
		std::uint64_t previousCpu		  = 0;
		std::uint64_t announcedConnection = 0;
		bool announced					  = false;
		bool ordered					  = true;
		bool writesInScope				  = false;
		bool timesPasses				  = true;
		gpu_zone_observer observer		  = nullptr;
		void * observerUser				  = nullptr;
		std::uint64_t anchor			  = 0;
		std::int64_t extendedAnchor		  = 0;
		std::string name;
		std::string zoneName;
		azo::vector<std::pair<std::uint32_t, std::uint32_t>> events;

		[[nodiscard]] static std::unique_ptr<gpu_state> create(rhi::device device, const tracy_gpu_config & config);

		~gpu_state()
		{
			if (readback.is_valid())
			{
				device.destroy(readback);
			}

			if (pool.is_valid())
			{
				device.destroy(pool);
			}
		}

		[[nodiscard]] bool collects() const
		{
			return observer != nullptr || connected();
		}

		[[nodiscard]] static constexpr bool answered(std::uint64_t stamp) AZO_NOEXCEPT
		{
			return stamp != 0;
		}

		bool announce_connection()
		{
			if (!tracy::GetProfiler().IsConnected())
			{
				return false;
			}

			const auto epoch = connection_id();
			if (announced && announcedConnection == epoch)
			{
				return true;
			}

			const auto calibration = device.calibrate_timestamp_with_result(queueType);
			if (!calibration || !calibration.value().calibrated || !(calibration.value().gpuPeriodNanoseconds > 0.0f) || !tracy::GetProfiler().IsConnected() ||
				connection_id() != epoch)
			{
				return false;
			}

			previousCpu		= calibration.value().cpuTimestampNanoseconds;
			anchor			= calibration.value().gpuTimestamp;
			extendedAnchor	= std::bit_cast<std::int64_t>(anchor);
			auto * retained = static_cast<char *>(tracy::tracy_malloc(name.size()));
			std::memcpy(retained, name.data(), name.size());

			auto * item = tracy::Profiler::QueueSerial();
			tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuNewContext);
			tracy::MemWrite(&item->gpuNewContext.cpuTime, tracy::Profiler::GetTime());
			tracy::MemWrite(&item->gpuNewContext.gpuTime, extendedAnchor);
			tracy::MemWrite(&item->gpuNewContext.thread, tracy::GetThreadHandle());
			tracy::MemWrite(&item->gpuNewContext.period, calibration.value().gpuPeriodNanoseconds);
			tracy::MemWrite(&item->gpuNewContext.context, context);
			tracy::MemWrite(&item->gpuNewContext.flags, tracy::GpuContextCalibration);
			tracy::MemWrite(&item->gpuNewContext.type, tracy::GpuContextType::Custom);
			tracy::Profiler::QueueSerialFinish();

			item = tracy::Profiler::QueueSerial();
			tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuContextName);
			tracy::MemWrite(&item->gpuContextNameFat.context, context);
			tracy::MemWrite(&item->gpuContextNameFat.ptr, static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(retained)));
			tracy::MemWrite(&item->gpuContextNameFat.size, static_cast<std::uint16_t>(name.size()));
			tracy::Profiler::QueueSerialFinish();

			announcedConnection = epoch;
			announced			= true;

			return true;
		}

		std::uint32_t allocate_pair(gpu_state::slot & slot)
		{
			auto index = slot.count.load(std::memory_order_relaxed);
			do
			{
				if (index >= queriesPerSlot / 2)
				{
					return Invalid;
				}
			} while (!slot.count.compare_exchange_weak(index, index + 1, std::memory_order_relaxed));

			return index;
		}

		std::uint32_t segment_pair(gpu_state::slot & slot, gpu_state::list & commands)
		{
			const auto logical = commands.top;
			if (!slot.pairs[logical].claimed)
			{
				return logical;
			}

			const auto index = commands.spare != Invalid ? commands.spare : allocate_pair(slot);
			if (index == Invalid)
			{
				return Invalid;
			}

			commands.spare			  = Invalid;
			slot.pairs[index]		  = slot.pairs[logical];
			slot.pairs[index].parent  = Invalid;
			slot.pairs[index].claimed = false;

			return index;
		}

		void release_segment(gpu_state::slot & slot, gpu_state::list & commands, std::uint32_t index)
		{
			slot.pairs[index].written = false;
			slot.pairs[index].closed  = false;
			slot.pairs[index].claimed = false;
			if (index != commands.top)
			{
				commands.spare = index;
			}
		}

		void arm(gpu_state::slot & slot, gpu_state::list & commands, command_list & list)
		{
			if (ordered || !timesPasses || commands.top == Invalid || commands.rendering != Invalid || commands.armed != Invalid)
			{
				return;
			}

			const auto index = segment_pair(slot, commands);
			if (index == Invalid)
			{
				return;
			}

			const rendering_timestamp_writes writes{ pool, active * queriesPerSlot + 2 * index, active * queriesPerSlot + 2 * index + 1 };
			if (!tracy_profiler::set_pass_timestamps(list, &writes, nullptr))
			{
				timesPasses = false;
				release_segment(slot, commands, index);
				return;
			}

			auto & pair		= slot.pairs[index];
			pair.claimed	= true;
			pair.rendered	= false;
			pair.inScope	= false;
			pair.widened	= Invalid;
			pair.written	= true;
			pair.closed		= false;
			pair.resolved	= false;
			pair.thread		= tracy::GetThreadHandle();
			pair.beginOrder = commands.order++;
			pair.cpuBegin	= tracy::Profiler::GetTime();

			commands.armed = index;
		}

		void disarm(gpu_state::slot & slot, gpu_state::list & commands, command_list & list)
		{
			if (commands.armed == Invalid)
			{
				return;
			}

			const auto index = commands.armed;
			commands.armed	 = Invalid;

			bool sampled	 = false;
			const bool ended = tracy_profiler::set_pass_timestamps(list, nullptr, &sampled);

			auto & pair	  = slot.pairs[index];
			pair.closed	  = ended && sampled;
			pair.endOrder = commands.order++;
			pair.cpuEnd	  = tracy::Profiler::GetTime();

			if (!pair.closed)
			{
				release_segment(slot, commands, index);
			}
		}

		static void close_widened(gpu_state::list & commands, gpu_state::pair & pair)
		{
			pair.endOrder = commands.order++;
			pair.cpuEnd	  = tracy::Profiler::GetTime();
			pair.closed	  = true;
		}

		list * find_list(gpu_state::slot & slot, const command_list & commands, bool create)
		{
			for (auto & list : slot.lists)
			{
				auto * existing = list.commands.load(std::memory_order_acquire);
				if (existing == &commands)
				{
					return &list;
				}

				if (existing == nullptr && create && list.commands.compare_exchange_strong(existing, &commands, std::memory_order_acq_rel))
				{
					return &list;
				}

				if (existing == &commands)
				{
					return &list;
				}
			}

			return nullptr;
		}

		std::int64_t extend(std::uint64_t timestamp) const AZO_NOEXCEPT
		{
			const auto shift	  = 64u - validBits;
			const auto difference = (timestamp - anchor) << shift;

			return std::bit_cast<std::int64_t>(
				std::bit_cast<std::uint64_t>(extendedAnchor) + std::bit_cast<std::uint64_t>(std::bit_cast<std::int64_t>(difference) >> shift));
		}

		void clear(gpu_state::slot & slot)
		{
			slot.recording		= false;
			slot.pending		= false;
			slot.publish		= false;
			slot.submittedCount = 0;

			const auto count = slot.count.exchange(0, std::memory_order_relaxed);
			for (std::uint32_t index = 0; index < count; ++index)
			{
				auto & pair	  = slot.pairs[index];
				pair.written  = false;
				pair.closed	  = false;
				pair.resolved = false;
				pair.rendered = false;
				pair.claimed  = false;
				pair.inScope  = false;
				pair.clamped  = false;
				pair.widened  = Invalid;
			}

			for (auto & list : slot.lists)
			{
				list.commands.store(nullptr, std::memory_order_relaxed);
				list.top	   = Invalid;
				list.order	   = 0;
				list.skipped   = 0;
				list.rendering = Invalid;
				list.armed	   = Invalid;
				list.spare	   = Invalid;
			}
		}
	};

	struct tracy_profiler::native_gpu final
	{
		void * context = nullptr;
		bool metal4	   = false;

		native_gpu(void * zoneContext, const bool onMetal4) AZO_NOEXCEPT : context(zoneContext), metal4(onMetal4) {}

		native_gpu(const native_gpu &)			   = delete;
		native_gpu & operator=(const native_gpu &) = delete;

		[[nodiscard]] static std::unique_ptr<native_gpu> create(rhi::device device);

		~native_gpu()
		{
			if (metal4)
			{
				detail_rhi::tracy_metal4_release(context);
			}
			else
			{
				detail_rhi::tracy_metal_release(context);
			}
		}

		// A Metal 4 context collects through the graphics queue only.
		[[nodiscard]] bool takes(const command_list & list) const AZO_NOEXCEPT
		{
			return list.is_valid() && (!metal4 || list.queue_type() == queue_type::eGraphics);
		}

		void collect() const AZO_NOEXCEPT
		{
			if (metal4)
			{
				detail_rhi::tracy_metal4_collect(context);
			}
			else
			{
				detail_rhi::tracy_metal_collect(context);
			}
		}
	};

	tracy_profiler::tracy_profiler(void (*prepareCpuZone)()) : m_prepareCpuZone(prepareCpuZone) {}

	void tracy_profiler::gpu_state_deleter::operator()(gpu_state * state) const
	{
		delete state;
	}

	void tracy_profiler::native_gpu_deleter::operator()(native_gpu * native) const
	{
		delete native;
	}

	std::unique_ptr<tracy_profiler::native_gpu> tracy_profiler::native_gpu::create([[maybe_unused]] rhi::device device)
	{
		void * context = nullptr;
		bool metal4	   = false;

#ifdef AZOTH_RHI_TRACY_METAL4
		if (const auto native = get_metal4_native_device(device); native)
		{
			context = detail_rhi::tracy_metal4_create(native.value().device, native.value().queue);
			metal4	= context != nullptr;
		}
#endif

#ifdef AZOTH_RHI_TRACY_METAL
		if (const auto native = get_metal_native_device(device); context == nullptr && native)
		{
			context = detail_rhi::tracy_metal_create(native.value().device);
		}
#endif

		if (context == nullptr)
		{
			return nullptr;
		}

		return std::make_unique<native_gpu>(context, metal4);
	}

	tracy_gpu_contexts tracy_profiler::configure_gpu(rhi::device device, const tracy_gpu_config & config)
	{
		shutdown_gpu();
		m_gpu.reset(gpu_state::create(device, config).release());
		if (config.nativeContext)
		{
			m_native.reset(native_gpu::create(device).release());
		}

		return {
			.own	= m_gpu != nullptr,
			.native = m_native != nullptr,
		};
	}

	std::unique_ptr<tracy_profiler::gpu_state> tracy_profiler::gpu_state::create(rhi::device device, const tracy_gpu_config & config)
	{
		const std::uint32_t frameSlots	   = config.frameSlots;
		const std::uint32_t queriesPerSlot = config.queriesPerSlot;
		const queue_type queueType		   = config.queueType;

		if (!device.is_valid() || frameSlots == 0 || queriesPerSlot < 2 || queriesPerSlot % 2 != 0 || queriesPerSlot > 65536 ||
			frameSlots > 65536 / queriesPerSlot)
		{
			return nullptr;
		}

		const auto & caps = device.get_caps();
		if (!caps.supportsTimestampQueries || !caps.supportsTimestampCalibration || (caps.supportsOrderedTimestamps && !caps.supportsTimestampWritesInScope) ||
			(!caps.supportsOrderedTimestamps && (queueType != queue_type::eGraphics || caps.timestampValidBits != 64)) || caps.timestampValidBits == 0 ||
			caps.timestampValidBits > 64)
		{
			return nullptr;
		}

		const auto calibration = device.calibrate_timestamp_with_result(queueType);
		if (!calibration || !calibration.value().calibrated || !(calibration.value().gpuPeriodNanoseconds > 0.0f))
		{
			return nullptr;
		}

		auto gpu			= std::make_unique<gpu_state>();
		gpu->device			= device;
		gpu->slotCount		= frameSlots;
		gpu->queriesPerSlot = queriesPerSlot;
		gpu->queueType		= queueType;
		gpu->validBits		= caps.timestampValidBits;
		gpu->ordered		= caps.supportsOrderedTimestamps;
		gpu->writesInScope	= caps.supportsTimestampWritesInScope;
		gpu->name			= "Azoth RHI ";
		gpu->name.append(device.get_graphics_api_name());

		switch (queueType)
		{
		case queue_type::eGraphics: gpu->name.append(" graphics"); break;
		case queue_type::eCompute:	gpu->name.append(" compute"); break;
		case queue_type::eCopy:		gpu->name.append(" copy"); break;
		}

		if (!gpu->ordered && !gpu->writesInScope)
		{
			gpu->name.append(" (whole passes)");
		}

		query_pool_desc poolDesc{};
		poolDesc.type		= query_type::eTimestamp;
		poolDesc.queryCount = frameSlots * queriesPerSlot;
		poolDesc.debugName	= "Tracy GPU timestamps";
		const auto pool		= device.create_query_pool_with_result(poolDesc);
		if (!pool)
		{
			return nullptr;
		}

		gpu->pool = pool.value();

		buffer_desc bufferDesc{};
		bufferDesc.size		 = static_cast<std::uint64_t>(poolDesc.queryCount) * sizeof(std::uint64_t);
		bufferDesc.usage	 = buffer_usage::eCopyDst;
		bufferDesc.memory	 = memory_usage::eCpuReadback;
		bufferDesc.debugName = "Tracy GPU readback";
		const auto readback	 = device.create_buffer_with_result(bufferDesc);
		if (!readback)
		{
			return nullptr;
		}

		gpu->readback = readback.value();

		map_desc mapDesc{};
		mapDesc.size	  = bufferDesc.size;
		const auto mapped = device.map_with_result(gpu->readback, mapDesc);
		if (!mapped || mapped.value().data == nullptr || mapped.value().size < bufferDesc.size)
		{
			return nullptr;
		}

		gpu->mapped = static_cast<std::uint64_t *>(mapped.value().data);
		gpu->slots	= std::make_unique<gpu_state::slot[]>(frameSlots);
		for (std::uint32_t slot = 0; slot < frameSlots; ++slot)
		{
			gpu->slots[slot].pairs = std::make_unique<gpu_state::pair[]>(queriesPerSlot / 2);
		}

		gpu->events.reserve(queriesPerSlot);
		const auto context = tracy::NextGpuContextId();
		if (context == tracy::InvalidGpuContextId)
		{
			return nullptr;
		}

		gpu->context		= static_cast<std::uint8_t>(context);
		gpu->previousCpu	= calibration.value().cpuTimestampNanoseconds;
		gpu->anchor			= calibration.value().gpuTimestamp;
		gpu->extendedAnchor = std::bit_cast<std::int64_t>(gpu->anchor);

		return gpu;
	}

	bool tracy_profiler::initializeGpu(rhi::device device, command_list & list)
	{
		return list.is_valid() &&
			   configure_gpu(device,
				   {
					   .frameSlots = 1,
					   .queueType  = list.queue_type(),
				   })
				   .own &&
			   begin_frame_gpu(list, 0);
	}

	void tracy_profiler::shutdownGpu()
	{
		m_native.reset();
		m_gpu.reset();
	}

	bool tracy_profiler::begin_frame_gpu(command_list & list, std::uint32_t frameSlot)
	{
		if (!m_gpu || frameSlot >= m_gpu->slotCount || !list.is_valid() || list.queue_type() != m_gpu->queueType)
		{
			return false;
		}

		auto & slot = m_gpu->slots[frameSlot];
		if (slot.pending || slot.recording || m_gpu->active != gpu_state::Invalid)
		{
			return false;
		}

		m_gpu->clear(slot);
		slot.connection = connection_id();

		if (!m_gpu->collects())
		{
			return false;
		}

		slot.publish = tracy::GetProfiler().IsConnected();
		if (slot.publish && !m_gpu->announce_connection())
		{
			return false;
		}

		if (!m_gpu->ordered)
		{
			const auto calibration = m_gpu->device.calibrate_timestamp_with_result(m_gpu->queueType);
			if (!calibration || !calibration.value().calibrated)
			{
				return false;
			}

			slot.minimumGpuTime = calibration.value().gpuTimestamp;
		}

		const auto slotBytes = static_cast<std::uint64_t>(m_gpu->queriesPerSlot) * sizeof(std::uint64_t);

		// A resolve that writes nothing must not leave the last frame's stamps in the slot.
		std::fill_n(m_gpu->mapped + static_cast<std::size_t>(frameSlot) * m_gpu->queriesPerSlot, m_gpu->queriesPerSlot, std::uint64_t{ 0 });
		slot.recording = m_gpu->device.flush_mapped_range(m_gpu->readback, frameSlot * slotBytes, slotBytes) &&
						 list.reset_query_pool(m_gpu->pool, frameSlot * m_gpu->queriesPerSlot, m_gpu->queriesPerSlot);
		if (slot.recording)
		{
			m_gpu->active = frameSlot;
		}

		return slot.recording;
	}

	void tracy_profiler::beginGpuZone(command_list & list, const zone_location & location)
	{
		if (m_native && m_native->takes(list))
		{
			push_profile_zone(list, m_native->context, connected() ? intern_location(location, true) : nullptr);
		}

		if (!m_gpu || m_gpu->active == gpu_state::Invalid || !list.is_valid() || list.queue_type() != m_gpu->queueType)
		{
			return;
		}

		auto & slot = m_gpu->slots[m_gpu->active];
		if (!slot.recording || !m_gpu->collects() || slot.connection != connection_id())
		{
			return;
		}

		auto * commands = m_gpu->find_list(slot, list, true);
		if (commands == nullptr)
		{
			return;
		}

		if (commands->skipped != 0)
		{
			++commands->skipped;
			return;
		}

		m_gpu->disarm(slot, *commands, list);
		const auto index = m_gpu->allocate_pair(slot);
		if (index == gpu_state::Invalid)
		{
			++commands->skipped;
			m_gpu->arm(slot, *commands, list);
			return;
		}

		auto & pair		= slot.pairs[index];
		pair.name		= location.name != nullptr ? location.name : "";
		pair.file		= location.file != nullptr ? location.file : "";
		pair.line		= location.line;
		pair.color		= location.color;
		pair.list		= static_cast<std::uint32_t>(commands - slot.lists.data());
		pair.parent		= commands->top;
		pair.beginOrder = commands->order++;
		pair.thread		= tracy::GetThreadHandle();
		pair.cpuBegin	= tracy::Profiler::GetTime();
		commands->top	= index;

		if (m_gpu->ordered)
		{
			pair.written = list.write_timestamp(m_gpu->pool, m_gpu->active * m_gpu->queriesPerSlot + 2 * index, stage::eAllCommands);
		}
		else if (commands->rendering == gpu_state::Invalid)
		{
			m_gpu->arm(slot, *commands, list);
		}
		else
		{
			pair.claimed = true;
			pair.inScope = m_gpu->writesInScope && list.write_timestamp(m_gpu->pool, m_gpu->active * m_gpu->queriesPerSlot + 2 * index, stage::eAllCommands);
			pair.widened = pair.inScope ? gpu_state::Invalid : commands->rendering;
			pair.written = true;
		}
	}

	void tracy_profiler::endGpuZone(command_list & list)
	{
		if (m_native && m_native->takes(list))
		{
			pop_profile_zone(list);
		}

		if (!m_gpu || m_gpu->active == gpu_state::Invalid || !list.is_valid() || list.queue_type() != m_gpu->queueType)
		{
			return;
		}

		auto & slot = m_gpu->slots[m_gpu->active];
		if (!slot.recording)
		{
			return;
		}

		auto * commands = m_gpu->find_list(slot, list, false);
		if (commands == nullptr)
		{
			return;
		}

		if (commands->skipped != 0)
		{
			--commands->skipped;
			return;
		}

		if (commands->top == gpu_state::Invalid)
		{
			return;
		}

		const auto index = commands->top;
		auto & pair		 = slot.pairs[index];
		m_gpu->disarm(slot, *commands, list);
		commands->top = pair.parent;
		if (!m_gpu->ordered)
		{
			if (pair.inScope && !pair.closed && commands->rendering != gpu_state::Invalid)
			{
				pair.endOrder = commands->order++;
				pair.cpuEnd	  = tracy::Profiler::GetTime();
				pair.closed	  = list.write_timestamp(m_gpu->pool, m_gpu->active * m_gpu->queriesPerSlot + 2 * index + 1, stage::eAllCommands);
				pair.inScope  = false;
			}
			else if (pair.widened != gpu_state::Invalid && !pair.closed)
			{
				gpu_state::close_widened(*commands, pair);
			}

			m_gpu->arm(slot, *commands, list);

			return;
		}

		pair.endOrder = commands->order++;
		pair.cpuEnd	  = tracy::Profiler::GetTime();
		pair.closed	  = pair.written && list.write_timestamp(m_gpu->pool, m_gpu->active * m_gpu->queriesPerSlot + 2 * index + 1, stage::eAllCommands);
	}

	bool tracy_profiler::prepareRenderingTimestamps(command_list & list, rendering_timestamp_writes & writes)
	{
		if (!m_gpu || m_gpu->ordered || m_gpu->active == gpu_state::Invalid || !list.is_valid() || list.queue_type() != m_gpu->queueType)
		{
			return false;
		}

		auto & slot = m_gpu->slots[m_gpu->active];
		if (!slot.recording || !m_gpu->collects() || slot.connection != connection_id())
		{
			return false;
		}

		auto * commands = m_gpu->find_list(slot, list, false);
		if (commands == nullptr || commands->top == gpu_state::Invalid || commands->rendering != gpu_state::Invalid || commands->skipped != 0)
		{
			return false;
		}

		m_gpu->disarm(slot, *commands, list);
		const auto index = m_gpu->segment_pair(slot, *commands);
		if (index == gpu_state::Invalid)
		{
			return false;
		}

		auto & pair			= slot.pairs[index];
		pair.claimed		= true;
		pair.inScope		= false;
		pair.widened		= gpu_state::Invalid;
		pair.rendered		= true;
		pair.written		= false;
		pair.closed			= false;
		pair.resolved		= false;
		pair.thread			= tracy::GetThreadHandle();
		pair.beginOrder		= commands->order++;
		pair.cpuBegin		= tracy::Profiler::GetTime();
		commands->rendering = index;
		writes				= {
			.pool		= m_gpu->pool,
			.beginQuery = m_gpu->active * m_gpu->queriesPerSlot + 2 * index,
			.endQuery	= m_gpu->active * m_gpu->queriesPerSlot + 2 * index + 1,
		};

		return true;
	}

	void tracy_profiler::beginRenderingResult(command_list & list, bool success)
	{
		if (!m_gpu || m_gpu->ordered || m_gpu->active == gpu_state::Invalid)
		{
			return;
		}

		auto & slot		= m_gpu->slots[m_gpu->active];
		auto * commands = m_gpu->find_list(slot, list, false);
		if (commands == nullptr || commands->rendering == gpu_state::Invalid)
		{
			return;
		}

		slot.pairs[commands->rendering].written = success;
		if (!success)
		{
			const auto index	= commands->rendering;
			commands->rendering = gpu_state::Invalid;
			m_gpu->release_segment(slot, *commands, index);
			m_gpu->arm(slot, *commands, list);
		}
	}

	void tracy_profiler::endRenderingResult(command_list & list, bool success)
	{
		if (!m_gpu || m_gpu->ordered || m_gpu->active == gpu_state::Invalid)
		{
			return;
		}

		auto & slot		= m_gpu->slots[m_gpu->active];
		auto * commands = m_gpu->find_list(slot, list, false);
		if (commands == nullptr || commands->rendering == gpu_state::Invalid)
		{
			return;
		}

		for (auto open = commands->top; open != gpu_state::Invalid; open = slot.pairs[open].parent)
		{
			auto & inside = slot.pairs[open];
			if (inside.closed || (!inside.inScope && inside.widened != commands->rendering))
			{
				continue;
			}

			inside.inScope = false;
			inside.widened = commands->rendering;
			gpu_state::close_widened(*commands, inside);
		}

		auto & pair			= slot.pairs[commands->rendering];
		pair.closed			= pair.written && success;
		pair.endOrder		= commands->order++;
		pair.cpuEnd			= tracy::Profiler::GetTime();
		commands->rendering = gpu_state::Invalid;
		m_gpu->arm(slot, *commands, list);
	}

	void tracy_profiler::collectGpu(command_list & list)
	{
		if (!m_gpu || m_gpu->active == gpu_state::Invalid || !list.is_valid() || list.queue_type() != m_gpu->queueType)
		{
			return;
		}

		auto & slot = m_gpu->slots[m_gpu->active];
		if (!slot.recording)
		{
			return;
		}

		if (auto * commands = m_gpu->find_list(slot, list, false); commands != nullptr)
		{
			m_gpu->disarm(slot, *commands, list);
		}

		for (std::uint32_t index = 0; index < slot.count.load(std::memory_order_relaxed); ++index)
		{
			auto & pair		 = slot.pairs[index];
			const auto first = m_gpu->active * m_gpu->queriesPerSlot + 2 * index;
			pair.resolved =
				pair.closed && (pair.widened != gpu_state::Invalid ||
								   list.resolve_query_data(m_gpu->pool, first, 2, m_gpu->readback, static_cast<std::uint64_t>(first) * sizeof(std::uint64_t)));
		}

		slot.recording = false;
	}

	bool tracy_profiler::submit_gpu(std::uint32_t frameSlot, std::span<const command_list * const> lists)
	{
		if (!m_gpu || frameSlot >= m_gpu->slotCount)
		{
			return false;
		}

		auto & slot = m_gpu->slots[frameSlot];
		if (slot.recording || slot.pending || m_gpu->active != frameSlot)
		{
			return false;
		}

		for (const auto * list : lists)
		{
			if (list == nullptr || !list->is_valid() || list->queue_type() != m_gpu->queueType)
			{
				return false;
			}
		}

		for (const auto & recorded : slot.lists)
		{
			const auto * list = recorded.commands.load(std::memory_order_relaxed);
			if (list != nullptr && std::ranges::find(lists, list) == lists.end())
			{
				return false;
			}
		}

		if (slot.count.load(std::memory_order_relaxed) == 0)
		{
			abandon_gpu(frameSlot);
			return true;
		}

		slot.submittedCount = 0;
		for (const auto * list : lists)
		{
			if (m_gpu->find_list(slot, *list, false) == nullptr)
			{
				continue;
			}

			for (std::uint32_t index = 0; index < slot.submittedCount; ++index)
			{
				if (slot.submitted[index] == list)
				{
					return false;
				}
			}

			slot.submitted[slot.submittedCount++] = list;
		}

		slot.pending  = true;
		m_gpu->active = gpu_state::Invalid;

		return true;
	}

	void tracy_profiler::abandon_gpu(std::uint32_t frameSlot)
	{
		if (!m_gpu || frameSlot >= m_gpu->slotCount)
		{
			return;
		}

		m_gpu->clear(m_gpu->slots[frameSlot]);
		if (m_gpu->active == frameSlot)
		{
			m_gpu->active = gpu_state::Invalid;
		}
	}

	void tracy_profiler::observe_gpu_zones(gpu_zone_observer observer, void * user)
	{
		if (!m_gpu)
		{
			return;
		}

		m_gpu->observer		= observer;
		m_gpu->observerUser = user;
	}

	void tracy_profiler::abandon_gpu()
	{
		if (!m_gpu)
		{
			return;
		}

		for (std::uint32_t slot = 0; slot < m_gpu->slotCount; ++slot)
		{
			abandon_gpu(slot);
		}
	}

	std::size_t tracy_profiler::retire_gpu()
	{
		if (!m_gpu)
		{
			if (m_native)
			{
				m_native->collect();
			}

			return 0;
		}

		std::size_t collected = 0;
		for (std::uint32_t slot = 0; slot < m_gpu->slotCount; ++slot)
		{
			collected += retire_gpu(slot);
		}

		return collected;
	}

	std::size_t tracy_profiler::retire_gpu(std::uint32_t frameSlot)
	{
		if (m_native)
		{
			m_native->collect();
		}

		if (!m_gpu || frameSlot >= m_gpu->slotCount)
		{
			return 0;
		}

		auto & gpu	= *m_gpu;
		auto & slot = gpu.slots[frameSlot];
		if (!slot.pending)
		{
			return 0;
		}

		const auto byteOffset = static_cast<std::uint64_t>(frameSlot) * gpu.queriesPerSlot * sizeof(std::uint64_t);
		if (!gpu.collects() || slot.connection != connection_id() ||
			!gpu.device.invalidate_mapped_range(gpu.readback, byteOffset, static_cast<std::uint64_t>(gpu.queriesPerSlot) * sizeof(std::uint64_t)))
		{
			abandon_gpu(frameSlot);
			return 0;
		}

		const auto calibration = gpu.device.calibrate_timestamp_with_result(gpu.queueType);
		if (!gpu.ordered && (!calibration || !calibration.value().calibrated || calibration.value().gpuTimestamp < slot.minimumGpuTime))
		{
			abandon_gpu(frameSlot);
			return 0;
		}

		const auto mask = gpu.validBits == 64 ? ~std::uint64_t{ 0 } : (std::uint64_t{ 1 } << gpu.validBits) - 1;
		for (std::uint32_t index = 0; index < slot.count.load(std::memory_order_relaxed); ++index)
		{
			auto & pair = slot.pairs[index];
			if (!pair.resolved)
			{
				continue;
			}

			if (pair.widened != gpu_state::Invalid)
			{
				pair.resolved = slot.pairs[pair.widened].resolved;
				continue;
			}

			const auto first	= frameSlot * gpu.queriesPerSlot + 2 * index;
			const auto begin	= gpu.mapped[first] & mask;
			const auto end		= gpu.mapped[first + 1] & mask;
			const auto delta	= (end - begin) & mask;
			const auto inverted = delta >= (std::uint64_t{ 1 } << (gpu.validBits - 1));

			// An unordered device may stamp a begin after its end. That zone is emitted at zero length.
			pair.clamped  = inverted && !gpu.ordered;
			pair.resolved = gpu_state::answered(gpu.mapped[first]) && gpu_state::answered(gpu.mapped[first + 1]) &&
							(gpu.ordered ? !inverted : begin > slot.minimumGpuTime && (pair.clamped ? begin : end) <= calibration.value().gpuTimestamp);
		}

		std::size_t collected = 0;
		for (std::uint32_t submitted = 0; submitted < slot.submittedCount; ++submitted)
		{
			const auto * commands = gpu.find_list(slot, *slot.submitted[submitted], false);
			if (commands == nullptr)
			{
				continue;
			}

			const auto listIndex = static_cast<std::uint32_t>(commands - slot.lists.data());
			gpu.events.clear();
			for (std::uint32_t index = 0; index < slot.count.load(std::memory_order_relaxed); ++index)
			{
				const auto & pair = slot.pairs[index];
				if (!pair.resolved || pair.list != listIndex)
				{
					continue;
				}

				bool ancestorsValid = true;
				for (auto parent = gpu.ordered ? pair.parent : gpu_state::Invalid; parent != gpu_state::Invalid; parent = slot.pairs[parent].parent)
				{
					ancestorsValid = ancestorsValid && slot.pairs[parent].resolved;
				}

				if (!ancestorsValid)
				{
					continue;
				}

				gpu.events.emplace_back(pair.beginOrder, 2 * index);
				gpu.events.emplace_back(pair.endOrder, 2 * index + 1);
				++collected;

				if (gpu.observer != nullptr)
				{
					const auto timedPair = pair.widened != gpu_state::Invalid ? pair.widened : index;
					const auto stamps	 = frameSlot * gpu.queriesPerSlot + 2 * timedPair;
					gpu.observer(gpu.observerUser,
						{
							.name	   = pair.name.c_str(),
							.begin	   = gpu.mapped[stamps],
							.end	   = gpu.mapped[stamps + (slot.pairs[timedPair].clamped ? 0 : 1)],
							.rendering = pair.rendered,
						});
				}
			}

			std::ranges::sort(gpu.events);

			if (!slot.publish || !tracy::GetProfiler().IsConnected())
			{
				continue;
			}

			for (const auto & [order, event] : gpu.events)
			{
				AZO_DISCARD(order);

				const auto & pair	 = slot.pairs[event / 2];
				const auto query	 = static_cast<std::uint16_t>(frameSlot * gpu.queriesPerSlot + event);
				const auto timedPair = pair.widened != gpu_state::Invalid ? pair.widened : event / 2;
				const auto timed	 = frameSlot * gpu.queriesPerSlot + 2 * timedPair + (slot.pairs[timedPair].clamped ? 0 : event % 2);
				auto * item			 = tracy::Profiler::QueueSerial();
				if (event % 2 == 0)
				{
					gpu.zoneName.assign(pair.rendered ? "Rendering: " : "");
					gpu.zoneName.append(pair.name);
					const auto source = ___tracy_alloc_srcloc_name(
						pair.line, pair.file.c_str(), pair.file.size(), nullptr, 0, gpu.zoneName.c_str(), gpu.zoneName.size(), pair.color);
					tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuZoneBeginAllocSrcLocSerial);
					tracy::MemWrite(&item->gpuZoneBegin.cpuTime, pair.cpuBegin);
					tracy::MemWrite(&item->gpuZoneBegin.srcloc, source);
					tracy::MemWrite(&item->gpuZoneBegin.thread, pair.thread);
					tracy::MemWrite(&item->gpuZoneBegin.queryId, query);
					tracy::MemWrite(&item->gpuZoneBegin.context, gpu.context);
				}
				else
				{
					tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuZoneEndSerial);
					tracy::MemWrite(&item->gpuZoneEnd.cpuTime, pair.cpuEnd);
					tracy::MemWrite(&item->gpuZoneEnd.thread, std::uint32_t{ 0 });
					tracy::MemWrite(&item->gpuZoneEnd.queryId, query);
					tracy::MemWrite(&item->gpuZoneEnd.context, gpu.context);
				}

				tracy::Profiler::QueueSerialFinish();
				___tracy_emit_gpu_time_serial({
					.gpuTime = gpu.extend(gpu.mapped[timed]),
					.queryId = query,
					.context = gpu.context,
				});
			}
		}

		if (slot.publish && tracy::GetProfiler().IsConnected() && calibration && calibration.value().calibrated &&
			calibration.value().cpuTimestampNanoseconds > gpu.previousCpu)
		{
			const auto time	 = gpu.extend(calibration.value().gpuTimestamp);
			const auto delta = calibration.value().cpuTimestampNanoseconds - gpu.previousCpu;
			if (time > gpu.extendedAnchor && delta <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
			{
				___tracy_emit_gpu_calibration_serial({ time, static_cast<std::int64_t>(delta), gpu.context });
				gpu.anchor		   = calibration.value().gpuTimestamp;
				gpu.extendedAnchor = time;
				gpu.previousCpu	   = calibration.value().cpuTimestampNanoseconds;
			}
		}

		abandon_gpu(frameSlot);

		return collected;
	}

	zone_token tracy_profiler::beginZoneToken(const zone_location & location)
	{
		if (m_prepareCpuZone != nullptr)
			m_prepareCpuZone();

		if (!connected())
		{
			return {};
		}

		const std::uint64_t srcloc =
			___tracy_alloc_srcloc_name(location.line, location.file, length(location.file), nullptr, 0, location.name, length(location.name), location.color);

		const auto zone = location.callstackDepth != 0 ? ___tracy_emit_zone_begin_alloc_callstack(srcloc, static_cast<std::int32_t>(location.callstackDepth), 1)
													   : ___tracy_emit_zone_begin_alloc(srcloc, 1);
		zone_token token
		{
			.value		= zone.id | (static_cast<std::uint64_t>(zone.active != 0) << 32),
			.connection = 0,
		};

#ifdef TRACY_ON_DEMAND
		token.connection = zone.connectionId;
#endif

		return token;
	}

	void tracy_profiler::endZoneToken(zone_token token)
	{
		___tracy_emit_zone_end(zone_context(token));
	}

	bool tracy_profiler::zoneActive(zone_token token)
	{
		return (token.value >> 32) != 0;
	}

	void tracy_profiler::zoneText(zone_token token, c_string text, std::size_t size)
	{
		if (text != nullptr && zone_active(token))
		{
			___tracy_emit_zone_text(zone_context(token), text, std::min(size, MaxTextSize));
		}
	}

	void tracy_profiler::zoneValue(zone_token token, std::uint64_t value)
	{
		___tracy_emit_zone_value(zone_context(token), value);
	}

	void tracy_profiler::zoneColor(zone_token token, std::uint32_t color)
	{
		___tracy_emit_zone_color(zone_context(token), color);
	}

	void tracy_profiler::beginZone(const zone_location & location)
	{
		g_TlZoneStack.push_back(begin_zone_token(location));
	}

	void tracy_profiler::endZone()
	{
		if (g_TlZoneStack.empty())
		{
			return;
		}

		end_zone_token(g_TlZoneStack.back());
		g_TlZoneStack.pop_back();
	}

	void tracy_profiler::plotValue(c_string name, std::int64_t value)
	{
		if (name == nullptr)
		{
			return;
		}

		TracyPlot(intern_name(name), value);
	}

	void tracy_profiler::gpuAllocate(const void * address, std::uint64_t size, c_string pool)
	{
		if (address == nullptr || pool == nullptr)
		{
			return;
		}

		TracyAllocN(address, static_cast<std::size_t>(size), intern_name(pool));
	}

	void tracy_profiler::gpuFree(const void * address, c_string pool)
	{
		if (address == nullptr || pool == nullptr)
		{
			return;
		}

		TracyFreeN(address, intern_name(pool));
	}

	void tracy_profiler::plotConfig(c_string name, plot_format format, bool step, bool fill, std::uint32_t color)
	{
		if (name == nullptr)
		{
			return;
		}

		auto type = tracy::PlotFormatType::Number;
		switch (format)
		{
		case plot_format::eNumber:	   type = tracy::PlotFormatType::Number; break;
		case plot_format::eMemory:	   type = tracy::PlotFormatType::Memory; break;
		case plot_format::ePercentage: type = tracy::PlotFormatType::Percentage; break;
		}

		TracyPlotConfig(intern_name(name), type, step, fill, color);
	}

	void tracy_profiler::logMessage(message_severity severity, c_string text, std::size_t size, std::uint32_t color, std::uint32_t callstackDepth)
	{
		if (text == nullptr)
		{
			return;
		}

		auto level = tracy::MessageSeverity::Info;
		switch (severity)
		{
		case message_severity::eTrace:	 level = tracy::MessageSeverity::Trace; break;
		case message_severity::eDebug:	 level = tracy::MessageSeverity::Debug; break;
		case message_severity::eInfo:	 level = tracy::MessageSeverity::Info; break;
		case message_severity::eWarning: level = tracy::MessageSeverity::Warning; break;
		case message_severity::eError:	 level = tracy::MessageSeverity::Error; break;
		case message_severity::eFatal:	 level = tracy::MessageSeverity::Fatal; break;
		}

		TracyLogString(level, color, static_cast<std::int32_t>(callstackDepth), std::min(size, MaxTextSize), text);
	}

	void tracy_profiler::appInfo(c_string text, std::size_t size)
	{
		if (text != nullptr)
		{
			TracyAppInfo(text, std::min(size, MaxTextSize));
		}
	}

	void tracy_profiler::gpuAllocateCallstack(const void * address, std::uint64_t size, c_string pool, std::uint32_t callstackDepth)
	{
		if (address == nullptr || pool == nullptr)
		{
			return;
		}

		TracyAllocNS(address, static_cast<std::size_t>(size), static_cast<std::int32_t>(callstackDepth), intern_name(pool));
	}

	void tracy_profiler::gpuDiscard(c_string pool)
	{
		if (pool != nullptr)
		{
			TracyMemoryDiscard(intern_name(pool));
		}
	}

	std::uint64_t tracy_profiler::beginSection(std::uint16_t category, c_string name)
	{
		return TracySectionEnterCategory(category, "%s", name != nullptr ? name : "");
	}

	void tracy_profiler::endSection(std::uint64_t section)
	{
		TracySectionLeave(static_cast<std::uint32_t>(section));
	}

	void tracy_profiler::nameSectionCategory(std::uint16_t category, c_string name)
	{
		TracySectionSetup(category, "%s", name != nullptr ? name : "");
	}

	void tracy_profiler::lockBefore(lock_site & site)
	{
		__tracy_lockable_context_data * context = lock_context(site);
		g_TlLockReported						= context != nullptr && ___tracy_before_lock_lockable_ctx(context) != 0;
	}

	void tracy_profiler::lockAfter(lock_site & site)
	{
		if (std::exchange(g_TlLockReported, false))
		{
			___tracy_after_lock_lockable_ctx(static_cast<__tracy_lockable_context_data *>(site.handle.load(std::memory_order_acquire)));
		}
	}

	void tracy_profiler::lockAfterTry(lock_site & site, bool acquired)
	{
		if (__tracy_lockable_context_data * context = lock_context(site); context != nullptr)
		{
			___tracy_after_try_lock_lockable_ctx(context, acquired ? 1 : 0);
		}
	}

	void tracy_profiler::lockBeforeUnlock(lock_site & site)
	{
		if (site.owner.load(std::memory_order_acquire) != &LockOwnerKey)
		{
			return;
		}

		if (void * handle = site.handle.load(std::memory_order_acquire); handle != nullptr)
		{
			___tracy_before_unlock_lockable_ctx(static_cast<__tracy_lockable_context_data *>(handle));
		}
	}

	void tracy_profiler::lockTerminate(lock_site & site)
	{
		if (site.owner.load(std::memory_order_acquire) != &LockOwnerKey)
		{
			return;
		}

		if (void * handle = site.handle.exchange(nullptr, std::memory_order_acq_rel); handle != nullptr)
		{
			___tracy_terminate_lockable_ctx(static_cast<__tracy_lockable_context_data *>(handle));
		}
	}

	void tracy_profiler::enterFiber([[maybe_unused]] const fiber_id fiber, [[maybe_unused]] const c_string name)
	{
#ifdef TRACY_FIBERS
		if (m_prepareCpuZone == nullptr)
		{
			TracyFiberEnter(intern_fiber_name(fiber, name));
		}
#endif
	}

	void tracy_profiler::leaveFiber([[maybe_unused]] const fiber_id fiber)
	{
#ifdef TRACY_FIBERS
		if (m_prepareCpuZone == nullptr)
		{
			TracyFiberLeave;
		}
#endif
	}

} // namespace azo::rhi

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
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/core/stl/vector.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <mutex>
#include <new>
#include <semaphore>
#include <string>
#include <unordered_map>
#include <utility>

namespace azo::rhi::test
{

	struct scheduler final
	{
		std::atomic<std::size_t> created{ 0 };
		std::atomic<std::size_t> destroyed{ 0 };
		std::atomic<std::size_t> acquired{ 0 };

		std::atomic<std::size_t> held{ 0 };
		std::atomic<std::size_t> peakHeld{ 0 };

		std::atomic<std::uint64_t> fiber{ 0 };

		[[nodiscard]] sync_ops ops() AZO_NOEXCEPT
		{
			return sync_ops{
				.context = this,
				.create =
					[](void * context) AZO_NOEXCEPT
				{
					static_cast<scheduler *>(context)->created.fetch_add(1, std::memory_order_relaxed);
					return static_cast<void *>(new std::binary_semaphore(1));
				},
				.destroy =
					[](void * context, void * lock) AZO_NOEXCEPT
				{
					static_cast<scheduler *>(context)->destroyed.fetch_add(1, std::memory_order_relaxed);
					delete static_cast<std::binary_semaphore *>(lock);
				},
				.acquire =
					[](void * context, void * lock) AZO_NOEXCEPT
				{
					auto * self = static_cast<scheduler *>(context);
					self->acquired.fetch_add(1, std::memory_order_relaxed);
					static_cast<std::binary_semaphore *>(lock)->acquire();

					const std::size_t now = self->held.fetch_add(1, std::memory_order_relaxed) + 1;
					std::size_t peak	  = self->peakHeld.load(std::memory_order_relaxed);
					while (now > peak && !self->peakHeld.compare_exchange_weak(peak, now, std::memory_order_relaxed))
					{
					}
				},
				.tryAcquire =
					[](void *, void * lock) AZO_NOEXCEPT
				{
					return static_cast<std::binary_semaphore *>(lock)->try_acquire();
				},
				.release =
					[](void * context, void * lock) AZO_NOEXCEPT
				{
					static_cast<scheduler *>(context)->held.fetch_sub(1, std::memory_order_relaxed);
					static_cast<std::binary_semaphore *>(lock)->release();
				},
				.currentFiber =
					[](void * context) AZO_NOEXCEPT
				{
					return fiber_id{ static_cast<scheduler *>(context)->fiber.load(std::memory_order_relaxed) };
				},
			};
		}
	};

	class recording_device_allocator final : public device_memory_allocator
	{
	public:
		bool allocate(rhi::device device, const memory_request & request, memory_span & out) override
		{
			const std::scoped_lock lock(m_mutex);

			requests.push_back(request);

			if (failNextAllocate)
			{
				failNextAllocate = false;
				++refusedAllocations;
				return false;
			}

			heap_desc heap{};
			heap.type		   = request.heapType;
			heap.size		   = request.size + request.alignment;
			heap.alignment	   = request.alignment;
			heap.allowBuffers  = request.forBuffer;
			heap.allowTextures = request.forTexture;
			heap.allowAliasing = request.allowAliasing;
			heap.debugName	   = "azoth.rhi.test.allocatorHeap";

			rhi::error error{};
			const heap_handle handle = device.create_heap(heap, error);
			if (!handle.is_valid())
			{
				++failedHeapCreations;
				return false;
			}

			m_heaps.push_back(handle);
			out = memory_span{
				.heap	  = handle,
				.offset	  = 0,
				.size	  = request.size,
				.userData = nullptr,
			};
			++grantedSpans;

			return true;
		}

		void free(rhi::device device, const memory_span & span) override
		{
			const std::scoped_lock lock(m_mutex);
			++returnedSpans;
			device.destroy(span.heap);
			azo::erase_if(m_heaps,
				[&span](const auto & heap)
				{
					return heap == span.heap;
				});
		}

		[[nodiscard]] memory_stats stats() const override
		{
			const std::scoped_lock lock(m_mutex);

			return memory_stats{
				.heapCount		 = m_heaps.size(),
				.reservedBytes	 = 0,
				.allocatedBytes	 = 0,
				.liveAllocations = grantedSpans - returnedSpans,
			};
		}

		[[nodiscard]] std::size_t outstanding_spans() const
		{
			const std::scoped_lock lock(m_mutex);

			return grantedSpans - returnedSpans;
		}

		[[nodiscard]] azo::vector<memory_request> seen_requests() const
		{
			const std::scoped_lock lock(m_mutex);

			return requests;
		}

		bool failNextAllocate = false;

		azo::vector<memory_request> requests;
		std::uint64_t grantedSpans		  = 0;
		std::uint64_t returnedSpans		  = 0;
		std::uint64_t refusedAllocations  = 0;
		std::uint64_t failedHeapCreations = 0;

	private:
		mutable std::mutex m_mutex;
		azo::vector<heap_handle> m_heaps;
	};

	class scoped_device_allocator final
	{
	public:
		explicit scoped_device_allocator(device_memory_allocator * allocator) AZO_NOEXCEPT : m_previous(get_device_memory_allocator())
		{
			set_device_memory_allocator(allocator);
		}

		scoped_device_allocator(const scoped_device_allocator &)			 = delete;
		scoped_device_allocator & operator=(const scoped_device_allocator &) = delete;
		scoped_device_allocator(scoped_device_allocator &&)					 = delete;
		scoped_device_allocator & operator=(scoped_device_allocator &&)		 = delete;

		~scoped_device_allocator()
		{
			set_device_memory_allocator(m_previous);
		}

	private:
		device_memory_allocator * m_previous = nullptr;
	};

	struct pass_timer final : rhi::profiler
	{
		using rhi::profiler::set_pass_timestamps;
	};

	struct profile_zones final : rhi::profiler
	{
		using rhi::profiler::pop_profile_zone;
		using rhi::profiler::push_profile_zone;
	};

	class recording_profiler final : public rhi::profiler
	{
	public:
		void begin_zone(const zone_location & location) override
		{
			const std::scoped_lock lock(m_mutex);
			++beginZoneCalls;
			++depth;
			maxDepth = depth > maxDepth ? depth : maxDepth;

			if (location.name != nullptr)
			{
				zoneNames.emplace_back(location.name);
			}

			zoneDepths.push_back(location.callstackDepth);
			everySiteHadFileAndLine = everySiteHadFileAndLine && location.file != nullptr && location.line != 0;
		}

		void end_zone() override
		{
			const std::scoped_lock lock(m_mutex);
			++endZoneCalls;
			--depth;
		}

		void plot(const c_string name, const std::int64_t value) override
		{
			const std::scoped_lock lock(m_mutex);
			plots.emplace_back(name != nullptr ? name : "", value);
		}

		void gpu_allocate(const void * address, const std::uint64_t size, const c_string pool) override
		{
			const std::scoped_lock lock(m_mutex);
			gpuAllocations.push_back(gpu_event{
				.address = address,
				.size	 = size,
				.pool	 = pool != nullptr ? pool : "",
			});
			gpuLog.emplace_back(true, gpuAllocations.back());
		}

		void gpu_free(const void * address, const c_string pool) override
		{
			const std::scoped_lock lock(m_mutex);
			gpuFrees.push_back(gpu_event{
				.address = address,
				.size	 = 0,
				.pool	 = pool != nullptr ? pool : "",
			});
			gpuLog.emplace_back(false, gpuFrees.back());
		}

		void enter_fiber(const fiber_id fiber, const c_string name) override
		{
			const std::scoped_lock lock(m_mutex);
			fiberEvents.push_back(fiber_event{
				.fiber	 = fiber,
				.name	 = name != nullptr ? name : "",
				.named	 = name != nullptr,
				.entered = true,
			});
		}

		void leave_fiber(const fiber_id fiber) override
		{
			const std::scoped_lock lock(m_mutex);
			fiberEvents.push_back(fiber_event{
				.fiber	 = fiber,
				.entered = false,
			});
		}

		[[nodiscard]] bool zone_active([[maybe_unused]] const zone_token token) override
		{
			const std::scoped_lock lock(m_mutex);

			return zonesActive;
		}

		void zone_text([[maybe_unused]] const zone_token token, const c_string text, const std::size_t size) override
		{
			const std::scoped_lock lock(m_mutex);
			zoneTexts.emplace_back(text != nullptr ? text : "", text != nullptr ? size : 0);
		}

		void zone_value([[maybe_unused]] const zone_token token, const std::uint64_t value) override
		{
			const std::scoped_lock lock(m_mutex);
			zoneValues.push_back(value);
		}

		void zone_color([[maybe_unused]] const zone_token token, const std::uint32_t color) override
		{
			const std::scoped_lock lock(m_mutex);
			zoneColors.push_back(color);
		}

		void plot_config(const c_string name, const plot_format format, const bool step, const bool fill, const std::uint32_t color) override
		{
			const std::scoped_lock lock(m_mutex);
			plotConfigs.push_back(plot_config_event{
				.name	= name != nullptr ? name : "",
				.format = format,
				.step	= step,
				.fill	= fill,
				.color	= color,
			});
		}

		void message(const message_severity severity, const c_string text, const std::size_t size, const std::uint32_t color,
			const std::uint32_t callstackDepth) override
		{
			const std::scoped_lock lock(m_mutex);
			messages.push_back(message_event{
				.severity		= severity,
				.text			= std::string(text != nullptr ? text : "", text != nullptr ? size : 0),
				.color			= color,
				.callstackDepth = callstackDepth,
			});
		}

		void app_info(const c_string text, const std::size_t size) override
		{
			const std::scoped_lock lock(m_mutex);
			appInfos.emplace_back(text != nullptr ? text : "", text != nullptr ? size : 0);
		}

		void gpu_allocate_callstack(const void * address, const std::uint64_t size, const c_string pool, const std::uint32_t callstackDepth) override
		{
			gpu_allocate(address, size, pool);

			const std::scoped_lock lock(m_mutex);
			allocationDepths.push_back(callstackDepth);
		}

		void gpu_discard(const c_string pool) override
		{
			const std::scoped_lock lock(m_mutex);
			discards.emplace_back(pool != nullptr ? pool : "");
		}

		[[nodiscard]] std::uint64_t begin_section(const std::uint16_t category, const c_string name) override
		{
			const std::scoped_lock lock(m_mutex);
			sections.emplace_back(category, name != nullptr ? name : "");

			return sections.size();
		}

		void end_section(const std::uint64_t section) override
		{
			const std::scoped_lock lock(m_mutex);
			endedSections.push_back(section);
		}

		void name_section_category(const std::uint16_t category, const c_string name) override
		{
			const std::scoped_lock lock(m_mutex);
			sectionCategories.emplace_back(category, name != nullptr ? name : "");
		}

		void lock_before(lock_site & site) override
		{
			record_lock(site, lock_step::eBefore, false);
		}

		void lock_after(lock_site & site) override
		{
			record_lock(site, lock_step::eAfter, true);
		}

		void lock_after_try(lock_site & site, const bool acquired) override
		{
			record_lock(site, lock_step::eAfterTry, acquired);
		}

		void lock_before_unlock(lock_site & site) override
		{
			record_lock(site, lock_step::eBeforeUnlock, false);
		}

		void lock_terminate(lock_site & site) override
		{
			record_lock(site, lock_step::eTerminate, false);
		}

		enum class lock_step : std::uint8_t
		{
			eBefore,
			eAfter,
			eAfterTry,
			eBeforeUnlock,
			eTerminate,
		};

		struct lock_event final
		{
			const lock_site * site = nullptr;
			std::string name;
			lock_step step = lock_step::eBefore;
			bool acquired  = false;
		};

		struct plot_config_event final
		{
			std::string name;
			plot_format format	= plot_format::eNumber;
			bool step			= false;
			bool fill			= false;
			std::uint32_t color = 0;
		};

		struct message_event final
		{
			message_severity severity = message_severity::eInfo;
			std::string text;
			std::uint32_t color			 = 0;
			std::uint32_t callstackDepth = 0;
		};

		struct gpu_event final
		{
			const void * address = nullptr;
			std::uint64_t size	 = 0;
			std::string pool;
		};

		struct fiber_event final
		{
			fiber_id fiber{};
			std::string name;
			bool named	 = false;
			bool entered = false;
		};

		std::mutex m_mutex;
		azo::vector<std::string> zoneNames;
		azo::vector<std::pair<std::string, std::int64_t>> plots;
		azo::vector<gpu_event> gpuAllocations;
		azo::vector<gpu_event> gpuFrees;
		azo::vector<fiber_event> fiberEvents;
		azo::vector<std::uint32_t> zoneDepths;
		azo::vector<std::string> zoneTexts;
		azo::vector<std::uint64_t> zoneValues;
		azo::vector<std::uint32_t> zoneColors;
		azo::vector<plot_config_event> plotConfigs;
		azo::vector<message_event> messages;
		azo::vector<std::string> appInfos;
		azo::vector<std::uint32_t> allocationDepths;
		azo::vector<std::string> discards;
		azo::vector<std::pair<std::uint16_t, std::string>> sections;
		azo::vector<std::uint64_t> endedSections;
		azo::vector<std::pair<std::uint16_t, std::string>> sectionCategories;
		azo::vector<lock_event> lockEvents;
		bool zonesActive			 = true;
		bool announceLocks			 = false;
		azo::vector<std::pair<bool, gpu_event>> gpuLog;
		int beginZoneCalls			 = 0;
		int endZoneCalls			 = 0;
		int depth					 = 0;
		int maxDepth				 = 0;
		bool everySiteHadFileAndLine = true;

	private:
		void record_lock(lock_site & site, const lock_step step, const bool acquired)
		{
			const std::scoped_lock lock(m_mutex);

			if (announceLocks && step != lock_step::eTerminate)
			{
				site.handle.store(this, std::memory_order_release);
			}

			lockEvents.push_back(lock_event{
				.site	  = &site,
				.name	  = site.location.name != nullptr ? site.location.name : "",
				.step	  = step,
				.acquired = acquired,
			});
		}
	};

	using scoped_profiler = ::azo::rhi::scoped_profiler;

} // namespace azo::rhi::test

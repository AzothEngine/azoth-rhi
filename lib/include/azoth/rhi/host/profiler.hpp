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
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace azo::rhi
{

	struct zone_location final
	{
		c_string name	   = nullptr;
		c_string file	   = nullptr;
		std::uint32_t line = 0;

		std::uint32_t color = 0;

		std::uint32_t callstackDepth = 0;
	};

	struct zone_token final
	{
		std::uint64_t value		 = 0;
		std::uint64_t connection = 0;
	};

	enum class message_severity : std::uint8_t
	{
		eTrace,
		eDebug,
		eInfo,
		eWarning,
		eError,
		eFatal,
	};

	enum class plot_format : std::uint8_t
	{
		eNumber,
		eMemory,
		ePercentage,
	};

	struct lock_site final
	{
		zone_location location{};
		std::atomic<void *> handle{ nullptr };
		std::atomic<const void *> owner{ nullptr };
	};

	class AZO_RHI_API profiler
	{
	public:
		profiler()							   = default;
		profiler(const profiler &)			   = delete;
		profiler & operator=(const profiler &) = delete;
		profiler(profiler &&)				   = delete;
		profiler & operator=(profiler &&)	   = delete;
		virtual ~profiler()					   = default;

		virtual void begin_zone([[maybe_unused]] const zone_location & location) {}

		virtual void end_zone() {}

		[[nodiscard]] virtual zone_token begin_zone_token(const zone_location & location)
		{
			begin_zone(location);

			return {};
		}

		virtual void end_zone_token([[maybe_unused]] zone_token token)
		{
			end_zone();
		}

		virtual void plot([[maybe_unused]] c_string name, [[maybe_unused]] std::int64_t value) {}

		virtual void gpu_allocate([[maybe_unused]] const void * address, [[maybe_unused]] std::uint64_t size, [[maybe_unused]] c_string pool) {}

		virtual void gpu_free([[maybe_unused]] const void * address, [[maybe_unused]] c_string pool) {}

		[[nodiscard]] virtual bool initialize_gpu([[maybe_unused]] rhi::device device, [[maybe_unused]] command_list & cmdList)
		{
			return false;
		}

		virtual void shutdown_gpu() {}

		virtual void begin_gpu_zone([[maybe_unused]] command_list & cmdList, [[maybe_unused]] const zone_location & location) {}

		virtual void end_gpu_zone([[maybe_unused]] command_list & cmdList) {}

		virtual void collect_gpu([[maybe_unused]] command_list & cmdList) {}

		[[nodiscard]] virtual bool prepare_rendering_timestamps([[maybe_unused]] command_list & list, [[maybe_unused]] rendering_timestamp_writes & writes)
		{
			return false;
		}

		virtual void begin_rendering_result([[maybe_unused]] command_list & list, [[maybe_unused]] bool success) {}

		virtual void end_rendering_result([[maybe_unused]] command_list & list, [[maybe_unused]] bool success) {}

		virtual void enter_fiber([[maybe_unused]] fiber_id fiber, [[maybe_unused]] c_string name) {}

		virtual void leave_fiber([[maybe_unused]] fiber_id fiber) {}

		[[nodiscard]] virtual bool zone_active([[maybe_unused]] zone_token token)
		{
			return true;
		}

		virtual void zone_text([[maybe_unused]] zone_token token, [[maybe_unused]] c_string text, [[maybe_unused]] std::size_t size) {}

		virtual void zone_value([[maybe_unused]] zone_token token, [[maybe_unused]] std::uint64_t value) {}

		virtual void zone_color([[maybe_unused]] zone_token token, [[maybe_unused]] std::uint32_t color) {}

		virtual void plot_config([[maybe_unused]] c_string name, [[maybe_unused]] plot_format format, [[maybe_unused]] bool step, [[maybe_unused]] bool fill,
			[[maybe_unused]] std::uint32_t color)
		{
		}

		virtual void message([[maybe_unused]] message_severity severity, [[maybe_unused]] c_string text, [[maybe_unused]] std::size_t size,
			[[maybe_unused]] std::uint32_t color, [[maybe_unused]] std::uint32_t callstackDepth)
		{
		}

		virtual void app_info([[maybe_unused]] c_string text, [[maybe_unused]] std::size_t size) {}

		virtual void gpu_allocate_callstack(const void * address, std::uint64_t size, c_string pool, [[maybe_unused]] std::uint32_t callstackDepth)
		{
			gpu_allocate(address, size, pool);
		}

		virtual void gpu_discard([[maybe_unused]] c_string pool) {}

		[[nodiscard]] virtual std::uint64_t begin_section([[maybe_unused]] std::uint16_t category, [[maybe_unused]] c_string name)
		{
			return 0;
		}

		virtual void end_section([[maybe_unused]] std::uint64_t section) {}

		virtual void name_section_category([[maybe_unused]] std::uint16_t category, [[maybe_unused]] c_string name) {}

		virtual void lock_before([[maybe_unused]] lock_site & site) {}

		virtual void lock_after([[maybe_unused]] lock_site & site) {}

		virtual void lock_after_try([[maybe_unused]] lock_site & site, [[maybe_unused]] bool acquired) {}

		virtual void lock_before_unlock([[maybe_unused]] lock_site & site) {}

		virtual void lock_terminate([[maybe_unused]] lock_site & site) {}

	protected:
		[[nodiscard]] static bool set_pass_timestamps(command_list & list, const rendering_timestamp_writes * writes, bool * sampled) AZO_NOEXCEPT;
		static void push_profile_zone(command_list & list, void * context, const void * location) AZO_NOEXCEPT;
		static void pop_profile_zone(command_list & list) AZO_NOEXCEPT;
	};

	namespace detail_rhi
	{
		[[nodiscard]] AZO_RHI_API std::atomic<rhi::profiler *> & profiler_slot() AZO_NOEXCEPT;
	} // namespace detail_rhi

	inline void set_profiler(rhi::profiler * profiler) AZO_NOEXCEPT
	{
		detail_rhi::profiler_slot().store(profiler, std::memory_order_relaxed);
	}

	[[nodiscard]] inline rhi::profiler * get_profiler() AZO_NOEXCEPT
	{
		return detail_rhi::profiler_slot().load(std::memory_order_relaxed);
	}

	class AZO_RHI_API scoped_profiler final
	{
	public:
		explicit scoped_profiler(rhi::profiler * profiler) AZO_NOEXCEPT;

		~scoped_profiler();

		scoped_profiler(const scoped_profiler &)			 = delete;
		scoped_profiler & operator=(const scoped_profiler &) = delete;
		scoped_profiler(scoped_profiler &&)					 = delete;
		scoped_profiler & operator=(scoped_profiler &&)		 = delete;

		[[nodiscard]] rhi::profiler * previous() const AZO_NOEXCEPT;

	private:
		rhi::profiler * m_previous;
	};

	class AZO_RHI_API broadcast_profiler final : public rhi::profiler
	{
	public:
		explicit broadcast_profiler(std::span<rhi::profiler * const> sinks) AZO_NOEXCEPT : m_sinks(sinks) {}

		void begin_zone(const zone_location & location) override
		{
			forEach(&rhi::profiler::begin_zone, location);
		}

		void end_zone() override
		{
			forEach(&rhi::profiler::end_zone);
		}

		zone_token begin_zone_token(const zone_location & location) override
		{
			auto * tokens = new zone_token[m_sinks.size()]{};
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr)
				{
					azo::unchecked_access(tokens, index) = azo::unchecked_access(m_sinks, index)->begin_zone_token(location);
				}
			}

			return { reinterpret_cast<std::uintptr_t>(tokens), 0 };
		}

		void end_zone_token(zone_token token) override
		{
			auto * tokens = reinterpret_cast<zone_token *>(static_cast<std::uintptr_t>(token.value));
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr)
				{
					azo::unchecked_access(m_sinks, index)->end_zone_token(azo::unchecked_access(tokens, index));
				}
			}

			delete[] tokens;
		}

		void plot(c_string name, std::int64_t value) override
		{
			forEach(&rhi::profiler::plot, name, value);
		}

		void gpu_allocate(const void * address, std::uint64_t size, c_string pool) override
		{
			forEach(&rhi::profiler::gpu_allocate, address, size, pool);
		}

		void gpu_free(const void * address, c_string pool) override
		{
			forEach(&rhi::profiler::gpu_free, address, pool);
		}

		[[nodiscard]] bool initialize_gpu(rhi::device device, command_list & cmdList) override
		{
			bool any = false;
			for (rhi::profiler * sink : m_sinks)
			{
				if (sink != nullptr && sink->initialize_gpu(device, cmdList))
				{
					any = true;
				}
			}

			return any;
		}

		void shutdown_gpu() override
		{
			forEach(&rhi::profiler::shutdown_gpu);
		}

		void begin_gpu_zone(command_list & cmdList, const zone_location & location) override
		{
			forEach(&rhi::profiler::begin_gpu_zone, cmdList, location);
		}

		void end_gpu_zone(command_list & cmdList) override
		{
			forEach(&rhi::profiler::end_gpu_zone, cmdList);
		}

		void collect_gpu(command_list & cmdList) override
		{
			forEach(&rhi::profiler::collect_gpu, cmdList);
		}

		bool prepare_rendering_timestamps(command_list & list, rendering_timestamp_writes & writes) override
		{
			for (rhi::profiler * sink : m_sinks)
			{
				if (sink != nullptr && sink->prepare_rendering_timestamps(list, writes))
					return true;
			}

			return false;
		}

		void begin_rendering_result(command_list & list, bool success) override
		{
			forEach(&rhi::profiler::begin_rendering_result, list, success);
		}

		void end_rendering_result(command_list & list, bool success) override
		{
			forEach(&rhi::profiler::end_rendering_result, list, success);
		}

		void enter_fiber(fiber_id fiber, c_string name) override
		{
			forEach(&rhi::profiler::enter_fiber, fiber, name);
		}

		void leave_fiber(fiber_id fiber) override
		{
			forEach(&rhi::profiler::leave_fiber, fiber);
		}

		[[nodiscard]] bool zone_active(zone_token token) override
		{
			const auto * tokens = reinterpret_cast<const zone_token *>(static_cast<std::uintptr_t>(token.value));
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr &&
					azo::unchecked_access(m_sinks, index)->zone_active(azo::unchecked_access(tokens, index)))
				{
					return true;
				}
			}

			return false;
		}

		void zone_text(zone_token token, c_string text, std::size_t size) override
		{
			forEachToken(token, &rhi::profiler::zone_text, text, size);
		}

		void zone_value(zone_token token, std::uint64_t value) override
		{
			forEachToken(token, &rhi::profiler::zone_value, value);
		}

		void zone_color(zone_token token, std::uint32_t color) override
		{
			forEachToken(token, &rhi::profiler::zone_color, color);
		}

		void plot_config(c_string name, plot_format format, bool step, bool fill, std::uint32_t color) override
		{
			forEach(&rhi::profiler::plot_config, name, format, step, fill, color);
		}

		void message(message_severity severity, c_string text, std::size_t size, std::uint32_t color, std::uint32_t callstackDepth) override
		{
			forEach(&rhi::profiler::message, severity, text, size, color, callstackDepth);
		}

		void app_info(c_string text, std::size_t size) override
		{
			forEach(&rhi::profiler::app_info, text, size);
		}

		void gpu_allocate_callstack(const void * address, std::uint64_t size, c_string pool, std::uint32_t callstackDepth) override
		{
			forEach(&rhi::profiler::gpu_allocate_callstack, address, size, pool, callstackDepth);
		}

		void gpu_discard(c_string pool) override
		{
			forEach(&rhi::profiler::gpu_discard, pool);
		}

		[[nodiscard]] std::uint64_t begin_section(std::uint16_t category, c_string name) override
		{
			auto * sections = new std::uint64_t[m_sinks.size()]{};
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr)
				{
					azo::unchecked_access(sections, index) = azo::unchecked_access(m_sinks, index)->begin_section(category, name);
				}
			}

			return reinterpret_cast<std::uintptr_t>(sections);
		}

		void end_section(std::uint64_t section) override
		{
			auto * sections = reinterpret_cast<std::uint64_t *>(static_cast<std::uintptr_t>(section));
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr)
				{
					azo::unchecked_access(m_sinks, index)->end_section(azo::unchecked_access(sections, index));
				}
			}

			delete[] sections;
		}

		void name_section_category(std::uint16_t category, c_string name) override
		{
			forEach(&rhi::profiler::name_section_category, category, name);
		}

		void lock_before(lock_site & site) override
		{
			forEach(&rhi::profiler::lock_before, site);
		}

		void lock_after(lock_site & site) override
		{
			forEach(&rhi::profiler::lock_after, site);
		}

		void lock_after_try(lock_site & site, bool acquired) override
		{
			forEach(&rhi::profiler::lock_after_try, site, acquired);
		}

		void lock_before_unlock(lock_site & site) override
		{
			forEach(&rhi::profiler::lock_before_unlock, site);
		}

		void lock_terminate(lock_site & site) override
		{
			forEach(&rhi::profiler::lock_terminate, site);
		}

	private:
		template <typename Method, typename... Args>
		// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): every sink gets the same arguments and forwarding would move them into the first.
		void forEach(Method method, Args &&... args)
		{
			for (rhi::profiler * sink : m_sinks)
			{
				if (sink != nullptr)
				{
					(sink->*method)(args...);
				}
			}
		}

		template <typename Method, typename... Args>
		void forEachToken(zone_token token, Method method, Args... args)
		{
			const auto * tokens = reinterpret_cast<const zone_token *>(static_cast<std::uintptr_t>(token.value));
			for (std::size_t index = 0; index < m_sinks.size(); ++index)
			{
				if (azo::unchecked_access(m_sinks, index) != nullptr)
				{
					(azo::unchecked_access(m_sinks, index)->*method)(azo::unchecked_access(tokens, index), args...);
				}
			}
		}

		std::span<rhi::profiler * const> m_sinks;
	};

	namespace detail_rhi
	{
		class scoped_zone final
		{
		public:
			explicit scoped_zone(const zone_location & location) AZO_NOEXCEPT : m_profiler(get_profiler())
			{
				if (m_profiler != nullptr)
				{
					m_token = m_profiler->begin_zone_token(location);
				}
			}

			~scoped_zone()
			{
				if (m_profiler != nullptr)
				{
					m_profiler->end_zone_token(m_token);
				}
			}

			scoped_zone(const scoped_zone &)			 = delete;
			scoped_zone & operator=(const scoped_zone &) = delete;
			scoped_zone(scoped_zone &&)					 = delete;
			scoped_zone & operator=(scoped_zone &&)		 = delete;

			[[nodiscard]] bool is_active() const AZO_NOEXCEPT
			{
				return m_profiler != nullptr && m_profiler->zone_active(m_token);
			}

			void text(const c_string text) const AZO_NOEXCEPT
			{
				if (text != nullptr && is_active())
				{
					m_profiler->zone_text(m_token, text, std::char_traits<char>::length(text));
				}
			}

			void text(const c_string text, const std::size_t size) const AZO_NOEXCEPT
			{
				if (text != nullptr && is_active())
				{
					m_profiler->zone_text(m_token, text, size);
				}
			}

			void value(const std::uint64_t value) const AZO_NOEXCEPT
			{
				if (m_profiler != nullptr)
				{
					m_profiler->zone_value(m_token, value);
				}
			}

			void color(const std::uint32_t color) const AZO_NOEXCEPT
			{
				if (m_profiler != nullptr)
				{
					m_profiler->zone_color(m_token, color);
				}
			}

		private:
			rhi::profiler * m_profiler;
			zone_token m_token{};
		};

		class scoped_section final
		{
		public:
			scoped_section(const std::uint16_t category, const c_string name) AZO_NOEXCEPT : m_profiler(get_profiler())
			{
				if (m_profiler != nullptr)
				{
					m_section = m_profiler->begin_section(category, name);
				}
			}

			~scoped_section()
			{
				if (m_profiler != nullptr)
				{
					m_profiler->end_section(m_section);
				}
			}

			scoped_section(const scoped_section &)			   = delete;
			scoped_section & operator=(const scoped_section &) = delete;
			scoped_section(scoped_section &&)				   = delete;
			scoped_section & operator=(scoped_section &&)	   = delete;

		private:
			rhi::profiler * m_profiler;
			std::uint64_t m_section = 0;
		};

		template <typename Lock>
		class tracked_lock final
		{
		public:
			explicit constexpr tracked_lock(const zone_location & location) AZO_NOEXCEPT : m_site{ .location = location } {}

			~tracked_lock()
			{
				if (m_site.handle.load(std::memory_order_acquire) == nullptr)
				{
					return;
				}

				if (rhi::profiler * const sink = get_profiler(); sink != nullptr)
				{
					sink->lock_terminate(m_site);
				}
			}

			tracked_lock(const tracked_lock &)			   = delete;
			tracked_lock & operator=(const tracked_lock &) = delete;
			tracked_lock(tracked_lock &&)				   = delete;
			tracked_lock & operator=(tracked_lock &&)	   = delete;

			void lock() AZO_NOEXCEPT_EXPR(std::declval<Lock &>().lock())
			{
				rhi::profiler * const sink = get_profiler();
				if (sink == nullptr)
				{
					m_lock.lock();
					return;
				}

				sink->lock_before(m_site);
				m_lock.lock();
				sink->lock_after(m_site);
				m_holder = sink;
			}

			[[nodiscard]] bool try_lock() AZO_NOEXCEPT_EXPR(std::declval<Lock &>().try_lock())
			{
				const bool acquired = m_lock.try_lock();
				if (rhi::profiler * const sink = get_profiler(); sink != nullptr)
				{
					sink->lock_after_try(m_site, acquired);
					if (acquired)
					{
						m_holder = sink;
					}
				}

				return acquired;
			}

			void unlock() AZO_NOEXCEPT_EXPR(std::declval<Lock &>().unlock())
			{
				if (rhi::profiler * const holder = std::exchange(m_holder, nullptr); holder != nullptr && holder == get_profiler())
				{
					holder->lock_before_unlock(m_site);
				}

				m_lock.unlock();
			}

			void name(const c_string description) AZO_NOEXCEPT
			{
				if (description != nullptr)
				{
					m_site.location.name = description;
				}
			}

		private:
			Lock m_lock;
			lock_site m_site;
			rhi::profiler * m_holder = nullptr;
		};

		class scoped_gpu_zone final
		{
		public:
			scoped_gpu_zone(command_list & cmdList, const zone_location & location) AZO_NOEXCEPT : m_profiler(get_profiler()), m_cmdList(cmdList)
			{
				if (m_profiler != nullptr)
				{
					m_profiler->begin_gpu_zone(m_cmdList, location);
				}
			}

			~scoped_gpu_zone()
			{
				if (m_profiler != nullptr)
				{
					m_profiler->end_gpu_zone(m_cmdList);
				}
			}

			scoped_gpu_zone(const scoped_gpu_zone &)			 = delete;
			scoped_gpu_zone & operator=(const scoped_gpu_zone &) = delete;
			scoped_gpu_zone(scoped_gpu_zone &&)					 = delete;
			scoped_gpu_zone & operator=(scoped_gpu_zone &&)		 = delete;

		private:
			rhi::profiler * m_profiler;
			command_list & m_cmdList;
		};

		class fiber_suspension final
		{
		public:
			explicit fiber_suspension(const sync_ops & sync, rhi::profiler * const deviceProfiler) AZO_NOEXCEPT
			{
				if (sync.currentFiber == nullptr)
				{
					return;
				}

				m_profiler = deviceProfiler != nullptr ? deviceProfiler : get_profiler();
				if (m_profiler == nullptr)
				{
					return;
				}

				m_fiber = sync.currentFiber(sync.context);
				m_profiler->leave_fiber(m_fiber);
			}

			~fiber_suspension()
			{
				if (m_profiler != nullptr)
				{
					m_profiler->enter_fiber(m_fiber, nullptr);
				}
			}

			fiber_suspension(const fiber_suspension &)			   = delete;
			fiber_suspension & operator=(const fiber_suspension &) = delete;
			fiber_suspension(fiber_suspension &&)				   = delete;
			fiber_suspension & operator=(fiber_suspension &&)	   = delete;

		private:
			rhi::profiler * m_profiler = nullptr;
			fiber_id m_fiber{};
		};
	} // namespace detail_rhi

} // namespace azo::rhi

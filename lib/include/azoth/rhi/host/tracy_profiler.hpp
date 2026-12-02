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

#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/profiler.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#ifndef TRACY_ENABLE
	#error "The Tracy sink was not built. Add a Tracy client built with TRACY_ENABLE to your build and it is picked up from that target."
#endif

namespace azo::rhi
{

	struct gpu_zone_sample final
	{
		c_string name		= nullptr;
		std::uint64_t begin = 0;
		std::uint64_t end	= 0;
		bool rendering		= false;
	};

	using gpu_zone_observer = void (*)(void * user, const gpu_zone_sample & sample);

	struct tracy_gpu_config final
	{
		std::uint32_t frameSlots	 = 1;
		std::uint32_t queriesPerSlot = 1024;
		queue_type queueType		 = queue_type::eGraphics;
		bool nativeContext			 = false;
	};

	struct tracy_gpu_contexts final
	{
		bool own	= false;
		bool native = false;
	};

	// Every virtual stays inline so a library built without RTTI never owns this class's typeinfo.
	class AZO_RHI_API tracy_profiler final : public rhi::profiler
	{
	public:
		explicit tracy_profiler(void (*prepareCpuZone)() = nullptr);
		~tracy_profiler() override = default;

		[[nodiscard]] tracy_gpu_contexts configure_gpu(rhi::device device, const tracy_gpu_config & config);
		[[nodiscard]] bool begin_frame_gpu(command_list & list, std::uint32_t frameSlot);
		[[nodiscard]] bool submit_gpu(std::uint32_t frameSlot, std::span<const command_list * const> lists);
		[[nodiscard]] std::size_t retire_gpu(std::uint32_t frameSlot);
		[[nodiscard]] std::size_t retire_gpu();
		void abandon_gpu(std::uint32_t frameSlot);
		void abandon_gpu();
		void observe_gpu_zones(gpu_zone_observer observer, void * user);

		[[nodiscard]] bool initialize_gpu(rhi::device device, command_list & list) override
		{
			return initializeGpu(device, list);
		}

		void shutdown_gpu() override
		{
			shutdownGpu();
		}

		void begin_gpu_zone(command_list & list, const zone_location & location) override
		{
			beginGpuZone(list, location);
		}

		void end_gpu_zone(command_list & list) override
		{
			endGpuZone(list);
		}

		void collect_gpu(command_list & list) override
		{
			collectGpu(list);
		}

		bool prepare_rendering_timestamps(command_list & list, rendering_timestamp_writes & writes) override
		{
			return prepareRenderingTimestamps(list, writes);
		}

		void begin_rendering_result(command_list & list, bool success) override
		{
			beginRenderingResult(list, success);
		}

		void end_rendering_result(command_list & list, bool success) override
		{
			endRenderingResult(list, success);
		}

		void begin_zone(const zone_location & location) override
		{
			beginZone(location);
		}

		void end_zone() override
		{
			endZone();
		}

		zone_token begin_zone_token(const zone_location & location) override
		{
			return beginZoneToken(location);
		}

		void end_zone_token(zone_token token) override
		{
			endZoneToken(token);
		}

		void plot(c_string name, std::int64_t value) override
		{
			plotValue(name, value);
		}

		void gpu_allocate(const void * address, std::uint64_t size, c_string pool) override
		{
			gpuAllocate(address, size, pool);
		}

		void gpu_free(const void * address, c_string pool) override
		{
			gpuFree(address, pool);
		}

		void enter_fiber(fiber_id fiber, c_string name) override
		{
			enterFiber(fiber, name);
		}

		void leave_fiber(fiber_id fiber) override
		{
			leaveFiber(fiber);
		}

		[[nodiscard]] bool zone_active(zone_token token) override
		{
			return zoneActive(token);
		}

		void zone_text(zone_token token, c_string text, std::size_t size) override
		{
			zoneText(token, text, size);
		}

		void zone_value(zone_token token, std::uint64_t value) override
		{
			zoneValue(token, value);
		}

		void zone_color(zone_token token, std::uint32_t color) override
		{
			zoneColor(token, color);
		}

		void plot_config(c_string name, plot_format format, bool step, bool fill, std::uint32_t color) override
		{
			plotConfig(name, format, step, fill, color);
		}

		void message(message_severity severity, c_string text, std::size_t size, std::uint32_t color, std::uint32_t callstackDepth) override
		{
			logMessage(severity, text, size, color, callstackDepth);
		}

		void app_info(c_string text, std::size_t size) override
		{
			appInfo(text, size);
		}

		void gpu_allocate_callstack(const void * address, std::uint64_t size, c_string pool, std::uint32_t callstackDepth) override
		{
			gpuAllocateCallstack(address, size, pool, callstackDepth);
		}

		void gpu_discard(c_string pool) override
		{
			gpuDiscard(pool);
		}

		[[nodiscard]] std::uint64_t begin_section(std::uint16_t category, c_string name) override
		{
			return beginSection(category, name);
		}

		void end_section(std::uint64_t section) override
		{
			endSection(section);
		}

		void name_section_category(std::uint16_t category, c_string name) override
		{
			nameSectionCategory(category, name);
		}

		void lock_before(lock_site & site) override
		{
			lockBefore(site);
		}

		void lock_after(lock_site & site) override
		{
			lockAfter(site);
		}

		void lock_after_try(lock_site & site, bool acquired) override
		{
			lockAfterTry(site, acquired);
		}

		void lock_before_unlock(lock_site & site) override
		{
			lockBeforeUnlock(site);
		}

		void lock_terminate(lock_site & site) override
		{
			lockTerminate(site);
		}

	private:
		struct gpu_state;
		struct native_gpu;

		struct AZO_RHI_API gpu_state_deleter final
		{
			void operator()(gpu_state * state) const;
		};

		struct AZO_RHI_API native_gpu_deleter final
		{
			void operator()(native_gpu * native) const;
		};

		[[nodiscard]] bool initializeGpu(rhi::device device, command_list & list);
		void shutdownGpu();
		void beginGpuZone(command_list & list, const zone_location & location);
		void endGpuZone(command_list & list);
		void collectGpu(command_list & list);
		[[nodiscard]] bool prepareRenderingTimestamps(command_list & list, rendering_timestamp_writes & writes);
		void beginRenderingResult(command_list & list, bool success);
		void endRenderingResult(command_list & list, bool success);

		void beginZone(const zone_location & location);
		void endZone();
		[[nodiscard]] zone_token beginZoneToken(const zone_location & location);
		void endZoneToken(zone_token token);

		void plotValue(c_string name, std::int64_t value);

		void gpuAllocate(const void * address, std::uint64_t size, c_string pool);
		void gpuFree(const void * address, c_string pool);

		void enterFiber(fiber_id fiber, c_string name);
		void leaveFiber(fiber_id fiber);

		[[nodiscard]] bool zoneActive(zone_token token);
		void zoneText(zone_token token, c_string text, std::size_t size);
		void zoneValue(zone_token token, std::uint64_t value);
		void zoneColor(zone_token token, std::uint32_t color);

		void plotConfig(c_string name, plot_format format, bool step, bool fill, std::uint32_t color);

		void logMessage(message_severity severity, c_string text, std::size_t size, std::uint32_t color, std::uint32_t callstackDepth);
		void appInfo(c_string text, std::size_t size);

		void gpuAllocateCallstack(const void * address, std::uint64_t size, c_string pool, std::uint32_t callstackDepth);
		void gpuDiscard(c_string pool);

		[[nodiscard]] std::uint64_t beginSection(std::uint16_t category, c_string name);
		void endSection(std::uint64_t section);
		void nameSectionCategory(std::uint16_t category, c_string name);

		void lockBefore(lock_site & site);
		void lockAfter(lock_site & site);
		void lockAfterTry(lock_site & site, bool acquired);
		void lockBeforeUnlock(lock_site & site);
		void lockTerminate(lock_site & site);

		std::unique_ptr<gpu_state, gpu_state_deleter> m_gpu;
		std::unique_ptr<native_gpu, native_gpu_deleter> m_native;
		void (*m_prepareCpuZone)() = nullptr;
	};

} // namespace azo::rhi

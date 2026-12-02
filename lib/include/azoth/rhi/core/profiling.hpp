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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/join.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/host/profiler.hpp" // IWYU pragma: keep

#include <cstdint>
#include <string>
#include <utility>

// Inline allocation tracing needs a callstack depth even when the build supplies none.
#ifndef AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH
	#define AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH 0
#endif

namespace azo::rhi::detail_rhi
{
	inline constexpr c_string GpuBufferPool	 = "GPU buffers";
	inline constexpr c_string GpuTexturePool = "GPU textures";
	inline constexpr c_string GpuHeapPool	 = "GPU heaps";

	inline constexpr std::uint16_t SectionCategory = 0x5248;
	inline constexpr c_string SectionCategoryName  = "Azoth RHI";

#ifdef AZOTH_RHI_ENABLE_PROFILING

	template <typename Keep>
	class profiled_allocation final
	{
	public:
		profiled_allocation() = default;

		profiled_allocation(Keep keep, const void * const address, const std::uint64_t size, const c_string pool) AZO_NOEXCEPT : m_pool(pool)
		{
			if (rhi::profiler * const sink = get_profiler(); sink != nullptr && address != nullptr)
			{
				sink->gpu_allocate_callstack(address, size, pool, AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH);
				m_keep	  = std::move(keep);
				m_address = address;
			}
		}

		profiled_allocation(const profiled_allocation &)			 = delete;
		profiled_allocation & operator=(const profiled_allocation &) = delete;

		profiled_allocation(profiled_allocation && other) AZO_NOEXCEPT
			: m_keep(std::move(other.m_keep)),
			  m_address(std::exchange(other.m_address, nullptr)),
			  m_pool(other.m_pool)
		{
		}

		profiled_allocation & operator=(profiled_allocation && other) AZO_NOEXCEPT
		{
			if (this != &other)
			{
				release();
				m_keep	  = std::move(other.m_keep);
				m_address = std::exchange(other.m_address, nullptr);
				m_pool	  = other.m_pool;
			}

			return *this;
		}

		~profiled_allocation()
		{
			release();
		}

	private:
		void release() AZO_NOEXCEPT
		{
			if (m_address != nullptr)
			{
				if (rhi::profiler * const sink = get_profiler(); sink != nullptr)
				{
					sink->gpu_free(m_address, m_pool);
				}

				m_address = nullptr;
			}

			m_keep = Keep{};
		}

		Keep m_keep{};
		const void * m_address = nullptr;
		c_string m_pool		   = nullptr;
	};

	struct unkept final
	{
	};

#endif
} // namespace azo::rhi::detail_rhi

#define AZO_RHI_PROFILE_SCOPE_CHECK                                                                                                                            \
	using AZO_PP_JOIN(azoRhiZoneNeedsBraces_, __LINE__) [[maybe_unused]] = int;                                                                                \
	static_assert(sizeof(AZO_PP_JOIN(azoRhiZoneNeedsBraces_, __LINE__)) != 0, "a profiling scope needs a braced scope")

#ifdef AZOTH_RHI_ENABLE_PROFILING

	#define AZO_RHI_PROFILE_LOCATION(locationName, zoneName, zoneColor, zoneDepth)                                                                             \
		static constexpr ::azo::rhi::zone_location locationName                                                                                                \
		{                                                                                                                                                      \
			.name			= (zoneName),                                                                                                                      \
			.file			= __FILE__,                                                                                                                        \
			.line			= __LINE__,                                                                                                                        \
			.color			= (zoneColor),                                                                                                                     \
			.callstackDepth = (zoneDepth),                                                                                                                     \
		}

	#define AZO_RHI_PROFILE_ZONE_IMPL(zoneVariable, zoneName, zoneColor, zoneDepth)                                                                            \
		AZO_RHI_PROFILE_SCOPE_CHECK;                                                                                                                           \
		AZO_RHI_PROFILE_LOCATION(AZO_PP_JOIN(azoRhiZoneLoc_, __LINE__), zoneName, zoneColor, zoneDepth);                                                       \
		const ::azo::rhi::detail_rhi::scoped_zone zoneVariable{ AZO_PP_JOIN(azoRhiZoneLoc_, __LINE__) }

	#define AZO_RHI_PROFILE_ZONE(zoneName) AZO_RHI_PROFILE_ZONE_IMPL(AZO_PP_JOIN(azoRhiZone_, __LINE__), zoneName, 0u, 0u)

	#define AZO_RHI_PROFILE_ZONE_C(zoneName, zoneColor) AZO_RHI_PROFILE_ZONE_IMPL(AZO_PP_JOIN(azoRhiZone_, __LINE__), zoneName, zoneColor, 0u)

	#define AZO_RHI_PROFILE_ZONE_S(zoneName, zoneDepth) AZO_RHI_PROFILE_ZONE_IMPL(AZO_PP_JOIN(azoRhiZone_, __LINE__), zoneName, 0u, zoneDepth)

	#define AZO_RHI_PROFILE_ZONE_N(zoneVariable, zoneName) AZO_RHI_PROFILE_ZONE_IMPL(zoneVariable, zoneName, 0u, 0u)

	#define AZO_RHI_PROFILE_ZONE_NS(zoneVariable, zoneName, zoneDepth) AZO_RHI_PROFILE_ZONE_IMPL(zoneVariable, zoneName, 0u, zoneDepth)

	#define AZO_RHI_PROFILE_ZONE_TEXT(zoneVariable, zoneText) (zoneVariable).text(zoneText)

	#define AZO_RHI_PROFILE_ZONE_VALUE(zoneVariable, zoneValue) (zoneVariable).value(static_cast<std::uint64_t>(zoneValue))

	#define AZO_RHI_PROFILE_ZONE_COLOR(zoneVariable, zoneColor) (zoneVariable).color(zoneColor)

	#define AZO_RHI_PROFILE_PLOT(plotName, plotValue)                                                                                                          \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->plot((plotName), static_cast<std::int64_t>(plotValue));                                                                            \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_PLOT_CONFIG(plotName, plotFormat, plotStep, plotFill, plotColor)                                                                   \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->plot_config((plotName), (plotFormat), (plotStep), (plotFill), (plotColor));                                                        \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_MESSAGE_IMPL(messageSeverity, messageText, messageColor, messageDepth)                                                             \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				if (const ::azo::rhi::c_string azoRhiText = (messageText); azoRhiText != nullptr)                                                              \
				{                                                                                                                                              \
					azoRhiSink->message((messageSeverity), azoRhiText, std::char_traits<char>::length(azoRhiText), (messageColor), (messageDepth));            \
				}                                                                                                                                              \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_MESSAGE(messageSeverity, messageText) AZO_RHI_PROFILE_MESSAGE_IMPL(messageSeverity, messageText, 0u, 0u)

	#define AZO_RHI_PROFILE_MESSAGE_C(messageSeverity, messageText, messageColor) AZO_RHI_PROFILE_MESSAGE_IMPL(messageSeverity, messageText, messageColor, 0u)

	#define AZO_RHI_PROFILE_MESSAGE_S(messageSeverity, messageText, messageDepth) AZO_RHI_PROFILE_MESSAGE_IMPL(messageSeverity, messageText, 0u, messageDepth)

	#define AZO_RHI_PROFILE_APP_INFO(infoText)                                                                                                                 \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				if (const ::azo::rhi::c_string azoRhiText = (infoText); azoRhiText != nullptr)                                                                 \
				{                                                                                                                                              \
					azoRhiSink->app_info(azoRhiText, std::char_traits<char>::length(azoRhiText));                                                              \
				}                                                                                                                                              \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_ALLOC(allocAddress, allocSize, allocPool)                                                                                          \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->gpu_allocate((allocAddress), static_cast<std::uint64_t>(allocSize), (allocPool));                                                  \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_ALLOC_S(allocAddress, allocSize, allocPool, allocDepth)                                                                            \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->gpu_allocate_callstack((allocAddress), static_cast<std::uint64_t>(allocSize), (allocPool), (allocDepth));                          \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_ALLOCATION(keepType, memberName) ::azo::rhi::detail_rhi::profiled_allocation<keepType> memberName

	#define AZO_RHI_PROFILE_TRACK_ALLOCATION(target, keep, allocAddress, allocSize, allocPool)                                                                 \
		(target) = ::azo::rhi::detail_rhi::profiled_allocation{ (keep), (allocAddress), static_cast<std::uint64_t>(allocSize), (allocPool) }

	#define AZO_RHI_PROFILE_RELEASE_ALLOCATION(target) (target) = {}

	#define AZO_RHI_PROFILE_FREE(freeAddress, freePool)                                                                                                        \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->gpu_free((freeAddress), (freePool));                                                                                               \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_MEMORY_DISCARD(discardPool)                                                                                                        \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->gpu_discard(discardPool);                                                                                                          \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_GPU_ZONE_IMPL(cmdList, zoneName, zoneColor)                                                                                        \
		AZO_RHI_PROFILE_SCOPE_CHECK;                                                                                                                           \
		AZO_RHI_PROFILE_LOCATION(AZO_PP_JOIN(azoRhiGpuLoc_, __LINE__), zoneName, zoneColor, 0u);                                                               \
		const ::azo::rhi::detail_rhi::scoped_gpu_zone AZO_PP_JOIN(azoRhiGpuZone_, __LINE__)                                                                    \
		{                                                                                                                                                      \
			(cmdList), AZO_PP_JOIN(azoRhiGpuLoc_, __LINE__)                                                                                                    \
		}

	#define AZO_RHI_PROFILE_GPU_ZONE(cmdList, zoneName) AZO_RHI_PROFILE_GPU_ZONE_IMPL(cmdList, zoneName, 0u)

	#define AZO_RHI_PROFILE_GPU_ZONE_C(cmdList, zoneName, zoneColor) AZO_RHI_PROFILE_GPU_ZONE_IMPL(cmdList, zoneName, zoneColor)

	#define AZO_RHI_PROFILE_GPU_COLLECT(cmdList)                                                                                                               \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->collect_gpu(cmdList);                                                                                                              \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_FIBER_SUSPENSION(syncOps, deviceProfiler)                                                                                          \
		AZO_RHI_PROFILE_SCOPE_CHECK;                                                                                                                           \
		const ::azo::rhi::detail_rhi::fiber_suspension AZO_PP_JOIN(azoRhiFiber_, __LINE__)                                                                     \
		{                                                                                                                                                      \
			(syncOps), (deviceProfiler)                                                                                                                        \
		}

	#define AZO_RHI_PROFILE_SECTION(sectionCategory, sectionName)                                                                                              \
		AZO_RHI_PROFILE_SCOPE_CHECK;                                                                                                                           \
		const ::azo::rhi::detail_rhi::scoped_section AZO_PP_JOIN(azoRhiSection_, __LINE__)                                                                     \
		{                                                                                                                                                      \
			(sectionCategory), (sectionName)                                                                                                                   \
		}

	#define AZO_RHI_PROFILE_SECTION_SETUP(sectionCategory, sectionName)                                                                                        \
		do                                                                                                                                                     \
		{                                                                                                                                                      \
			if (::azo::rhi::profiler * azoRhiSink = ::azo::rhi::get_profiler(); azoRhiSink != nullptr)                                                         \
			{                                                                                                                                                  \
				azoRhiSink->name_section_category((sectionCategory), (sectionName));                                                                           \
			}                                                                                                                                                  \
		} while (false)

	#define AZO_RHI_PROFILE_LOCKABLE_TYPE(lockType) ::azo::rhi::detail_rhi::tracked_lock<lockType>

	#define AZO_RHI_PROFILE_LOCKABLE(lockType, lockName, lockDescription)                                                                                      \
		::azo::rhi::detail_rhi::tracked_lock<lockType> lockName                                                                                                \
		{                                                                                                                                                      \
			::azo::rhi::zone_location                                                                                                                          \
			{                                                                                                                                                  \
				.name = (lockDescription), .file = __FILE__, .line = __LINE__,                                                                                 \
			}                                                                                                                                                  \
		}

	#define AZO_RHI_PROFILE_LOCK_NAME(lockName, lockDescription) (lockName).name(lockDescription)

#else
	#define AZO_RHI_PROFILE_SINK(expr) AZO_DISCARD(sizeof(expr))

	#define AZO_RHI_PROFILE_ALLOCATION(keepType, memberName)								   static_assert(true)
	#define AZO_RHI_PROFILE_TRACK_ALLOCATION(target, keep, allocAddress, allocSize, allocPool) AZO_RHI_PROFILE_SINK((keep, allocAddress, allocSize, allocPool))

	#define AZO_RHI_PROFILE_SCOPE_SINK(expr)                                                                                                                   \
		AZO_RHI_PROFILE_SCOPE_CHECK;                                                                                                                           \
		AZO_RHI_PROFILE_SINK(expr)

	#define AZO_RHI_PROFILE_RELEASE_ALLOCATION(target) AZO_DISCARD(0)

	#define AZO_RHI_PROFILE_ZONE(zoneName)							   AZO_RHI_PROFILE_SCOPE_SINK(zoneName)
	#define AZO_RHI_PROFILE_ZONE_C(zoneName, zoneColor)				   AZO_RHI_PROFILE_SCOPE_SINK((zoneName, zoneColor))
	#define AZO_RHI_PROFILE_ZONE_S(zoneName, zoneDepth)				   AZO_RHI_PROFILE_SCOPE_SINK((zoneName, zoneDepth))
	#define AZO_RHI_PROFILE_ZONE_N(zoneVariable, zoneName)			   AZO_RHI_PROFILE_SCOPE_SINK(zoneName)
	#define AZO_RHI_PROFILE_ZONE_NS(zoneVariable, zoneName, zoneDepth) AZO_RHI_PROFILE_SCOPE_SINK((zoneName, zoneDepth))
	#define AZO_RHI_PROFILE_ZONE_TEXT(zoneVariable, zoneText)		   AZO_RHI_PROFILE_SINK(zoneText)
	#define AZO_RHI_PROFILE_ZONE_VALUE(zoneVariable, zoneValue)		   AZO_RHI_PROFILE_SINK(zoneValue)
	#define AZO_RHI_PROFILE_ZONE_COLOR(zoneVariable, zoneColor)		   AZO_RHI_PROFILE_SINK(zoneColor)
	#define AZO_RHI_PROFILE_PLOT(plotName, plotValue)				   AZO_RHI_PROFILE_SINK((plotName, plotValue))
	#define AZO_RHI_PROFILE_PLOT_CONFIG(plotName, plotFormat, plotStep, plotFill, plotColor)                                                                   \
		AZO_RHI_PROFILE_SINK((plotName, plotFormat, plotStep, plotFill, plotColor))
	#define AZO_RHI_PROFILE_MESSAGE(messageSeverity, messageText)					AZO_RHI_PROFILE_SINK((messageSeverity, messageText))
	#define AZO_RHI_PROFILE_MESSAGE_C(messageSeverity, messageText, messageColor)	AZO_RHI_PROFILE_SINK((messageSeverity, messageText, messageColor))
	#define AZO_RHI_PROFILE_MESSAGE_S(messageSeverity, messageText, messageDepth)	AZO_RHI_PROFILE_SINK((messageSeverity, messageText, messageDepth))
	#define AZO_RHI_PROFILE_APP_INFO(infoText)										AZO_RHI_PROFILE_SINK(infoText)
	#define AZO_RHI_PROFILE_ALLOC(allocAddress, allocSize, allocPool)				AZO_RHI_PROFILE_SINK((allocAddress, allocSize, allocPool))
	#define AZO_RHI_PROFILE_ALLOC_S(allocAddress, allocSize, allocPool, allocDepth) AZO_RHI_PROFILE_SINK((allocAddress, allocSize, allocPool, allocDepth))
	#define AZO_RHI_PROFILE_FREE(freeAddress, freePool)								AZO_RHI_PROFILE_SINK((freeAddress, freePool))
	#define AZO_RHI_PROFILE_MEMORY_DISCARD(discardPool)								AZO_RHI_PROFILE_SINK(discardPool)
	#define AZO_RHI_PROFILE_GPU_ZONE(cmdList, zoneName)								AZO_RHI_PROFILE_SCOPE_SINK((cmdList, zoneName))
	#define AZO_RHI_PROFILE_GPU_ZONE_C(cmdList, zoneName, zoneColor)				AZO_RHI_PROFILE_SCOPE_SINK((cmdList, zoneName, zoneColor))
	#define AZO_RHI_PROFILE_GPU_COLLECT(cmdList)									AZO_RHI_PROFILE_SINK(cmdList)
	#define AZO_RHI_PROFILE_FIBER_SUSPENSION(syncOps, deviceProfiler)				AZO_RHI_PROFILE_SCOPE_SINK((syncOps, deviceProfiler))
	#define AZO_RHI_PROFILE_SECTION(sectionCategory, sectionName)					AZO_RHI_PROFILE_SCOPE_SINK((sectionCategory, sectionName))
	#define AZO_RHI_PROFILE_SECTION_SETUP(sectionCategory, sectionName)				AZO_RHI_PROFILE_SINK((sectionCategory, sectionName))
	#define AZO_RHI_PROFILE_LOCKABLE_TYPE(lockType)									lockType
	#define AZO_RHI_PROFILE_LOCKABLE(lockType, lockName, lockDescription)			lockType lockName
	#define AZO_RHI_PROFILE_LOCK_NAME(lockName, lockDescription)					AZO_RHI_PROFILE_SINK(lockDescription)
#endif

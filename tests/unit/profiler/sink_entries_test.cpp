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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "harness/local_devices.hpp"
#include "harness/native_zones.hpp"
#include "harness/spies.hpp"

#ifdef TRACY_ENABLE
	#include "azoth/rhi/host/tracy_profiler.hpp"
#endif

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	using lock_step = test::recording_profiler::lock_step;

	[[nodiscard, maybe_unused]] std::size_t count_steps(const test::recording_profiler & sink, const lock_step step)
	{
		std::size_t count = 0;
		for (const test::recording_profiler::lock_event & event : sink.lockEvents)
		{
			count += event.step == step ? 1u : 0u;
		}

		return count;
	}

#ifdef AZOTH_RHI_ENABLE_PROFILING

	TEST(SinkEntries, ZoneTextValueAndColorReachTheSink)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		{
			AZO_RHI_PROFILE_ZONE_N(zone, "rhi.test.detail");
			AZO_RHI_PROFILE_ZONE_TEXT(zone, "debug name");
			AZO_RHI_PROFILE_ZONE_VALUE(zone, std::size_t{ 5'000'000'000 });
			AZO_RHI_PROFILE_ZONE_COLOR(zone, 0x336699u);
		}

		ASSERT_EQ(sink.zoneTexts.size(), 1u);
		EXPECT_EQ(sink.zoneTexts.front(), "debug name");
		ASSERT_EQ(sink.zoneValues.size(), 1u);
		EXPECT_EQ(sink.zoneValues.front(), 5'000'000'000u) << "a size_t zone value was narrowed";
		ASSERT_EQ(sink.zoneColors.size(), 1u);
		EXPECT_EQ(sink.zoneColors.front(), 0x336699u);
		EXPECT_EQ(sink.beginZoneCalls, 1);
		EXPECT_EQ(sink.endZoneCalls, 1);
	}

	TEST(SinkEntries, ZoneTextIsNotBuiltForAnInactiveZone)
	{
		test::recording_profiler sink;
		sink.zonesActive = false;
		const rhi::scoped_profiler scope(&sink);

		int built = 0;
		{
			AZO_RHI_PROFILE_ZONE_N(zone, "rhi.test.inactive");
			EXPECT_FALSE(zone.is_active());
			if (zone.is_active())
			{
				++built;
			}

			AZO_RHI_PROFILE_ZONE_TEXT(zone, "never sent");
		}

		EXPECT_EQ(built, 0);
		EXPECT_TRUE(sink.zoneTexts.empty()) << "text reached a sink that said the zone was inactive";
	}

	TEST(SinkEntries, ACallstackZoneCarriesItsDepth)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		{
			AZO_RHI_PROFILE_ZONE("rhi.test.plain");
			AZO_RHI_PROFILE_ZONE_S("rhi.test.callstack", 12);
			AZO_RHI_PROFILE_ZONE_NS(named, "rhi.test.namedCallstack", 3u);
		}

		ASSERT_EQ(sink.zoneDepths.size(), 3u);
		EXPECT_EQ(sink.zoneDepths[0], 0u);
		EXPECT_EQ(sink.zoneDepths[1], 12u);
		EXPECT_EQ(sink.zoneDepths[2], 3u);
	}

	TEST(SinkEntries, PlotsKeepTheirValueForEveryIntegerType)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_PLOT("rhi.test.signed", -7);
		AZO_RHI_PROFILE_PLOT("rhi.test.unsigned", 4'000'000'000u);
		AZO_RHI_PROFILE_PLOT("rhi.test.size", std::size_t{ 6'000'000'000 });

		ASSERT_EQ(sink.plots.size(), 3u);
		EXPECT_EQ(sink.plots[0].second, -7);
		EXPECT_EQ(sink.plots[1].second, 4'000'000'000ll) << "an unsigned plot value went negative";
		EXPECT_EQ(sink.plots[2].second, 6'000'000'000ll) << "a size_t plot value was narrowed";
	}

	TEST(SinkEntries, AMacroEvaluatesEachArgumentOnce)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		int plotted		= 0;
		int valued		= 0;
		int texted		= 0;
		int messaged	= 0;
		int sized		= 0;
		const auto text = [](int & counter) AZO_NOEXCEPT
		{
			++counter;

			return "once";
		};

		AZO_RHI_PROFILE_PLOT("rhi.test.once", ++plotted);
		{
			AZO_RHI_PROFILE_ZONE_N(zone, "rhi.test.once");
			AZO_RHI_PROFILE_ZONE_VALUE(zone, ++valued);
			AZO_RHI_PROFILE_ZONE_TEXT(zone, text(texted));
		}

		AZO_RHI_PROFILE_MESSAGE(rhi::message_severity::eInfo, text(messaged));
		AZO_RHI_PROFILE_ALLOC(&sized, ++sized, "rhi.test.pool");
		AZO_RHI_PROFILE_FREE(&sized, "rhi.test.pool");

		EXPECT_EQ(plotted, 1);
		EXPECT_EQ(valued, 1);
		EXPECT_EQ(texted, 1);
		EXPECT_EQ(messaged, 1);
		EXPECT_EQ(sized, 1);
	}

	TEST(SinkEntries, AStatementMacroIsOneStatementUnderAnUnbracedIf)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		int skipped = 0;
		for (const bool taken : { false, true })
		{
			if (taken)
				AZO_RHI_PROFILE_PLOT("rhi.test.branch", 1);
			else
				++skipped;

			if (taken)
				AZO_RHI_PROFILE_MESSAGE(rhi::message_severity::eWarning, "branch");
			else
				++skipped;

			if (taken)
				AZO_RHI_PROFILE_PLOT_CONFIG("rhi.test.branch", rhi::plot_format::eMemory, true, false, 0u);
			else
				++skipped;

			if (taken)
				AZO_RHI_PROFILE_APP_INFO("branch");
			else
				++skipped;

			if (taken)
				AZO_RHI_PROFILE_MEMORY_DISCARD("rhi.test.pool");
			else
				++skipped;

			if (taken)
				AZO_RHI_PROFILE_SECTION_SETUP(rhi::detail_rhi::SectionCategory, rhi::detail_rhi::SectionCategoryName);
			else
				++skipped;
		}

		EXPECT_EQ(skipped, 6);
		EXPECT_EQ(sink.plots.size(), 1u);
		EXPECT_EQ(sink.messages.size(), 1u);
		EXPECT_EQ(sink.plotConfigs.size(), 1u);
		EXPECT_EQ(sink.appInfos.size(), 1u);
		EXPECT_EQ(sink.discards.size(), 1u);
		EXPECT_EQ(sink.sectionCategories.size(), 1u);
	}

	TEST(SinkEntries, PlotConfigMessageAndAppInfoReachTheSink)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_PLOT_CONFIG("rhi.test.bytes", rhi::plot_format::eMemory, true, false, 0x112233u);
		AZO_RHI_PROFILE_MESSAGE(rhi::message_severity::eError, "device lost");
		AZO_RHI_PROFILE_MESSAGE_C(rhi::message_severity::eWarning, "colored", 0xff0000u);
		AZO_RHI_PROFILE_MESSAGE_S(rhi::message_severity::eInfo, "traced", 6u);
		AZO_RHI_PROFILE_APP_INFO("Azoth RHI test");

		ASSERT_EQ(sink.plotConfigs.size(), 1u);
		EXPECT_EQ(sink.plotConfigs.front().name, "rhi.test.bytes");
		EXPECT_EQ(sink.plotConfigs.front().format, rhi::plot_format::eMemory);
		EXPECT_TRUE(sink.plotConfigs.front().step);
		EXPECT_FALSE(sink.plotConfigs.front().fill);
		EXPECT_EQ(sink.plotConfigs.front().color, 0x112233u);

		ASSERT_EQ(sink.messages.size(), 3u);
		EXPECT_EQ(sink.messages[0].severity, rhi::message_severity::eError);
		EXPECT_EQ(sink.messages[0].text, "device lost");
		EXPECT_EQ(sink.messages[1].color, 0xff0000u);
		EXPECT_EQ(sink.messages[2].callstackDepth, 6u);

		ASSERT_EQ(sink.appInfos.size(), 1u);
		EXPECT_EQ(sink.appInfos.front(), "Azoth RHI test");
	}

	TEST(SinkEntries, SectionsOpenCloseAndNameTheirCategory)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_SECTION_SETUP(rhi::detail_rhi::SectionCategory, rhi::detail_rhi::SectionCategoryName);
		{
			AZO_RHI_PROFILE_SECTION(rhi::detail_rhi::SectionCategory, "device creation");
			EXPECT_EQ(sink.sections.size(), 1u);
			EXPECT_TRUE(sink.endedSections.empty());
		}

		ASSERT_EQ(sink.sectionCategories.size(), 1u);
		EXPECT_EQ(sink.sectionCategories.front().first, rhi::detail_rhi::SectionCategory);
		EXPECT_EQ(sink.sectionCategories.front().second, rhi::detail_rhi::SectionCategoryName);
		ASSERT_EQ(sink.sections.size(), 1u);
		EXPECT_EQ(sink.sections.front().second, "device creation");
		ASSERT_EQ(sink.endedSections.size(), 1u);
		EXPECT_EQ(sink.endedSections.front(), 1u) << "the section was closed with a token its sink never handed out";
	}

	TEST(SinkEntries, ATrackedAllocationReportsOnceAndFreesOnce)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		int resource = 0;
		{
			AZO_RHI_PROFILE_ALLOCATION(rhi::detail_rhi::unkept, memory);
			AZO_RHI_PROFILE_TRACK_ALLOCATION(memory, rhi::detail_rhi::unkept{}, &resource, 4096u, rhi::detail_rhi::GpuBufferPool);

			AZO_RHI_PROFILE_ALLOCATION(rhi::detail_rhi::unkept, moved);
			moved = std::move(memory);
			EXPECT_TRUE(sink.gpuFrees.empty()) << "moving the mark freed the allocation";

			AZO_RHI_PROFILE_ALLOCATION(rhi::detail_rhi::unkept, unbacked);
			AZO_RHI_PROFILE_TRACK_ALLOCATION(unbacked, rhi::detail_rhi::unkept{}, nullptr, 16u, rhi::detail_rhi::GpuBufferPool);
		}

		ASSERT_EQ(sink.gpuAllocations.size(), 1u) << "a null address was reported, or the real one was not";
		EXPECT_EQ(sink.gpuAllocations.front().address, &resource);
		EXPECT_EQ(sink.gpuAllocations.front().size, 4096u);
		EXPECT_EQ(sink.gpuAllocations.front().pool, rhi::detail_rhi::GpuBufferPool);
		ASSERT_EQ(sink.allocationDepths.size(), 1u) << "the allocation skipped the callstack entry";
		EXPECT_EQ(sink.allocationDepths.front(), static_cast<std::uint32_t>(AZOTH_RHI_CONFIG_PROFILE_CALLSTACK_DEPTH));
		ASSERT_EQ(sink.gpuFrees.size(), 1u);
		EXPECT_EQ(sink.gpuFrees.front().address, &resource);
		EXPECT_EQ(sink.gpuFrees.front().pool, rhi::detail_rhi::GpuBufferPool);
	}

	TEST(SinkEntries, AMemoryDiscardNamesItsPool)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_MEMORY_DISCARD(rhi::detail_rhi::GpuHeapPool);

		ASSERT_EQ(sink.discards.size(), 1u);
		EXPECT_EQ(sink.discards.front(), rhi::detail_rhi::GpuHeapPool);
	}

	TEST(SinkEntries, ATrackedLockReportsInTheOrderTracyExpects)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.lock");
		{
			const std::scoped_lock lock(guard);
		}

		ASSERT_EQ(sink.lockEvents.size(), 3u);
		EXPECT_EQ(sink.lockEvents[0].step, lock_step::eBefore);
		EXPECT_EQ(sink.lockEvents[1].step, lock_step::eAfter);
		EXPECT_EQ(sink.lockEvents[2].step, lock_step::eBeforeUnlock);
		EXPECT_EQ(sink.lockEvents[0].name, "rhi.test.lock");
		EXPECT_EQ(sink.lockEvents[0].site, sink.lockEvents[2].site);

		ASSERT_TRUE(guard.try_lock());
		EXPECT_FALSE(guard.try_lock());
		guard.unlock();

		ASSERT_EQ(sink.lockEvents.size(), 6u);
		EXPECT_EQ(sink.lockEvents[3].step, lock_step::eAfterTry);
		EXPECT_TRUE(sink.lockEvents[3].acquired);
		EXPECT_EQ(sink.lockEvents[4].step, lock_step::eAfterTry);
		EXPECT_FALSE(sink.lockEvents[4].acquired);
		EXPECT_EQ(sink.lockEvents[5].step, lock_step::eBeforeUnlock);
	}

	TEST(SinkEntries, ATrackedLockTakesItsNameAfterConstruction)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.unnamed");
		AZO_RHI_PROFILE_LOCK_NAME(guard, nullptr);
		{
			const std::scoped_lock lock(guard);
		}

		AZO_RHI_PROFILE_LOCK_NAME(guard, "rhi.test.named");
		{
			const std::scoped_lock lock(guard);
		}

		ASSERT_EQ(sink.lockEvents.size(), 6u);
		EXPECT_EQ(sink.lockEvents[0].name, "rhi.test.unnamed") << "a null name replaced the one the lock was built with";
		EXPECT_EQ(sink.lockEvents[3].name, "rhi.test.named");
	}

	TEST(SinkEntries, AnUnlockIsNotReportedToASinkThatNeverSawTheLock)
	{
		test::recording_profiler first;
		test::recording_profiler second;

		AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.swapped");
		{
			const rhi::scoped_profiler scope(&first);
			guard.lock();
		}

		{
			const rhi::scoped_profiler scope(&second);
			guard.unlock();
		}

		EXPECT_EQ(count_steps(first, lock_step::eBeforeUnlock), 0u);
		EXPECT_TRUE(second.lockEvents.empty()) << "a sink was told about the unlock of a lock it never saw taken";

		guard.lock();
		guard.unlock();
		EXPECT_EQ(first.lockEvents.size(), 2u) << "a lock taken with no sink installed was reported";
	}

	TEST(SinkEntries, ALockASinkAnnouncedIsTerminatedOnce)
	{
		test::recording_profiler announcing;
		announcing.announceLocks = true;
		test::recording_profiler silent;

		{
			const rhi::scoped_profiler scope(&announcing);
			AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.announced");
			const std::scoped_lock lock(guard);
		}

		{
			const rhi::scoped_profiler scope(&silent);
			AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.silent");
			const std::scoped_lock lock(guard);
		}

		EXPECT_EQ(count_steps(announcing, lock_step::eTerminate), 1u);
		EXPECT_EQ(count_steps(silent, lock_step::eTerminate), 0u) << "a lock no sink announced was terminated";
	}

	TEST(SinkEntries, ABroadcastForwardsEveryEntryToEverySink)
	{
		test::recording_profiler first;
		test::recording_profiler second;
		const azo::array<rhi::profiler *, 2> sinks{ &first, &second };
		rhi::broadcast_profiler broadcast(sinks);
		const rhi::scoped_profiler scope(&broadcast);

		int resource = 0;
		{
			AZO_RHI_PROFILE_SECTION(rhi::detail_rhi::SectionCategory, "broadcast");
			AZO_RHI_PROFILE_ZONE_NS(zone, "rhi.test.broadcast", 2u);
			AZO_RHI_PROFILE_ZONE_TEXT(zone, "text");
			AZO_RHI_PROFILE_ZONE_VALUE(zone, 9u);
			AZO_RHI_PROFILE_ZONE_COLOR(zone, 1u);
			AZO_RHI_PROFILE_PLOT_CONFIG("rhi.test.bytes", rhi::plot_format::ePercentage, false, true, 0u);
			AZO_RHI_PROFILE_MESSAGE(rhi::message_severity::eDebug, "message");
			AZO_RHI_PROFILE_APP_INFO("info");
			AZO_RHI_PROFILE_ALLOC_S(&resource, 8u, "rhi.test.pool", 4u);
			AZO_RHI_PROFILE_FREE(&resource, "rhi.test.pool");
			AZO_RHI_PROFILE_MEMORY_DISCARD("rhi.test.pool");
			AZO_RHI_PROFILE_SECTION_SETUP(rhi::detail_rhi::SectionCategory, "category");

			AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.broadcastLock");
			const std::scoped_lock lock(guard);
		}

		for (const test::recording_profiler * sink : { &first, &second })
		{
			EXPECT_EQ(sink->zoneDepths, azo::vector<std::uint32_t>{ 2u });
			EXPECT_EQ(sink->zoneTexts.size(), 1u);
			EXPECT_EQ(sink->zoneValues.size(), 1u);
			EXPECT_EQ(sink->zoneColors.size(), 1u);
			EXPECT_EQ(sink->plotConfigs.size(), 1u);
			EXPECT_EQ(sink->messages.size(), 1u);
			EXPECT_EQ(sink->appInfos.size(), 1u);
			EXPECT_EQ(sink->allocationDepths, azo::vector<std::uint32_t>{ 4u });
			EXPECT_EQ(sink->gpuFrees.size(), 1u);
			EXPECT_EQ(sink->discards.size(), 1u);
			EXPECT_EQ(sink->sectionCategories.size(), 1u);
			EXPECT_EQ(sink->sections.size(), 1u);
			EXPECT_EQ(sink->endedSections, azo::vector<std::uint64_t>{ 1u }) << "a sink got back a section token that was not its own";
			EXPECT_EQ(count_steps(*sink, lock_step::eBefore), 1u);
			EXPECT_EQ(count_steps(*sink, lock_step::eAfter), 1u);
			EXPECT_EQ(count_steps(*sink, lock_step::eBeforeUnlock), 1u);
			EXPECT_EQ(sink->beginZoneCalls, sink->endZoneCalls);
		}
	}

	class device_sink_test : public testing::TestWithParam<const char *>
	{
	};

	AZO_RHI_LOCAL_BACKEND_SUITE(device_sink_test);

	TEST_P(device_sink_test, EveryGpuAllocationIsNamedSizedAndFreedExactlyOnce)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		bool madeHeap = false;
		{
			const test::local_device local(GetParam());
			if (!local.is_built() || !local.is_valid())
			{
				GTEST_SKIP() << GetParam() << " made no device here";
			}

			rhi::device dev = local.get();

			const rhi::buffer_desc bufferDesc
			{
				.size	   = 4096,
				.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst,
				.memory	   = rhi::memory_usage::eGpuOnly,
				.debugName = "azoth.rhi.test.trackedBuffer",
			};

			const rhi::texture_desc textureDesc
			{
				.type	   = rhi::texture_type::eTex2D,
				.format	   = rhi::format::eRGBA8UNorm,
				.width	   = 64,
				.height	   = 64,
				.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst,
				.debugName = "azoth.rhi.test.trackedTexture",
			};

			rhi::error error{};
			for (int round = 0; round < 3; ++round)
			{
				const rhi::buffer_handle buffer	  = dev.create_buffer(bufferDesc, error);
				const rhi::texture_handle texture = dev.create_texture(textureDesc, error);
				ASSERT_TRUE(buffer.is_valid() && texture.is_valid()) << (error.message != nullptr ? error.message : "");
				EXPECT_TRUE(dev.destroy(texture, {}, &error));
				EXPECT_TRUE(dev.destroy(buffer, {}, &error));
				EXPECT_TRUE(dev.collect_garbage(error));
			}

			if (dev.get_caps().supportsPlacedResources)
			{
				rhi::heap_desc heapDesc{};
				heapDesc.size	   = std::uint64_t{ 1 } << 20u;
				heapDesc.alignment = std::uint64_t{ 1 } << 16u;
				heapDesc.debugName = "azoth.rhi.test.trackedHeap";

				const rhi::heap_handle heap = dev.create_heap(heapDesc, error);
				ASSERT_TRUE(heap.is_valid()) << (error.message != nullptr ? error.message : "");
				madeHeap = true;
				EXPECT_TRUE(dev.destroy(heap, {}, &error));
				EXPECT_TRUE(dev.collect_garbage(error));
			}
		}

		std::map<std::pair<std::string, const void *>, bool> live;
		std::size_t buffers	 = 0;
		std::size_t textures = 0;
		std::size_t heaps	 = 0;
		for (const auto & [allocated, event] : sink.gpuLog)
		{
			bool & isLive = live[{ event.pool, event.address }];
			if (allocated)
			{
				EXPECT_FALSE(isLive) << "an address was allocated twice in " << event.pool << ", which ends a Tracy session";
				EXPECT_NE(event.address, nullptr);
				EXPECT_FALSE(event.pool.empty()) << "an allocation went to the unnamed pool";
				buffers += event.pool == rhi::detail_rhi::GpuBufferPool ? 1u : 0u;
				textures += event.pool == rhi::detail_rhi::GpuTexturePool ? 1u : 0u;
				heaps += event.pool == rhi::detail_rhi::GpuHeapPool ? 1u : 0u;
				if (event.pool == rhi::detail_rhi::GpuBufferPool)
				{
					EXPECT_GE(event.size, 4096u);
				}
			}
			else
			{
				EXPECT_TRUE(isLive) << "a free had no allocation before it in " << event.pool << ", which ends a Tracy session";
			}

			isLive = allocated;
		}

		for (const auto & [key, isLive] : live)
		{
			EXPECT_FALSE(isLive) << "an allocation in " << key.first << " outlived its device";
		}

		EXPECT_GE(buffers, 3u) << "buffers did not reach the " << rhi::detail_rhi::GpuBufferPool << " pool";
		EXPECT_GE(textures, 3u) << "textures did not reach the " << rhi::detail_rhi::GpuTexturePool << " pool";
		if (madeHeap)
		{
			EXPECT_GE(heaps, 1u) << "heaps did not reach the " << rhi::detail_rhi::GpuHeapPool << " pool";
		}
	}

	TEST_P(device_sink_test, EachDeviceGuardCarriesItsOwnName)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		const test::local_device local(GetParam());
		if (!local.is_built() || !local.is_valid())
		{
			GTEST_SKIP() << GetParam() << " made no device here";
		}

		rhi::error error{};
		const rhi::buffer_handle buffer = local.get().create_buffer(
			rhi::buffer_desc{
				.size	   = 256,
				.usage	   = rhi::buffer_usage::eCopyDst,
				.debugName = "azoth.rhi.test.guarded",
			},
			error);
		ASSERT_TRUE(buffer.is_valid());

		bool named = false;
		for (const test::recording_profiler::lock_event & event : sink.lockEvents)
		{
			named = named || event.name.rfind("rhi.device.guard.", 0) == 0;
		}

		EXPECT_TRUE(named) << "no device guard reported under a name of its own";
	}

#else

	[[nodiscard, maybe_unused]] int counted_value(int & counter) AZO_NOEXCEPT
	{
		return ++counter;
	}

	[[nodiscard, maybe_unused]] const char * counted_text(int & counter) AZO_NOEXCEPT
	{
		++counter;

		return "text";
	}

	TEST(SinkEntries, CompiledOutProfilingEvaluatesNothingAndCallsNothing)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		int evaluated = 0;
		{
			AZO_RHI_PROFILE_ZONE_N(zone, "rhi.test.off");
			AZO_RHI_PROFILE_ZONE_S("rhi.test.off", 4u);
			AZO_RHI_PROFILE_ZONE_TEXT(zone, counted_text(evaluated));
			AZO_RHI_PROFILE_ZONE_VALUE(zone, counted_value(evaluated));
			AZO_RHI_PROFILE_PLOT("rhi.test.off", counted_value(evaluated));
			AZO_RHI_PROFILE_PLOT_CONFIG("rhi.test.off", rhi::plot_format::eMemory, true, false, 0u);
			AZO_RHI_PROFILE_MESSAGE(rhi::message_severity::eInfo, counted_text(evaluated));
			AZO_RHI_PROFILE_APP_INFO(counted_text(evaluated));
			AZO_RHI_PROFILE_ALLOC(&evaluated, counted_value(evaluated), "rhi.test.pool");
			AZO_RHI_PROFILE_FREE(&evaluated, "rhi.test.pool");
			AZO_RHI_PROFILE_MEMORY_DISCARD("rhi.test.pool");
			AZO_RHI_PROFILE_SECTION(rhi::detail_rhi::SectionCategory, "off");
			AZO_RHI_PROFILE_SECTION_SETUP(rhi::detail_rhi::SectionCategory, "off");

			AZO_RHI_PROFILE_LOCKABLE(std::mutex, guard, "rhi.test.off");
			AZO_RHI_PROFILE_LOCK_NAME(guard, "rhi.test.renamed");
			const std::scoped_lock lock(guard);

			static_assert(sizeof(guard) == sizeof(std::mutex), "a lock grew with profiling compiled out");
		}

		EXPECT_EQ(evaluated, 0) << "a compiled out macro evaluated its argument";
		EXPECT_EQ(sink.beginZoneCalls, 0);
		EXPECT_TRUE(sink.plots.empty());
		EXPECT_TRUE(sink.messages.empty());
		EXPECT_TRUE(sink.gpuLog.empty());
		EXPECT_TRUE(sink.sections.empty());
		EXPECT_TRUE(sink.lockEvents.empty());
	}

	TEST(SinkEntries, CompiledOutProfilingReportsNoDeviceMemory)
	{
		test::recording_profiler sink;
		const rhi::scoped_profiler scope(&sink);

		{
			const test::local_device local("null");
			ASSERT_TRUE(local.is_valid());

			rhi::error error{};
			const rhi::buffer_handle buffer = local.get().create_buffer(
				rhi::buffer_desc{
					.size  = 256,
					.usage = rhi::buffer_usage::eCopyDst,
				},
				error);
			ASSERT_TRUE(buffer.is_valid());
		}

		EXPECT_TRUE(sink.gpuLog.empty());
		EXPECT_TRUE(sink.lockEvents.empty());
	}

#endif

	class gpu_timing_test : public test::local_backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			static constexpr azo::array timestamps{ rhi::device_feature::eTimestampQueries };

			rhi::device_desc desc{};
			desc.preferredFeatures = timestamps;

			return desc;
		}

		static constexpr std::uint64_t WorkBytes = 16ull << 20;

		[[nodiscard]] rhi::buffer_handle make_buffer(const std::uint64_t size, const rhi::flags<rhi::buffer_usage> usage, const rhi::memory_usage memory)
		{
			rhi::error error{};
			rhi::buffer_desc desc{};
			desc.size	= size;
			desc.usage	= usage;
			desc.memory = memory;

			return dev().create_buffer(desc, error);
		}

		[[nodiscard]] rhi::query_pool_handle make_queries(const std::uint32_t count)
		{
			rhi::query_pool_desc desc{};
			desc.type		= rhi::query_type::eTimestamp;
			desc.queryCount = count;
			const auto made = dev().create_query_pool_with_result(desc);

			return made ? made.value() : rhi::query_pool_handle{};
		}

		void prepare()
		{
			rhi::error error{};
			m_source =
				make_buffer(WorkBytes, rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eCopySrc) | rhi::buffer_usage::eCopyDst, rhi::memory_usage::eGpuOnly);
			m_target = make_buffer(WorkBytes, rhi::buffer_usage::eCopyDst, rhi::memory_usage::eGpuOnly);
			ASSERT_TRUE(m_source.is_valid() && m_target.is_valid());
			m_queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
			ASSERT_TRUE(m_queue.is_valid());
			m_pool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
			ASSERT_TRUE(m_pool.is_valid());
		}

		[[nodiscard]] bool work(rhi::command_list & list)
		{
			rhi::error error{};

			return list.copy_buffer(m_target, 0, m_source, 0, WorkBytes, error);
		}

		[[nodiscard]] bool run(rhi::command_list & list)
		{
			rhi::error error{};
			azo::array<const rhi::command_list *, 1> lists{ &list };

			return m_queue.submit(rhi::submit_desc{ .commandLists = lists }, error) && m_queue.wait_idle(error);
		}

		[[nodiscard]] bool resolve_later(const rhi::query_pool_handle queries, const std::uint32_t count, const rhi::buffer_handle stamps)
		{
			rhi::error error{};
			rhi::command_list later = m_pool.allocate("azoth.rhi.test.laterResolve", error);

			return later.is_valid() && later.begin(error) && later.resolve_query_data(queries, 0, count, stamps, 0) && later.end(error) && run(later);
		}

		[[nodiscard]] bool read(const rhi::buffer_handle stamps, const std::span<std::uint64_t> out)
		{
			rhi::error error{};
			const rhi::mapped_memory mapped = dev().map(stamps,
				rhi::map_desc{
					.mode = rhi::map_mode::eRead,
					.size = out.size_bytes(),
				},
				error);
			if (mapped.data == nullptr)
			{
				return false;
			}

			std::memcpy(out.data(), mapped.data, out.size_bytes());
			AZO_DISCARD(dev().unmap(stamps));

			return true;
		}

#ifdef TRACY_ENABLE
		void zoned_frame(rhi::tracy_profiler & tracy, bool ownContext);
#endif

		rhi::buffer_handle m_source{};
		rhi::buffer_handle m_target{};
		rhi::queue m_queue;
		rhi::command_pool m_pool;
	};

	AZO_RHI_LOCAL_BACKEND_SUITE(gpu_timing_test);

	TEST_P(gpu_timing_test, APassScopeTimesTheTransfersRecordedUnderIt)
	{
		if (!caps().supportsTimestampQueries)
		{
			GTEST_SKIP() << "this device writes no timestamps";
		}

		prepare();
		ASSERT_FALSE(HasFatalFailure());

		rhi::error error{};
		const rhi::query_pool_handle queries = make_queries(4);
		const rhi::buffer_handle stamps		 = make_buffer(4 * sizeof(std::uint64_t), rhi::buffer_usage::eCopyDst, rhi::memory_usage::eCpuReadback);
		ASSERT_TRUE(queries.is_valid() && stamps.is_valid());
		rhi::command_list list = m_pool.allocate("azoth.rhi.test.passScope", error);
		ASSERT_TRUE(list.is_valid());

		const auto before = dev().calibrate_timestamp_with_result(rhi::queue_type::eGraphics);

		ASSERT_TRUE(list.begin(error));
		ASSERT_TRUE(list.reset_query_pool(queries, 0, 4));

		const rhi::rendering_timestamp_writes first{ queries, 0, 1 };
		ASSERT_TRUE(test::pass_timer::set_pass_timestamps(list, &first, nullptr));
		ASSERT_TRUE(work(list) && work(list));

		bool firstSampled = false;
		const rhi::rendering_timestamp_writes second{ queries, 2, 3 };
		ASSERT_TRUE(test::pass_timer::set_pass_timestamps(list, &second, &firstSampled));
		ASSERT_TRUE(work(list));

		bool secondSampled = false;
		ASSERT_TRUE(test::pass_timer::set_pass_timestamps(list, nullptr, &secondSampled));
		EXPECT_TRUE(firstSampled);
		EXPECT_TRUE(secondSampled);

		bool nothingOpen = true;
		EXPECT_TRUE(test::pass_timer::set_pass_timestamps(list, nullptr, &nothingOpen));
		EXPECT_FALSE(nothingOpen) << "closing with no scope open reported a sampled scope";

		ASSERT_TRUE(list.end(error));
		ASSERT_TRUE(run(list));
		ASSERT_TRUE(resolve_later(queries, 4, stamps));

		const auto after = dev().calibrate_timestamp_with_result(rhi::queue_type::eGraphics);

		if (backend_name() == "null")
		{
			return;
		}

		azo::array<std::uint64_t, 4> stamped{};
		ASSERT_TRUE(read(stamps, stamped));

		std::cout << "[pass] " << backend_name() << " first=" << stamped[0] << ".." << stamped[1] << " second=" << stamped[2] << ".." << stamped[3] << '\n';

		for (const std::uint64_t stamp : stamped)
		{
			EXPECT_NE(stamp, 0u);
		}

		EXPECT_LT(stamped[0], stamped[1]) << "the first scope held two 16 MB copies and measured no time";
		EXPECT_LT(stamped[2], stamped[3]) << "the second scope held a 16 MB copy and measured no time";

		if (!caps().supportsOrderedTimestamps && before && after && before.value().calibrated && after.value().calibrated)
		{
			EXPECT_GT(stamped[0], before.value().gpuTimestamp);
			EXPECT_LE(stamped[3], after.value().gpuTimestamp);
		}
	}

	TEST_P(gpu_timing_test, AListResolvesTheTimestampsItWroteAroundATransfer)
	{
		if (!caps().supportsTimestampQueries || backend_name() == "null")
		{
			GTEST_SKIP() << "this device resolves no timestamps";
		}
#ifdef __APPLE__
		if (backend_name() == "vulkan")
		{
			GTEST_SKIP() << "MoltenVK resolves zero for a stamp written after transfer work in the same list";
		}
#endif
		prepare();
		ASSERT_FALSE(HasFatalFailure());

		rhi::error error{};
		const rhi::query_pool_handle queries = make_queries(2);
		const rhi::buffer_handle stamps		 = make_buffer(2 * sizeof(std::uint64_t), rhi::buffer_usage::eCopyDst, rhi::memory_usage::eCpuReadback);
		ASSERT_TRUE(queries.is_valid() && stamps.is_valid());
		rhi::command_list list = m_pool.allocate("azoth.rhi.test.sameListResolve", error);
		ASSERT_TRUE(list.is_valid());

		ASSERT_TRUE(list.begin(error));
		ASSERT_TRUE(list.reset_query_pool(queries, 0, 2));
		ASSERT_TRUE(list.write_timestamp(queries, 0, rhi::stage::eAllCommands, error));
		ASSERT_TRUE(work(list));
		ASSERT_TRUE(list.write_timestamp(queries, 1, rhi::stage::eAllCommands, error));
		ASSERT_TRUE(list.resolve_query_data(queries, 0, 2, stamps, 0));
		ASSERT_TRUE(list.end(error));
		ASSERT_TRUE(run(list));

		azo::array<std::uint64_t, 2> stamped{};
		ASSERT_TRUE(read(stamps, stamped));
		EXPECT_NE(stamped[0], 0u);
		EXPECT_NE(stamped[1], 0u) << "the stamp written after the copy came back unwritten";
	}

#ifdef TRACY_ENABLE

	struct observed_zone final
	{
		std::string name;
		std::uint64_t begin = 0;
		std::uint64_t end	= 0;
		bool rendering		= false;
	};

	void record_zone(void * const user, const rhi::gpu_zone_sample & sample)
	{
		static_cast<azo::vector<observed_zone> *>(user)->push_back({ sample.name, sample.begin, sample.end, sample.rendering });
	}

	[[nodiscard]] std::size_t count_named(const azo::vector<observed_zone> & zones, const std::string_view name)
	{
		std::size_t count = 0;
		for (const observed_zone & zone : zones)
		{
			count += zone.name == name ? 1u : 0u;
		}

		return count;
	}

	void gpu_timing_test::zoned_frame(rhi::tracy_profiler & tracy, const bool ownContext)
	{
		prepare();
		ASSERT_FALSE(HasFatalFailure());

		rhi::error error{};
		const rhi::texture_handle color = dev().create_texture(
			rhi::texture_desc{
				.type	= rhi::texture_type::eTex2D,
				.format = rhi::format::eRGBA8UNorm,
				.width	= 64,
				.height = 64,
				.usage	= rhi::texture_usage::eColorAttachment,
			},
			error);
		ASSERT_TRUE(color.is_valid());
		const rhi::texture_view_handle colorView = dev().create_texture_view(color, rhi::texture_view_desc{ .type = rhi::texture_view_type::eTex2D }, error);
		ASSERT_TRUE(colorView.is_valid());
		const azo::array colors
		{
			rhi::rendering_attachment{
				.view  = colorView,
				.state = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
				.load  = rhi::load_op::eClear,
				.store = rhi::store_op::eStore,
			},
		};

		rhi::command_list list = m_pool.allocate("azoth.rhi.test.sinkFrame", error);
		ASSERT_TRUE(list.is_valid());
		ASSERT_TRUE(list.begin(error));
		ASSERT_EQ(tracy.begin_frame_gpu(list, 0), ownContext);

		tracy.begin_gpu_zone(list,
			{
				.name = "transfers",
				.file = __FILE__,
				.line = __LINE__,
			});
		ASSERT_TRUE(work(list) && work(list));
		tracy.end_gpu_zone(list);

		tracy.begin_gpu_zone(list,
			{
				.name = "more transfers",
				.file = __FILE__,
				.line = __LINE__,
			});
		ASSERT_TRUE(work(list));
		tracy.end_gpu_zone(list);

		tracy.begin_gpu_zone(list,
			{
				.name = "pass",
				.file = __FILE__,
				.line = __LINE__,
			});
		ASSERT_TRUE(list.transition(color, rhi::resource_use::eDiscard, rhi::resource_use::eColorTarget, error));
		ASSERT_TRUE(list.begin_rendering(
			rhi::begin_rendering_desc{
				.colors = colors,
				.width	= 64,
				.height = 64,
			},
			error));
		tracy.begin_gpu_zone(list,
			{
				.name = "inside rendering",
				.file = __FILE__,
				.line = __LINE__,
			});
		tracy.end_gpu_zone(list);
		ASSERT_TRUE(list.end_rendering(error));
		tracy.end_gpu_zone(list);

		tracy.collect_gpu(list);
		ASSERT_TRUE(list.end(error));

		const azo::array<const rhi::command_list *, 1> lists{ &list };
		ASSERT_EQ(tracy.submit_gpu(0, lists), ownContext);
		ASSERT_TRUE(run(list));
	}

	TEST_P(gpu_timing_test, ASinkEmitsEveryGpuZoneItIsAskedFor)
	{
		rhi::tracy_profiler tracy;
		if (!tracy.configure_gpu(dev(), { .queriesPerSlot = 64 }).own)
		{
			GTEST_SKIP() << "the sink cannot time this device";
		}

		azo::vector<observed_zone> zones;
		tracy.observe_gpu_zones(&record_zone, &zones);
		const test::scoped_profiler installed(&tracy);

		zoned_frame(tracy, true);
		ASSERT_FALSE(HasFatalFailure());

		const std::size_t emitted = tracy.retire_gpu(0);

		for (const observed_zone & zone : zones)
		{
			std::cout << "[zone] " << backend_name() << ' ' << (zone.rendering ? "Rendering: " : "") << zone.name << " begin=" << zone.begin
					  << " length=" << zone.end - zone.begin << '\n';
			EXPECT_NE(zone.begin, 0u) << zone.name;
			EXPECT_LE(zone.begin, zone.end) << zone.name;
		}

		EXPECT_EQ(emitted, 4u) << "the frame opened four GPU zones";
		EXPECT_EQ(zones.size(), emitted);
		for (const char * const name : { "transfers", "more transfers", "pass", "inside rendering" })
		{
			EXPECT_EQ(count_named(zones, name), 1u) << name;
		}

		for (const observed_zone & zone : zones)
		{
			if (zone.name == "transfers" || zone.name == "more transfers")
			{
				EXPECT_LT(zone.begin, zone.end) << zone.name << " held a 16 MB copy and measured no time";
			}
		}
	}

	TEST_P(gpu_timing_test, ANativeGpuContextOpensOnAMetalDeviceOnly)
	{
		rhi::tracy_profiler tracy;
		const rhi::tracy_gpu_contexts contexts = tracy.configure_gpu(dev(),
			{
				.queriesPerSlot = 64,
				.nativeContext	= true,
			});
		const bool configured = contexts.own;
		const bool native	  = contexts.native;
		const bool metal4	  = backend_name() == "metal4";
		std::cout << "[native] " << backend_name() << " configureGpu=" << configured << " configureNativeGpu=" << native << '\n';
		if (backend_name().rfind("metal", 0) != 0)
		{
			EXPECT_FALSE(native) << "a device with no Tracy back-end of its own got a native context";
			return;
		}
	#ifdef AZOTH_RHI_TRACY_METAL4
		EXPECT_TRUE(native || !metal4);
	#endif
	#ifdef AZOTH_RHI_TRACY_METAL
		EXPECT_TRUE(native || metal4);
	#endif
		if (!native)
		{
			GTEST_SKIP() << "this build carries no Tracy bridge for this backend";
		}

		azo::vector<observed_zone> zones;
		tracy.observe_gpu_zones(&record_zone, &zones);
		const test::scoped_profiler installed(&tracy);

		EXPECT_TRUE(configured) << "a native context took the sink's own context away";
		zoned_frame(tracy, configured);
		ASSERT_FALSE(HasFatalFailure());

		const std::size_t expected = configured ? 4u : 0u;
		EXPECT_EQ(tracy.retire_gpu(0), expected) << "the sink's own zones did not survive beside the native context";
		EXPECT_EQ(zones.size(), expected);
	}

	TEST_P(gpu_timing_test, TheGpuConfigurationAloneDecidesTheNativeContext)
	{
		rhi::tracy_profiler tracy;
		const rhi::tracy_gpu_contexts withNative = tracy.configure_gpu(dev(),
			{
				.queriesPerSlot = 3,
				.nativeContext	= true,
			});
		EXPECT_FALSE(withNative.own) << "an odd query count still made the sink's own context";
		const test::native_zone_context probe(dev(), backend_name());
		if (probe.get() == nullptr)
		{
			EXPECT_FALSE(withNative.native) << "a device with no Tracy back-end of its own got a native context";
			return;
		}

		EXPECT_TRUE(withNative.native) << "the native context waited on the sink's own context, which this configuration refuses";

		const rhi::tracy_gpu_contexts without = tracy.configure_gpu(dev(), { .queriesPerSlot = 64 });
		EXPECT_FALSE(without.native) << "a configuration that asks for no native context kept the last one";
	}

	TEST_P(gpu_timing_test, ARecordingListOutlivesTheNativeGpuContext)
	{
		rhi::tracy_profiler tracy;
		if (!tracy.configure_gpu(dev(), { .queriesPerSlot = 64, .nativeContext = true }).native)
		{
			GTEST_SKIP() << "this device has no native Tracy context";
		}

		prepare();
		ASSERT_FALSE(HasFatalFailure());

		rhi::error error{};
		rhi::command_list list = m_pool.allocate("azoth.rhi.test.outlives", error);
		ASSERT_TRUE(list.is_valid());
		ASSERT_TRUE(list.begin(error));
		tracy.begin_gpu_zone(list,
			{
				.name = "outlives",
				.file = __FILE__,
				.line = __LINE__,
			});
		ASSERT_TRUE(work(list));
		const test::native_zone_state live = test::read_native_zones(list, backend_name());
		ASSERT_TRUE(live.known);
		EXPECT_NE(live.context, nullptr);
	#ifndef TRACY_ON_DEMAND
		EXPECT_NE(live.top, nullptr) << "the sink handed the list no location, so no native zone is open";
		if (backend_name() == "metal4")
		{
			EXPECT_TRUE(live.encoderZoneOpen) << "the transfer opened no encoder zone";
		}
	#endif
		tracy.shutdown_gpu();
		ASSERT_TRUE(work(list));
		ASSERT_TRUE(list.end(error));
		ASSERT_TRUE(run(list));
	}

	TEST_P(gpu_timing_test, EqualGpuZoneLocationsShareOneEntryAcrossThreads)
	{
	#ifdef TRACY_ON_DEMAND
		GTEST_SKIP() << "an on-demand build interns nothing until a viewer connects";
	#else
		rhi::tracy_profiler tracy;
		if (!tracy
				.configure_gpu(dev(),
					{
						.queriesPerSlot = 64,
						.nativeContext	= true,
					})
				.native)
		{
			GTEST_SKIP() << "this device has no native Tracy context";
		}

		constexpr std::size_t threadCount = 4;
		azo::array<const void *, threadCount> tops{};
		azo::array<const void *, threadCount> others{};
		azo::array<std::thread, threadCount> threads;
		for (std::size_t thread = 0; thread < threadCount; ++thread)
		{
			threads.at(thread) = std::thread(
				[&, thread]
				{
					rhi::error error{};
					rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.internPool" }, error);
					rhi::command_list list = pool.allocate("azoth.rhi.test.intern", error);
					if (!list.is_valid() || !list.begin(error))
					{
						return;
					}

					const std::string name = "interned zone";
					tracy.begin_gpu_zone(list,
						{
							.name = name.c_str(),
							.file = __FILE__,
							.line = 7,
						});
					tops.at(thread) = test::read_native_zones(list, backend_name()).top;
					tracy.begin_gpu_zone(list,
						{
							.name = name.c_str(),
							.file = __FILE__,
							.line = 8,
						});
					others.at(thread) = test::read_native_zones(list, backend_name()).top;
					tracy.end_gpu_zone(list);
					tracy.end_gpu_zone(list);
					AZO_DISCARD(list.end(error));
				});
		}

		for (std::thread & worker : threads)
		{
			worker.join();
		}

		for (std::size_t thread = 0; thread < threadCount; ++thread)
		{
			ASSERT_NE(tops.at(thread), nullptr) << "thread " << thread << " opened no native zone";
			EXPECT_EQ(tops.at(thread), tops.front()) << "one location was interned twice";
			EXPECT_EQ(others.at(thread), others.front()) << "one location was interned twice";
		}

		EXPECT_NE(tops.front(), others.front()) << "two locations on different lines shared one entry";
	#endif
	}

	TEST_P(gpu_timing_test, AMetal4NativeContextTakesGraphicsListsOnly)
	{
		if (backend_name() != "metal4")
		{
			GTEST_SKIP() << "only a Metal 4 context collects through one queue";
		}

		rhi::tracy_profiler tracy;
		if (!tracy.configure_gpu(dev(), { .nativeContext = true }).native)
		{
			GTEST_SKIP() << "this build carries no Tracy bridge for Metal 4";
		}

		rhi::error error{};
		rhi::command_pool graphicsPool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.graphicsPool" }, error);
		rhi::command_pool computePool  = dev().create_command_pool(
			rhi::command_pool_desc{
				.queueType = rhi::queue_type::eCompute,
				.debugName = "azoth.rhi.test.computePool",
			},
			error);
		if (!computePool.is_valid())
		{
			GTEST_SKIP() << "this device has no compute queue";
		}

		ASSERT_TRUE(graphicsPool.is_valid());
		rhi::command_list graphics = graphicsPool.allocate("azoth.rhi.test.graphicsZone", error);
		rhi::command_list compute  = computePool.allocate("azoth.rhi.test.computeZone", error);
		ASSERT_TRUE(graphics.is_valid() && compute.is_valid());
		ASSERT_TRUE(graphics.begin(error) && compute.begin(error));

		const rhi::zone_location location
		{
			.name = "queue filter",
			.file = __FILE__,
			.line = __LINE__,
		};
		tracy.begin_gpu_zone(graphics, location);
		tracy.begin_gpu_zone(compute, location);
		const test::native_zone_state onGraphics = test::read_native_zones(graphics, backend_name());
		const test::native_zone_state onCompute	 = test::read_native_zones(compute, backend_name());
		EXPECT_NE(onGraphics.context, nullptr) << "a graphics list did not take the Metal 4 context";
		EXPECT_EQ(onGraphics.depth, 1u);
		EXPECT_EQ(onCompute.context, nullptr) << "a compute list took a context that collects through the graphics queue";
		EXPECT_EQ(onCompute.depth, 0u);
		tracy.end_gpu_zone(graphics);
		tracy.end_gpu_zone(compute);
		ASSERT_TRUE(graphics.end(error) && compute.end(error));
	}

	TEST_P(gpu_timing_test, ASinkEmitsNoZoneForAStampTheDriverNeverWrote)
	{
		if (!caps().supportsTimestampQueries || backend_name() == "null")
		{
			GTEST_SKIP() << "this device resolves no timestamps";
		}

		prepare();
		ASSERT_FALSE(HasFatalFailure());

		rhi::error error{};
		{
			const rhi::query_pool_handle queries = make_queries(2);
			const rhi::buffer_handle stamps		 = make_buffer(2 * sizeof(std::uint64_t), rhi::buffer_usage::eCopyDst, rhi::memory_usage::eCpuReadback);
			ASSERT_TRUE(queries.is_valid() && stamps.is_valid());
			rhi::command_list control = m_pool.allocate("azoth.rhi.test.control", error);
			ASSERT_TRUE(control.is_valid());
			ASSERT_TRUE(control.begin(error));
			ASSERT_TRUE(control.reset_query_pool(queries, 0, 2));
			ASSERT_TRUE(control.write_timestamp(queries, 0, rhi::stage::eAllCommands, error));
			ASSERT_TRUE(work(control));
			ASSERT_TRUE(control.write_timestamp(queries, 1, rhi::stage::eAllCommands, error));
			ASSERT_TRUE(control.resolve_query_data(queries, 0, 2, stamps, 0));
			ASSERT_TRUE(control.end(error));
			ASSERT_TRUE(run(control));

			azo::array<std::uint64_t, 2> stamped{};
			ASSERT_TRUE(read(stamps, stamped));
			if (stamped[0] != 0 && stamped[1] != 0)
			{
				GTEST_SKIP() << "this driver resolved every stamp its list wrote, so it leaves nothing unanswered to drop";
			}
		}

		rhi::tracy_profiler tracy;
		ASSERT_TRUE(tracy.configure_gpu(dev(), { .queriesPerSlot = 64 }).own);
		azo::vector<observed_zone> zones;
		tracy.observe_gpu_zones(&record_zone, &zones);

		rhi::command_list list = m_pool.allocate("azoth.rhi.test.unanswered", error);
		ASSERT_TRUE(list.is_valid());
		ASSERT_TRUE(list.begin(error));
		ASSERT_TRUE(tracy.begin_frame_gpu(list, 0));
		for (const char * const name : { "first", "second" })
		{
			tracy.begin_gpu_zone(list,
				{
					.name = name,
					.file = __FILE__,
					.line = __LINE__,
				});
			ASSERT_TRUE(work(list));
			tracy.end_gpu_zone(list);
		}

		tracy.collect_gpu(list);
		ASSERT_TRUE(list.end(error));

		const azo::array<const rhi::command_list *, 1> lists{ &list };
		ASSERT_TRUE(tracy.submit_gpu(0, lists));
		ASSERT_TRUE(run(list));

		const std::size_t emitted = tracy.retire_gpu(0);
		std::cout << "[zone] " << backend_name() << " emitted " << emitted << " of 2 after a resolve that left stamps unwritten\n";
		EXPECT_EQ(zones.size(), emitted);
		for (const observed_zone & zone : zones)
		{
			EXPECT_NE(zone.begin, 0u) << zone.name << " was emitted with a begin stamp the driver never wrote";
			EXPECT_NE(zone.end, 0u) << zone.name << " was emitted with an end stamp the driver never wrote";
		}
	}

#endif

	TEST_P(gpu_timing_test, ASinkCanTimeEveryDeviceThatHasCalibratedTimestamps)
	{
		const rhi::device_caps & reported = caps();
		std::cout << "[caps] " << backend_name() << " api=" << dev().get_graphics_api_name() << " timestampQueries=" << reported.supportsTimestampQueries
				  << " writesInScope=" << reported.supportsTimestampWritesInScope << " ordered=" << reported.supportsOrderedTimestamps
				  << " calibration=" << reported.supportsTimestampCalibration << " validBits=" << reported.timestampValidBits << '\n';

#ifdef TRACY_ENABLE
		rhi::tracy_profiler tracy;
		const bool configured = tracy.configure_gpu(dev(), {}).own;
		std::cout << "[caps] " << backend_name() << " tracyConfigureGpu=" << configured << '\n';

		if (reported.supportsTimestampQueries && reported.supportsTimestampCalibration && !reported.supportsOrderedTimestamps &&
			reported.timestampValidBits == 64)
		{
			EXPECT_TRUE(configured) << "a device that samples whole passes was refused for lacking writes inside a scope, which that path never makes";
		}

		if (!reported.supportsTimestampQueries)
		{
			EXPECT_FALSE(configured);
		}
#endif
	}

} // namespace

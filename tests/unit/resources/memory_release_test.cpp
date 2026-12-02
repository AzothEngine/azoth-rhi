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

#if defined(AZOTH_RHI_BACKEND_METAL) || defined(AZOTH_RHI_BACKEND_METAL4)

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/rhi/backend/dispatch.hpp"
	#include "azoth/rhi/backend/support/slot_map.hpp"
	#include "azoth/rhi/commands/command.hpp"
	#include "azoth/rhi/commands/sync.hpp"
	#include "azoth/rhi/core/enums.hpp"
	#include "azoth/rhi/core/external.hpp"
	#include "azoth/rhi/core/flags.hpp"
	#include "azoth/rhi/core/resource_handles.hpp"
	#include "azoth/rhi/core/result.hpp"
	#include "azoth/rhi/device/device.hpp"
	#include "azoth/rhi/native/metal_native.hpp"
	#include "azoth/rhi/native/native_access.hpp"
	#include "azoth/rhi/resources/descriptors.hpp"
	#include "azoth/rhi/resources/resources.hpp"
	#include "azoth/rhi/resources/texture_view.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/metal_common/retire.hpp"
	#include "harness/local_devices.hpp"

	#include <gtest/gtest.h>

	#include <Foundation/NSAutoreleasePool.hpp>
	#include <Foundation/NSSharedPtr.hpp>
	#include <Metal/MTLBuffer.hpp>
	#include <Metal/MTLDevice.hpp>
	#include <Metal/MTLResidencySet.hpp>
	#include <Metal/MTLResource.hpp>

	#include <chrono>
	#include <cstddef>
	#include <cstdint>
	#include <iostream>
	#include <memory>
	#include <string>
	#include <thread>
	#include <type_traits>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::uint32_t ResourceCount = 32;
	constexpr std::uint64_t BufferBytes	  = std::uint64_t{ 8 } << 20u;
	constexpr std::uint32_t TextureDim	  = 1024;
	constexpr std::uint64_t TextureBytes  = std::uint64_t{ TextureDim } * TextureDim * 4u;
	constexpr std::uint64_t CreatedBytes  = ResourceCount * (BufferBytes + TextureBytes);
	constexpr std::uint64_t Slack		  = std::uint64_t{ 4 } << 20u;

	constexpr std::uint32_t ArenaSetCount  = 4096;
	constexpr std::uint64_t ArenaSetsBytes = std::uint64_t{ 512 } << 10u;
	constexpr std::uint64_t ArenaSlack	   = std::uint64_t{ 128 } << 10u;

	constexpr std::uint64_t HeapBytes = std::uint64_t{ 64 } << 20u;

	constexpr azo::array<const char *, 2> MetalBackendNames{ "metal", "metal4" };

	constexpr azo::array<rhi::queue_request, 3> EveryQueue
	{
		rhi::queue_request{ .type = rhi::queue_type::eGraphics },
		rhi::queue_request{ .type = rhi::queue_type::eCompute },
		rhi::queue_request{ .type = rhi::queue_type::eCopy },
	};

	static_assert(!std::is_constructible_v<azo::rhi::metal_common::admission, const MTL::Allocation *>,
		"an admission made from a bare allocation would let a destroy remove what no ledger admitted");

	[[nodiscard]] std::string describe(const rhi::error & error)
	{
		return error.message != nullptr ? error.message : "no message";
	}

	struct created final
	{
		azo::vector<rhi::buffer_handle> buffers;
		azo::vector<rhi::texture_handle> textures;
		azo::vector<rhi::texture_view_handle> views;
	};

	struct held_work final
	{
		rhi::timeline_handle gate{};
		rhi::queue queue{};
		rhi::command_pool pool{};
		rhi::command_list list{};
	};

	struct arena_sets final
	{
		rhi::descriptor_set_layout_handle layout{};
		rhi::descriptor_arena arena{};
		std::uint64_t before = 0;
	};

	class memory_release_test : public test::local_backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			return rhi::device_desc{ .queues = EveryQueue };
		}

		void SetUp() override
		{
			test::local_backend_test::SetUp();

			if (IsSkipped())
			{
				return;
			}

	#ifdef AZOTH_RHI_BACKEND_METAL
			if (backend_name() == "metal")
			{
				if (const rhi::result<rhi::metal_native_device> native = rhi::get_metal_native_device(dev()); native)
				{
					m_native = native.value().device;
				}
			}
	#endif
	#ifdef AZOTH_RHI_BACKEND_METAL4
			if (backend_name() == "metal4")
			{
				if (const rhi::result<rhi::metal4_native_device> native = rhi::get_metal4_native_device(dev()); native)
				{
					m_native = native.value().device;
				}
			}
	#endif
			ASSERT_NE(m_native, nullptr) << backend_name() << " gave no MTLDevice to read the counter from";

			m_baseline = allocated();
			prove_the_counter_is_prompt();
		}

		[[nodiscard]] std::uint64_t allocated() const
		{
			return m_native->currentAllocatedSize();
		}

		void prove_the_counter_is_prompt() const
		{
			{
				const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

				azo::vector<NS::SharedPtr<MTL::Buffer>> raw;
				for (std::uint32_t index = 0; index < ResourceCount; ++index)
				{
					raw.push_back(NS::TransferPtr(m_native->newBuffer(BufferBytes, MTL::ResourceStorageModePrivate)));
					ASSERT_NE(raw.back().get(), nullptr);
				}

				ASSERT_GE(allocated(), m_baseline + ResourceCount * BufferBytes) << "the counter did not see raw buffers as they were made";
			}

			ASSERT_LE(allocated(), m_baseline + Slack) << "the counter lags a raw release, so it cannot judge the device";
		}

		[[nodiscard]] created create_resources(const bool withViews = false)
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			created made;
			rhi::error error{};
			for (std::uint32_t index = 0; index < ResourceCount; ++index)
			{
				const rhi::buffer_handle buffer = dev().create_buffer(
					rhi::buffer_desc{
						.size	   = BufferBytes,
						.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst,
						.memory	   = rhi::memory_usage::eGpuOnly,
						.debugName = "azoth.rhi.test.releasedBuffer",
					},
					error);
				EXPECT_TRUE(buffer.is_valid()) << describe(error);
				made.buffers.push_back(buffer);

				const rhi::texture_handle texture = dev().create_texture(
					rhi::texture_desc{
						.type	   = rhi::texture_type::eTex2D,
						.format	   = rhi::format::eRGBA8UNorm,
						.width	   = TextureDim,
						.height	   = TextureDim,
						.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst,
						.debugName = "azoth.rhi.test.releasedTexture",
					},
					error);
				EXPECT_TRUE(texture.is_valid()) << describe(error);
				made.textures.push_back(texture);

				if (withViews)
				{
					const rhi::texture_view_handle view = dev().create_texture_view(texture, rhi::texture_view_desc{}, error);
					EXPECT_TRUE(view.is_valid()) << describe(error);
					made.views.push_back(view);
				}
			}

			EXPECT_GE(allocated(), m_baseline + CreatedBytes) << "the counter did not see the device's resources as they were made";

			return made;
		}

		void destroy_resources(const created & made, const rhi::destroy_desc & desc)
		{
			rhi::error error{};
			for (const rhi::texture_view_handle view : made.views)
			{
				EXPECT_TRUE(dev().destroy(view, desc, &error)) << describe(error);
			}

			for (const rhi::texture_handle texture : made.textures)
			{
				EXPECT_TRUE(dev().destroy(texture, desc, &error)) << describe(error);
			}

			for (const rhi::buffer_handle buffer : made.buffers)
			{
				EXPECT_TRUE(dev().destroy(buffer, desc, &error)) << describe(error);
			}
		}

		[[nodiscard]] std::uint32_t destroys_until_released(const std::uint64_t held)
		{
			constexpr std::uint32_t destroyLimit = 2000;

			for (std::uint32_t destroys = 1; destroys <= destroyLimit; ++destroys)
			{
				{
					const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

					rhi::error error{};
					const rhi::buffer_handle nudge = dev().create_buffer(
						rhi::buffer_desc{
							.size	   = 16,
							.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage),
							.memory	   = rhi::memory_usage::eGpuOnly,
							.debugName = "azoth.rhi.test.laterDestroy",
						},
						error);
					EXPECT_TRUE(dev().destroy(nudge, {}, &error)) << describe(error);

					// A destroy drains only its own resource type. Each type waited on needs its own nudge.
					const rhi::texture_handle textureNudge = dev().create_texture(
						rhi::texture_desc{
							.type	   = rhi::texture_type::eTex2D,
							.format	   = rhi::format::eRGBA8UNorm,
							.width	   = 4,
							.height	   = 4,
							.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled),
							.debugName = "azoth.rhi.test.laterTextureDestroy",
						},
						error);
					EXPECT_TRUE(dev().destroy(textureNudge, {}, &error)) << describe(error);
				}

				if (allocated() <= held + Slack)
				{
					return destroys;
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}

			return 0;
		}

		[[nodiscard]] std::uint32_t collects_until_released(const std::uint64_t held, const rhi::timeline_handle timeline, const std::uint64_t value)
		{
			constexpr std::uint32_t collectLimit = 2000;

			for (std::uint32_t collects = 1; collects <= collectLimit; ++collects)
			{
				rhi::error error{};
				EXPECT_TRUE(dev().collect_garbage(timeline, value, error)) << describe(error);

				if (allocated() <= held + Slack)
				{
					return collects;
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}

			return 0;
		}

		[[nodiscard]] std::uint64_t baseline() const AZO_NOEXCEPT
		{
			return m_baseline;
		}

		[[nodiscard]] MTL::Device * native() const AZO_NOEXCEPT
		{
			return m_native;
		}

		[[nodiscard]] bool has_pending_releases() const AZO_NOEXCEPT
		{
			const rhi::deferred_release_api * const deferred = rhi::detail_rhi::facade_builder::blocks_of(dev())->device().deferredRelease;

			return deferred != nullptr && deferred->hasPendingReleases(rhi::detail_rhi::facade_builder::impl_of(dev()));
		}

		[[nodiscard]] bool is_validated() const AZO_NOEXCEPT
		{
			void * const impl = rhi::detail_rhi::facade_builder::impl_of(dev());

			return rhi::detail_rhi::native_impl_of(impl) != impl;
		}

		void hold_a_list_in_flight(held_work & held, const rhi::queue_type type = rhi::queue_type::eGraphics)
		{
			rhi::error error{};
			held.gate = dev().create_timeline(rhi::timeline_desc{}, error);
			ASSERT_TRUE(held.gate.is_valid()) << describe(error);

			held.queue = dev().get_queue(type, 0, error);
			ASSERT_TRUE(held.queue.is_valid()) << describe(error);
			held.pool = dev().create_command_pool(rhi::command_pool_desc{ .queueType = type }, error);
			ASSERT_TRUE(held.pool.is_valid()) << describe(error);
			held.list = held.pool.allocate("azoth.rhi.test.heldInFlight", error);
			ASSERT_TRUE(held.list.is_valid()) << describe(error);
			ASSERT_TRUE(held.list.begin(error)) << describe(error);
			ASSERT_TRUE(held.list.end(error)) << describe(error);

			azo::array<const rhi::command_list *, 1> lists{ &held.list };
			const azo::array waits
			{
				rhi::timeline_point{
					.timeline = held.gate,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(held.queue.submit(
				rhi::submit_desc{
					.commandLists = lists,
					.waits		  = waits,
				},
				error))
				<< describe(error);
		}

		void complete(held_work & held)
		{
			rhi::error error{};
			EXPECT_TRUE(held.queue.signal(held.gate, 1, error)) << describe(error);
			EXPECT_TRUE(held.queue.wait_idle(error)) << describe(error);
		}

		[[nodiscard]] std::uint32_t submits_until_released(held_work & held, const std::uint64_t target)
		{
			constexpr std::uint32_t submitLimit = 2000;

			rhi::error error{};
			azo::array<const rhi::command_list *, 1> lists{ &held.list };
			std::uint32_t submits = 0;
			while (submits < submitLimit && allocated() > target)
			{
				EXPECT_TRUE(held.list.begin(error)) << describe(error);
				EXPECT_TRUE(held.list.end(error)) << describe(error);
				EXPECT_TRUE(held.queue.submit(rhi::submit_desc{ .commandLists = lists }, error)) << describe(error);
				EXPECT_TRUE(held.queue.wait_idle(error)) << describe(error);
				++submits;
			}

			return submits;
		}

		void fill_an_arena(arena_sets & sets)
		{
			rhi::error error{};
			const azo::array bindings
			{
				rhi::descriptor_binding{
					.binding = 0,
					.type	 = rhi::descriptor_type::eStorageBuffer,
					.count	 = 1,
					.stages	 = rhi::shader_stage::eCompute,
				},
			};
			sets.layout = dev().create_descriptor_set_layout(
				rhi::descriptor_set_layout_desc{
					.bindings  = bindings,
					.debugName = "azoth.rhi.test.heldSets",
				},
				error);
			ASSERT_TRUE(sets.layout.is_valid()) << describe(error);

			sets.arena = dev().create_descriptor_arena(
				rhi::descriptor_arena_desc{
					.maxSets		= ArenaSetCount,
					.maxDescriptors = ArenaSetCount,
				},
				error);
			ASSERT_TRUE(sets.arena.is_valid()) << describe(error);

			sets.before = allocated();
			{
				const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

				for (std::uint32_t index = 0; index < ArenaSetCount; ++index)
				{
					ASSERT_TRUE(sets.arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = sets.layout }, error).is_valid()) << describe(error);
				}
			}

			ASSERT_GE(allocated(), sets.before + ArenaSetsBytes) << "the counter did not see the sets' argument buffers as they were made";
		}

		void a_later_submit_releases()
		{
			held_work held;
			ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held));

			const std::uint64_t before = allocated();
			const created made		   = create_resources(true);
			destroy_resources(made, {});
			EXPECT_GE(allocated(), before + CreatedBytes) << "a destroy released resources while a list committed before it was still in flight";
			EXPECT_TRUE(has_pending_releases()) << "destroys held by a list in flight left the device reporting nothing pending";

			complete(held);

			const std::uint32_t submits = submits_until_released(held, before + Slack);
			EXPECT_LE(allocated(), before + Slack) << "the list completed and later submits still left the memory held";
			EXPECT_FALSE(has_pending_releases()) << "everything deferred was released and the device still reports releases pending";
			std::cout << backend_name() << ": released by later submit " << submits << " after the list completed\n";

			rhi::error error{};
			EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
		}

	private:
		MTL::Device * m_native	 = nullptr;
		std::uint64_t m_baseline = 0;
	};

	INSTANTIATE_TEST_SUITE_P(Local, memory_release_test, ::testing::ValuesIn(MetalBackendNames),
		[](const ::testing::TestParamInfo<const char *> & info)
		{
			return std::string(info.param);
		});

	class unvalidated_memory_release_test : public memory_release_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			rhi::device_desc desc = memory_release_test::make_device_desc();
			desc.validation		  = rhi::validation_mode::eOff;

			return desc;
		}
	};

	INSTANTIATE_TEST_SUITE_P(Local, unvalidated_memory_release_test, ::testing::ValuesIn(MetalBackendNames),
		[](const ::testing::TestParamInfo<const char *> & info)
		{
			return std::string(info.param);
		});

	TEST_P(memory_release_test, DestroyThenCollectReturnsTheMemory)
	{
		const created made = create_resources();
		destroy_resources(made, {});

		rhi::error error{};
		ASSERT_TRUE(dev().collect_garbage(error)) << describe(error);

		EXPECT_LE(allocated(), baseline() + Slack) << "destroyed buffers and textures still hold their memory after a collect";
	}

	TEST_P(memory_release_test, ADestroyedViewDoesNotPinItsTexture)
	{
		const created made = create_resources(true);
		destroy_resources(made, {});

		rhi::error error{};
		ASSERT_TRUE(dev().collect_garbage(error)) << describe(error);

		EXPECT_LE(allocated(), baseline() + Slack) << "a destroyed view kept its destroyed texture's memory after a collect";
	}

	TEST_P(memory_release_test, AnIdleDestroyReturnsTheMemoryWithoutACollect)
	{
		const created made = create_resources();
		destroy_resources(made, rhi::destroy_desc{ .policy = rhi::destroy_policy::eRequireAlreadyIdle });

		EXPECT_LE(allocated(), baseline() + Slack) << "a destroy the caller called idle waited for a collect it does not need";
	}

	TEST_P(memory_release_test, ADefaultDestroyReturnsTheMemoryWithoutACollect)
	{
		const created made = create_resources();
		destroy_resources(made, {});

		EXPECT_LE(allocated(), baseline() + Slack) << "a destroy with nothing in flight waited for a collect that never comes";
	}

	TEST_P(memory_release_test, ADestroyWithAListInFlightHoldsUntilTheListCompletes)
	{
		rhi::error error{};
		const rhi::timeline_handle gate = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(gate.is_valid()) << describe(error);

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(queue.is_valid()) << describe(error);
		rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(pool.is_valid()) << describe(error);
		rhi::command_list list = pool.allocate("azoth.rhi.test.heldInFlight", error);
		ASSERT_TRUE(list.is_valid()) << describe(error);
		ASSERT_TRUE(list.begin(error)) << describe(error);
		ASSERT_TRUE(list.end(error)) << describe(error);

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array waits
		{
			rhi::timeline_point{
				.timeline = gate,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(queue.submit(
			rhi::submit_desc{
				.commandLists = lists,
				.waits		  = waits,
			},
			error))
			<< describe(error);

		const std::uint64_t held = allocated();
		const created made		 = create_resources();
		destroy_resources(made, {});
		EXPECT_GE(allocated(), held + CreatedBytes) << "a destroy released resources while a list committed before it was still in flight";

		EXPECT_TRUE(queue.signal(gate, 1, error)) << describe(error);
		EXPECT_TRUE(queue.wait_idle(error)) << describe(error);

		const std::uint32_t destroys = destroys_until_released(held);
		EXPECT_NE(destroys, 0u) << "the list completed and later destroys still left the memory held";
		std::cout << backend_name() << ": released by later destroy " << destroys << " after the list completed\n";

		EXPECT_TRUE(dev().destroy(gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, ACollectReleasesEveryKindWithNoLaterDestroy)
	{
		rhi::error error{};
		const rhi::timeline_handle gate = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(gate.is_valid()) << describe(error);

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(queue.is_valid()) << describe(error);
		rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(pool.is_valid()) << describe(error);
		rhi::command_list list = pool.allocate("azoth.rhi.test.heldUntilCollect", error);
		ASSERT_TRUE(list.is_valid()) << describe(error);
		ASSERT_TRUE(list.begin(error)) << describe(error);
		ASSERT_TRUE(list.end(error)) << describe(error);

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array waits
		{
			rhi::timeline_point{
				.timeline = gate,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(queue.submit(
			rhi::submit_desc{
				.commandLists = lists,
				.waits		  = waits,
			},
			error))
			<< describe(error);

		const std::uint64_t held = allocated();
		const created made		 = create_resources(true);
		destroy_resources(made, {});

		ASSERT_TRUE(dev().collect_garbage(gate, 0, error)) << describe(error);
		EXPECT_GE(allocated(), held + CreatedBytes) << "a collect released resources while a list committed before their destroy was still in flight";

		EXPECT_TRUE(queue.signal(gate, 1, error)) << describe(error);
		EXPECT_TRUE(queue.wait_idle(error)) << describe(error);

		const std::uint32_t collects = collects_until_released(held, gate, 1);
		EXPECT_NE(collects, 0u) << "the list completed and a collect with no later destroy still left the memory held";
		std::cout << backend_name() << ": released by collect " << collects << " after the list completed\n";

		EXPECT_TRUE(dev().destroy(gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, ALaterSubmitReleasesWithNoDestroyAndNoCollect)
	{
		ASSERT_TRUE(is_validated()) << "the default device came back without the validation layer this case is meant to cross";
		a_later_submit_releases();
	}

	TEST_P(unvalidated_memory_release_test, ALaterSubmitReleasesWithNoDestroyAndNoCollect)
	{
		ASSERT_FALSE(is_validated()) << "a device asked for no validation came back wrapped";
		a_later_submit_releases();
	}

	TEST_P(memory_release_test, ADeferredDestroyHoldsUntilItsRetirePoint)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(timeline.is_valid()) << describe(error);

		const created made = create_resources();
		destroy_resources(made,
			rhi::destroy_desc{
				.policy = rhi::destroy_policy::eDeferUntilSafe,
				.safeAfter =
					rhi::retire_point{
						.timeline = timeline,
						.value	  = 2,
					},
			});

		ASSERT_TRUE(dev().collect_garbage(timeline, 1, error)) << describe(error);
		EXPECT_GE(allocated(), baseline() + CreatedBytes) << "a collect short of the retire point released resources the GPU may still read";

		ASSERT_TRUE(dev().collect_garbage(timeline, 2, error)) << describe(error);
		EXPECT_LE(allocated(), baseline() + Slack) << "a collect at the retire point left the memory held";

		EXPECT_TRUE(dev().destroy(timeline, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, AnArenaResetReturnsItsArgumentBuffers)
	{
		if (caps().bindingTier < rhi::binding_tier::eUnbounded)
		{
			GTEST_SKIP() << "a set has an argument buffer only at the unbounded binding tier";
		}

		constexpr std::uint32_t setCount   = 4096;
		constexpr std::uint64_t setsBytes  = std::uint64_t{ 512 } << 10u;
		constexpr std::uint64_t arenaSlack = std::uint64_t{ 128 } << 10u;

		rhi::error error{};
		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.count	 = 1,
				.stages	 = rhi::shader_stage::eCompute,
			},
		};
		const rhi::descriptor_set_layout_handle layout = dev().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.releasedSets",
			},
			error);
		ASSERT_TRUE(layout.is_valid()) << describe(error);

		rhi::descriptor_arena arena = dev().create_descriptor_arena(
			rhi::descriptor_arena_desc{
				.maxSets		= setCount,
				.maxDescriptors = setCount,
			},
			error);
		ASSERT_TRUE(arena.is_valid()) << describe(error);

		const std::uint64_t before = allocated();

		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			for (std::uint32_t index = 0; index < setCount; ++index)
			{
				ASSERT_TRUE(arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = layout }, error).is_valid()) << describe(error);
			}
		}

		ASSERT_GE(allocated(), before + setsBytes) << "the counter did not see the sets' argument buffers as they were made";

		ASSERT_TRUE(arena.reset(rhi::retire_point{}, error)) << describe(error);
		EXPECT_LE(allocated(), before + arenaSlack) << "an arena reset left its sets' argument buffers allocated";

		EXPECT_TRUE(dev().destroy(layout, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, AnIdleDestroyReleasesAtOnceWithAListInFlight)
	{
		held_work held;
		ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held));

		const std::uint64_t before = allocated();
		const created made		   = create_resources();
		destroy_resources(made, rhi::destroy_desc{ .policy = rhi::destroy_policy::eRequireAlreadyIdle });
		EXPECT_LE(allocated(), before + Slack) << "a destroy the caller called idle waited on a list that never used the resources";

		complete(held);

		rhi::error error{};
		EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, APlainCollectReleasesWhatAListInFlightStillHolds)
	{
		held_work held;
		ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held));

		const std::uint64_t before = allocated();
		const created made		   = create_resources(true);
		destroy_resources(made, {});
		EXPECT_GE(allocated(), before + CreatedBytes) << "a destroy released resources while a list committed before it was still in flight";

		rhi::error error{};
		ASSERT_TRUE(dev().collect_garbage(error)) << describe(error);
		EXPECT_LE(allocated(), before + Slack) << "a collect the caller made safe left pending resources held";

		complete(held);
		EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, ACollectOnAnotherTimelineLeavesARetirePointHeld)
	{
		rhi::error error{};
		const rhi::timeline_handle retiring = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(retiring.is_valid()) << describe(error);
		const rhi::timeline_handle other = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(other.is_valid()) << describe(error);

		const created made = create_resources();
		destroy_resources(made,
			rhi::destroy_desc{
				.policy = rhi::destroy_policy::eDeferUntilSafe,
				.safeAfter =
					rhi::retire_point{
						.timeline = retiring,
						.value	  = 2,
					},
			});

		ASSERT_TRUE(dev().collect_garbage(other, 1000, error)) << describe(error);
		EXPECT_GE(allocated(), baseline() + CreatedBytes) << "a collect on one timeline released resources retired on another";

		ASSERT_TRUE(dev().collect_garbage(retiring, 2, error)) << describe(error);
		EXPECT_LE(allocated(), baseline() + Slack) << "a collect at the retire point left the memory held";

		EXPECT_TRUE(dev().destroy(other, {}, &error)) << describe(error);
		EXPECT_TRUE(dev().destroy(retiring, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, ADestroyHeldByComputeOrCopyWorkHoldsUntilThatWorkCompletes)
	{
		std::uint32_t queuesTried = 0;
		for (const rhi::queue_type type : { rhi::queue_type::eCompute, rhi::queue_type::eCopy })
		{
			if (rhi::queue_count_for_type(caps(), type) == 0)
			{
				continue;
			}

			++queuesTried;

			held_work held;
			ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held, type));

			const std::uint64_t before = allocated();
			const created made		   = create_resources();
			destroy_resources(made, {});
			EXPECT_GE(allocated(), before + CreatedBytes)
				<< "a destroy released resources while a list on queue type " << static_cast<int>(std::to_underlying(type)) << " was still in flight";

			complete(held);

			const std::uint32_t destroys = destroys_until_released(before);
			EXPECT_NE(destroys, 0u) << "the list completed and later destroys still left the memory held";

			rhi::error error{};
			EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
		}

		if (queuesTried == 0)
		{
			GTEST_SKIP() << backend_name() << " gave neither a compute nor a copy queue";
		}
	}

	TEST_P(memory_release_test, AnArenaResetWithAListInFlightHoldsUntilTheListCompletes)
	{
		if (caps().bindingTier < rhi::binding_tier::eUnbounded)
		{
			GTEST_SKIP() << "a set has an argument buffer only at the unbounded binding tier";
		}

		held_work held;
		ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held));

		arena_sets sets;
		ASSERT_NO_FATAL_FAILURE(fill_an_arena(sets));

		rhi::error error{};
		ASSERT_TRUE(sets.arena.reset(rhi::retire_point{}, error)) << describe(error);
		EXPECT_GE(allocated(), sets.before + ArenaSetsBytes) << "an arena reset released its sets while a list committed before it was still in flight";

		complete(held);

		const std::uint32_t submits = submits_until_released(held, sets.before + ArenaSlack);
		EXPECT_LE(allocated(), sets.before + ArenaSlack) << "the list completed and later submits still left the sets' argument buffers held";
		EXPECT_FALSE(has_pending_releases()) << "every set was released and the device still reports releases pending";
		std::cout << backend_name() << ": arena sets released by later submit " << submits << " after the list completed\n";

		EXPECT_TRUE(dev().destroy(sets.layout, {}, &error)) << describe(error);
		EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, AnArenaResetHoldsUntilItsRetirePoint)
	{
		if (caps().bindingTier < rhi::binding_tier::eUnbounded)
		{
			GTEST_SKIP() << "a set has an argument buffer only at the unbounded binding tier";
		}

		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(timeline.is_valid()) << describe(error);

		arena_sets sets;
		ASSERT_NO_FATAL_FAILURE(fill_an_arena(sets));

		ASSERT_TRUE(sets.arena.reset(
			rhi::retire_point{
				.timeline = timeline,
				.value	  = 2,
			},
			error))
			<< describe(error);
		EXPECT_GE(allocated(), sets.before + ArenaSetsBytes) << "an arena reset released sets ahead of the retire point it was given";

		ASSERT_TRUE(dev().collect_garbage(timeline, 1, error)) << describe(error);
		EXPECT_GE(allocated(), sets.before + ArenaSetsBytes) << "a collect short of the retire point released an arena's sets";

		ASSERT_TRUE(dev().collect_garbage(timeline, 2, error)) << describe(error);
		EXPECT_LE(allocated(), sets.before + ArenaSlack) << "a collect at the retire point left the arena's sets held";

		EXPECT_TRUE(dev().destroy(sets.layout, {}, &error)) << describe(error);
		EXPECT_TRUE(dev().destroy(timeline, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, PlacedResourcesDestroyedWithAListInFlightReturnTheirHeap)
	{
		if (!caps().supportsPlacedResources)
		{
			GTEST_SKIP() << backend_name() << " places no resources";
		}

		held_work held;
		ASSERT_NO_FATAL_FAILURE(hold_a_list_in_flight(held));

		const std::uint64_t before = allocated();

		rhi::error error{};
		rhi::heap_handle heap{};
		rhi::buffer_handle buffer{};
		rhi::texture_handle texture{};
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			heap = dev().create_heap(
				rhi::heap_desc{
					.size	   = HeapBytes,
					.debugName = "azoth.rhi.test.placedHeap",
				},
				error);
			ASSERT_TRUE(heap.is_valid()) << describe(error);

			buffer = dev().create_placed_buffer(
				rhi::placed_buffer_desc{
					.buffer =
						rhi::buffer_desc{
							.size	   = BufferBytes,
							.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst,
							.memory	   = rhi::memory_usage::eGpuOnly,
							.debugName = "azoth.rhi.test.placedBuffer",
						},
					.heap	= heap,
					.offset = 0,
				},
				error);
			ASSERT_TRUE(buffer.is_valid()) << describe(error);

			texture = dev().create_placed_texture(
				rhi::placed_texture_desc{
					.texture =
						rhi::texture_desc{
							.type	   = rhi::texture_type::eTex2D,
							.format	   = rhi::format::eRGBA8UNorm,
							.width	   = TextureDim,
							.height	   = TextureDim,
							.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst,
							.debugName = "azoth.rhi.test.placedTexture",
						},
					.heap	= heap,
					.offset = HeapBytes / 2,
				},
				error);
			ASSERT_TRUE(texture.is_valid()) << describe(error);
		}

		ASSERT_GE(allocated(), before + HeapBytes) << "the counter did not see the heap as it was made";

		EXPECT_TRUE(dev().destroy(texture, {}, &error)) << describe(error);
		EXPECT_TRUE(dev().destroy(buffer, {}, &error)) << describe(error);
		EXPECT_TRUE(dev().destroy(heap, {}, &error)) << describe(error);
		EXPECT_GE(allocated(), before + HeapBytes) << "a destroy released placed resources while a list committed before it was still in flight";

		complete(held);

		const std::uint32_t submits = submits_until_released(held, before + Slack);
		EXPECT_LE(allocated(), before + Slack) << "the list completed and the placed resources still pin their heap";
		std::cout << backend_name() << ": placed resources released by later submit " << submits << " after the list completed\n";

		EXPECT_TRUE(dev().destroy(held.gate, {}, &error)) << describe(error);
	}

	TEST_P(memory_release_test, AnAdoptedBufferDestroyedIsNoLongerHeldByTheDevice)
	{
		rhi::error error{};
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			const NS::SharedPtr<MTL::Buffer> raw = NS::TransferPtr(native()->newBuffer(BufferBytes, MTL::ResourceStorageModePrivate));
			ASSERT_NE(raw.get(), nullptr);
			ASSERT_GE(allocated(), baseline() + BufferBytes) << "the counter did not see the raw buffer as it was made";

			const rhi::adopted_buffer_desc adopted
			{
				.desc =
					rhi::buffer_desc{
						.size	= BufferBytes,
						.usage	= rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage),
						.memory = rhi::memory_usage::eGpuOnly,
					},
			};

			rhi::buffer_handle handle{};
	#ifdef AZOTH_RHI_BACKEND_METAL
			if (backend_name() == "metal")
			{
				handle = dev().adopt_buffer(rhi::native_buffer<rhi::metal_api>{ .buffer = raw.get() }, adopted, error);
			}
	#endif
	#ifdef AZOTH_RHI_BACKEND_METAL4
			if (backend_name() == "metal4")
			{
				handle = dev().adopt_buffer(rhi::native_buffer<rhi::metal4_api>{ .buffer = raw.get() }, adopted, error);
			}
	#endif
			ASSERT_TRUE(handle.is_valid()) << describe(error);

			EXPECT_TRUE(dev().destroy(handle, {}, &error)) << describe(error);
		}

		EXPECT_LE(allocated(), baseline() + Slack) << "the device still holds an adopted buffer it was told to destroy";
	}

	TEST_P(memory_release_test, AnImportedTextureDestroyedIsNoLongerHeldByTheDevice)
	{
		constexpr std::uint32_t sharedDim	= 2048;
		constexpr std::uint64_t sharedBytes = std::uint64_t{ sharedDim } * sharedDim * 4u;

		const rhi::texture_desc shared
		{
			.type				   = rhi::texture_type::eTex2D,
			.format				   = rhi::format::eRGBA8UNorm,
			.width				   = sharedDim,
			.height				   = sharedDim,
			.usage				   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst,
			.debugName			   = "azoth.rhi.test.sharedTexture",
			.exportableHandleTypes = rhi::external_handle_type::eMtlSharedTexture,
		};

		rhi::error error{};
		{
			const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

			const rhi::texture_handle exported = dev().create_texture(shared, error);
			ASSERT_TRUE(exported.is_valid()) << describe(error);
			ASSERT_GE(allocated(), baseline() + sharedBytes) << "the counter did not see the shared texture as it was made";

			rhi::external_handle handle{};
			ASSERT_TRUE(dev().export_texture(exported, rhi::external_handle_type::eMtlSharedTexture, handle, error)) << describe(error);

			const rhi::texture_handle imported = dev().import_texture(
				rhi::external_texture_import_desc{
					.handle = handle,
					.desc	= shared,
				},
				error);
			ASSERT_TRUE(imported.is_valid()) << describe(error);

			EXPECT_TRUE(dev().destroy(imported, {}, &error)) << describe(error);
			EXPECT_TRUE(dev().destroy(exported, {}, &error)) << describe(error);
			EXPECT_TRUE(dev().close_exported_handle(handle, error)) << describe(error);
		}

		EXPECT_LE(allocated(), baseline() + Slack) << "the device still holds a shared texture after its import and its source were destroyed";
	}

	struct ledger_slot final
	{
		NS::SharedPtr<MTL::Buffer> buffer;
		azo::rhi::metal_common::admission admitted{};
	};

	struct ledger_slot_tag;

	using ledger_table = rhi::slot_map<ledger_slot_tag, ledger_slot>;

	struct refusing_table final
	{
		[[nodiscard]] static ledger_table::handle_type store(const ledger_slot & /*slot*/) AZO_NOEXCEPT
		{
			return {};
		}

		[[nodiscard]] static ledger_slot * resolve(ledger_table::handle_type /*handle*/, bool /*validate*/) AZO_NOEXCEPT
		{
			return nullptr;
		}
	};

	TEST_P(memory_release_test, ARefusedStoreLeavesNothingInTheResidencySet)
	{
		namespace common = azo::rhi::metal_common;

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		const NS::SharedPtr<MTL::ResidencySetDescriptor> descriptor = NS::TransferPtr(MTL::ResidencySetDescriptor::alloc()->init());
		NS::Error * refusal											= nullptr;
		const NS::SharedPtr<MTL::ResidencySet> set					= NS::TransferPtr(native()->newResidencySet(descriptor.get(), &refusal));
		ASSERT_NE(set.get(), nullptr) << backend_name() << " made no residency set to judge the ledger by";

		common::residency_ledger ledger;
		ledger.bind(set.get());

		const NS::SharedPtr<MTL::Buffer> buffer = NS::TransferPtr(native()->newBuffer(16, MTL::ResourceStorageModePrivate));
		ASSERT_NE(buffer.get(), nullptr);

		refusing_table table;
		const ledger_table::handle_type handle = ledger.store_admitted(table, ledger_slot{ .buffer = buffer }, buffer.get());
		ASSERT_FALSE(handle.is_valid());

		EXPECT_FALSE(set->containsAllocation(buffer.get())) << "a slot the table refused left its allocation in the residency set";
		EXPECT_EQ(set->allocationCount(), 0u);
	}

	TEST_P(memory_release_test, OnlyAnAdmittedAllocationLeavesTheResidencySet)
	{
		namespace common = azo::rhi::metal_common;

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		const NS::SharedPtr<MTL::ResidencySetDescriptor> descriptor = NS::TransferPtr(MTL::ResidencySetDescriptor::alloc()->init());
		NS::Error * refusal											= nullptr;
		const NS::SharedPtr<MTL::ResidencySet> set					= NS::TransferPtr(native()->newResidencySet(descriptor.get(), &refusal));
		ASSERT_NE(set.get(), nullptr) << backend_name() << " made no residency set to judge the ledger by";

		common::residency_ledger ledger;
		ledger.bind(set.get());

		NS::SharedPtr<MTL::Buffer> admitted = NS::TransferPtr(native()->newBuffer(16, MTL::ResourceStorageModePrivate));
		NS::SharedPtr<MTL::Buffer> deferred = NS::TransferPtr(native()->newBuffer(16, MTL::ResourceStorageModePrivate));
		NS::SharedPtr<MTL::Buffer> placed	= NS::TransferPtr(native()->newBuffer(16, MTL::ResourceStorageModePrivate));
		ASSERT_NE(admitted.get(), nullptr);
		ASSERT_NE(deferred.get(), nullptr);
		ASSERT_NE(placed.get(), nullptr);

		const MTL::Buffer * const admittedRaw = admitted.get();
		const MTL::Buffer * const deferredRaw = deferred.get();

		ledger_table table;
		const ledger_table::handle_type first  = ledger.store_admitted(table, ledger_slot{ .buffer = admitted }, admittedRaw);
		const ledger_table::handle_type second = ledger.store_admitted(table, ledger_slot{ .buffer = deferred }, deferredRaw);
		ASSERT_TRUE(first.is_valid());
		ASSERT_TRUE(second.is_valid());
		ASSERT_TRUE(set->containsAllocation(admittedRaw)) << "an admitted allocation never joined the set";
		ASSERT_EQ(set->allocationCount(), 2u);

		ledger.release(placed, common::admission{});
		EXPECT_EQ(placed.get(), nullptr) << "a release kept a payload the ledger never admitted";
		EXPECT_EQ(set->allocationCount(), 2u) << "releasing a payload the ledger never admitted changed the set";

		const NS::SharedPtr<MTL::Buffer> keptAlive = admitted;
		ledger.release(admitted, table.resolve(first, true)->admitted);
		EXPECT_FALSE(set->containsAllocation(admittedRaw)) << "a released allocation the ledger admitted stayed in the set";

		const NS::SharedPtr<MTL::Buffer> alsoKeptAlive = deferred;
		ledger.defer(deferred, table.resolve(second, true)->admitted, rhi::retire_point{}, common::commit_stamp{});
		EXPECT_TRUE(set->containsAllocation(deferredRaw)) << "a deferred allocation left the set before its release";
		EXPECT_EQ(ledger.release_if(common::completed_before(common::commit_stamp{})), 1u);
		EXPECT_FALSE(set->containsAllocation(deferredRaw)) << "a drained allocation the ledger admitted stayed in the set";
		EXPECT_EQ(set->allocationCount(), 0u);
	}

	TEST(residency_ledger_test, ADrainReleasesOnlyTheEntriesItsStampCovers)
	{
		namespace common = azo::rhi::metal_common;

		constexpr long queued = 3;

		common::residency_ledger ledger;
		const std::shared_ptr<int> witness = std::make_shared<int>(0);
		for (long index = 0; index < queued; ++index)
		{
			std::shared_ptr<int> payload = witness;
			ledger.defer(payload, common::admission{}, rhi::retire_point{}, common::commit_stamp{ static_cast<std::uint64_t>(index) + 1 });
		}

		ASSERT_EQ(witness.use_count(), queued + 1);

		EXPECT_EQ(ledger.release_if(common::completed_before(common::commit_stamp{})), 0u) << "a drain released entries no commit had reached";
		EXPECT_EQ(ledger.pending(), static_cast<std::size_t>(queued));
		EXPECT_EQ(witness.use_count(), queued + 1) << "a drain that covered nothing dropped a queued payload";

		EXPECT_EQ(ledger.release_if(common::completed_before(common::commit_stamp{ 2 })), 2u) << "a drain did not release exactly the entries its stamp covers";
		EXPECT_EQ(ledger.pending(), 1u);
		EXPECT_EQ(witness.use_count(), 2) << "a drain dropped the entry its stamp does not cover";

		EXPECT_EQ(ledger.release_if(common::completed_before(common::commit_stamp{ 3 })), 1u)
			<< "the next drain did not release what the earlier one left queued";
		EXPECT_EQ(ledger.pending(), 0u);
		EXPECT_EQ(witness.use_count(), 1) << "a released entry kept its payload";
	}

} // namespace

#endif

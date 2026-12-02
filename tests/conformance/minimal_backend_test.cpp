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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "fixtures/minimal_backend.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace rhi	  = azo::rhi;
namespace test	  = azo::rhi::test;
namespace minimal = azo::rhi::test::minimal;

namespace
{

	[[nodiscard]] rhi::backend_selection selection(rhi::result<void> (*registerInto)(rhi::graphics_api_registry &) AZO_NOEXCEPT, const char * name)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = name,
				.includeAvailable = false,
			},
		};
		EXPECT_TRUE(test::ok(backends.add(rhi::backend_entry{
			.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimal"),
			.canonicalName = "azoth.rhi.test.minimal",
			.displayName   = "Minimal fixture",
			.Register	   = registerInto,
		})));

		return backends;
	}

	TEST(MinimalBackend, TheRequiredBlocksComeToSeventySixEntries)
	{
		EXPECT_EQ(minimal::headless_entry_count(), 76u);

		EXPECT_EQ(minimal::presenting_entry_count(), 90u);
	}

	TEST(MinimalBackend, MinimalBackendFixture)
	{
		rhi::backend_selection backends = selection(&minimal::register_headless, "minimal");

		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .requireSwapchain = false });
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		rhi::command_pool pool = device.create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("minimal.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		EXPECT_TRUE(list.set_viewport(
			rhi::viewport{
				.width	= 64.0f,
				.height = 64.0f,
			},
			error));
		EXPECT_TRUE(list.draw(3, 1, 0, 0, error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = device.create_timeline(rhi::timeline_desc{}, error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = timeline,
				.value	  = 1,
			},
		};
		EXPECT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = lists,
									 .signals	   = signals,
								 },
								 error),
			error));
		EXPECT_TRUE(test::ok(queue.wait(timeline, 1, std::numeric_limits<std::uint64_t>::max(), error), error));
	}

	TEST(MinimalBackend, EveryDeclinedCapabilityReportsItselfRatherThanFailingSomewhereElse)
	{
		rhi::backend_selection backends				= selection(&minimal::register_headless, "minimal");
		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .requireSwapchain = false });
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		AZO_DISCARD(device.create_swapchain(rhi::swapchain_desc{}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "declining present_api did not read as a declined capability";

		AZO_DISCARD(device.create_heap(rhi::heap_desc{}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "placed_memory_api";

		AZO_DISCARD(device.create_query_pool(rhi::query_pool_desc{}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "query_api";

		AZO_DISCARD(device.create_pipeline_cache(rhi::pipeline_cache_desc{}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "pipeline_cache_api";

		AZO_DISCARD(device.create_ray_tracing_pipeline(rhi::ray_tracing_pipeline_desc{}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "ray_tracing_api";

		rhi::memory_budget_info budget{};
		EXPECT_FALSE(device.query_memory_budget(rhi::heap_type::eGpuLocal, budget, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "residency_api";

		rhi::command_pool pool = device.create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("minimal.declined", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		EXPECT_FALSE(list.alias_barriers({}, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "aliasing_command_api";

		EXPECT_FALSE(list.draw_indirect(rhi::buffer_handle{}, 0, 1, 0, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "indirect_api";

		EXPECT_FALSE(list.begin_query(rhi::query_pool_handle{}, 0, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "query_command_api";

		EXPECT_FALSE(list.trace_rays(rhi::shader_binding_table_desc{}, 1, 1, 1, error));
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "ray_tracing_command_api";
	}

	TEST(MinimalBackend, PresentingFixture)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "minimalPresenting",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add(rhi::backend_entry{
			.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimalPresenting"),
			.canonicalName = "azoth.rhi.test.minimalPresenting",
			.displayName   = "Minimal presenting fixture",
			.Register	   = &minimal::register_presenting,
		})));

		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{});
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		rhi::swapchain swapchain = device.create_swapchain(
			rhi::swapchain_desc{
				.width	= 64,
				.height = 64,
			},
			error);
		ASSERT_TRUE(test::ok(swapchain.is_valid(), error)) << "publishing present_api did not make swapchains reachable";

		EXPECT_EQ(swapchain.get_width(), 64u);
		EXPECT_EQ(swapchain.get_image_count(), 2u);

		const rhi::acquire_result acquired = swapchain.acquire_next_image(std::numeric_limits<std::uint64_t>::max(), error);
		ASSERT_EQ(acquired.status, rhi::swapchain_status::eOk);

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::present_result presented = swapchain.present(queue, acquired.imageIndex, rhi::binary_semaphore_handle{}, error);
		EXPECT_EQ(presented.status, rhi::swapchain_status::eOk) << "the eight block fixture did not present";
	}

	TEST(MinimalBackend, AFrameNotAPresent)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "minimalPresenting",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add(rhi::backend_entry{
			.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimalPresenting"),
			.canonicalName = "azoth.rhi.test.minimalPresenting",
			.displayName   = "Minimal presenting fixture",
			.Register	   = &minimal::register_presenting,
		})));

		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{});
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		rhi::swapchain swapchain = device.create_swapchain(
			rhi::swapchain_desc{
				.width	= 64,
				.height = 64,
			},
			error);
		ASSERT_TRUE(test::ok(swapchain.is_valid(), error));

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = device.create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		for (int frame = 0; frame < 2; ++frame)
		{
			SCOPED_TRACE(frame == 0 ? "first frame" : "after a resize");

			const rhi::acquire_result acquired = swapchain.acquire_next_image(std::numeric_limits<std::uint64_t>::max(), error);
			ASSERT_EQ(acquired.status, rhi::swapchain_status::eOk);

			const rhi::texture_handle backBuffer = swapchain.get_back_buffer(acquired.imageIndex);
			const rhi::texture_view_handle view	 = swapchain.get_back_buffer_view(acquired.imageIndex);
			ASSERT_TRUE(backBuffer.is_valid()) << "the swapchain handed out no back buffer to render into";
			ASSERT_TRUE(view.is_valid()) << "the swapchain handed out no view of its back buffer";

			rhi::command_list list = pool.allocate("azoth.rhi.test.frame", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			ASSERT_TRUE(test::ok(list.begin(error), error));

			const azo::array toAttachment
			{
				rhi::texture_barrier{
					.texture = backBuffer,
					.before	 = {},
					.after	 = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.range = test::samples::whole_color_range(),
				},
			};
			EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toAttachment }, error), error))
				<< "barriering the acquired back buffer was refused";

			const azo::array colors
			{
				rhi::rendering_attachment{
					.view  = view,
					.state = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.load  = rhi::load_op::eClear,
					.store = rhi::store_op::eStore,
				},
			};
			EXPECT_TRUE(test::ok(list.begin_rendering(
									 rhi::begin_rendering_desc{
										 .colors = colors,
										 .width	 = 64,
										 .height = 64,
									 },
									 error),
				error))
				<< "opening a rendering scope against the back buffer's view was refused";
			EXPECT_TRUE(test::ok(list.end_rendering(error), error));

			const azo::array toPresent
			{
				rhi::texture_barrier{
					.texture = backBuffer,
					.before	 = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.after = { .use = rhi::resource_use::ePresent },
					.range = test::samples::whole_color_range(),
				},
			};
			EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toPresent }, error), error));

			EXPECT_TRUE(test::ok(list.end(error), error));

			const rhi::present_result presented = swapchain.present(queue, acquired.imageIndex, rhi::binary_semaphore_handle{}, error);
			EXPECT_EQ(presented.status, rhi::swapchain_status::eOk) << "the frame recorded but did not present";

			if (frame == 0)
			{
				ASSERT_TRUE(test::ok(swapchain.resize(128, 128, error), error)) << "the swapchain refused to resize between frames";
				EXPECT_EQ(swapchain.get_width(), 128u);
			}
		}
	}

	TEST(MinimalBackend, HandleVendingRegisters)
	{
		if constexpr (!test::ValidatesHandles)
		{
			GTEST_SKIP() << "handle liveness is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;
		}

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "minimalPresenting",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add(rhi::backend_entry{
			.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimalPresenting"),
			.canonicalName = "azoth.rhi.test.minimalPresenting",
			.displayName   = "Minimal presenting fixture",
			.Register	   = &minimal::register_presenting,
		})));

		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{});
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		rhi::swapchain swapchain = device.create_swapchain(
			rhi::swapchain_desc{
				.width	= 64,
				.height = 64,
			},
			error);
		ASSERT_TRUE(test::ok(swapchain.is_valid(), error));

		const rhi::acquire_result acquired = swapchain.acquire_next_image(std::numeric_limits<std::uint64_t>::max(), error);
		ASSERT_EQ(acquired.status, rhi::swapchain_status::eOk);

		const rhi::texture_handle backBuffer = swapchain.get_back_buffer(acquired.imageIndex);
		ASSERT_TRUE(backBuffer.is_valid()) << "the presenting fixture vended no back buffer to barrier";

		rhi::command_pool pool = device.create_command_pool(rhi::command_pool_desc{}, error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.backBuffer", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		const azo::array intoColorTarget
		{
			rhi::texture_barrier{
				.texture = backBuffer,
				.before	 = {},
				.after	 = { .use = rhi::resource_use::eColorTarget },
			},
		};

		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = intoColorTarget }, error), error))
			<< "a barrier naming a back buffer this swapchain vended was refused";

		const rhi::texture_view_handle view = swapchain.get_back_buffer_view(acquired.imageIndex);
		ASSERT_TRUE(view.is_valid());

		const azo::array attachments{ rhi::rendering_attachment{ .view = view } };
		EXPECT_TRUE(test::ok(list.begin_rendering(
								 rhi::begin_rendering_desc{
									 .colors = attachments,
									 .width	 = 64,
									 .height = 64,
								 },
								 error),
			error))
			<< "a rendering scope naming a back buffer view was refused";

		AZO_DISCARD(list.end_rendering(error));
		AZO_DISCARD(list.end(error));
	}

	TEST(MinimalBackend, ABackBufferViewCarriesTheSwapchainFormatIntoTheAttachmentCheck)
	{
		const auto openAScope = [](const rhi::validation_mode validation)
		{
			rhi::backend_selection backends
			{
				rhi::backend_preference{
					.requested		  = "minimalPresenting",
					.includeAvailable = false,
				},
			};
			EXPECT_TRUE(test::ok(backends.add(rhi::backend_entry{
				.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimalPresenting"),
				.canonicalName = "azoth.rhi.test.minimalPresenting",
				.displayName   = "Minimal presenting fixture",
				.Register	   = &minimal::register_presenting,
			})));

			const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .validation = validation });
			EXPECT_TRUE(test::ok(owner));
			if (!owner)
			{
				return false;
			}

			rhi::device device = owner.value().get();
			rhi::error error{};

			rhi::swapchain swapchain = device.create_swapchain(
				rhi::swapchain_desc{
					.width	= 64,
					.height = 64,
				},
				error);
			EXPECT_TRUE(test::ok(swapchain.is_valid(), error));

			const rhi::acquire_result acquired = swapchain.acquire_next_image(std::numeric_limits<std::uint64_t>::max(), error);
			EXPECT_EQ(acquired.status, rhi::swapchain_status::eOk);

			const rhi::texture_view_handle view = swapchain.get_back_buffer_view(acquired.imageIndex);
			EXPECT_TRUE(view.is_valid());

			rhi::command_pool pool = device.create_command_pool(rhi::command_pool_desc{}, error);
			EXPECT_TRUE(test::ok(pool.is_valid(), error));
			rhi::command_list list = pool.allocate("azoth.rhi.test.backBufferFormat", error);
			EXPECT_TRUE(test::ok(list.is_valid(), error));
			EXPECT_TRUE(test::ok(list.begin(error), error));

			const azo::array attachments{ rhi::rendering_attachment{ .view = view } };
			const bool opened = list.begin_rendering(
				rhi::begin_rendering_desc{
					.colors = attachments,
					.width	= 64,
					.height = 64,
				},
				error);
			if (opened)
			{
				AZO_DISCARD(list.end_rendering(error));
			}

			AZO_DISCARD(list.end(error));
			return opened;
		};

		EXPECT_TRUE(openAScope(rhi::validation_mode::eReleaseLight))
			<< "the fixture itself refused a rendering scope, so the developer-mode refusal below would prove nothing";

		EXPECT_FALSE(openAScope(rhi::validation_mode::eDeveloper))
			<< "the fixture advertises no color attachment support at all, so the format the swapchain vended never reached the check";
	}

	TEST(MinimalBackend, EveryCategoricalCapabilityComesOffTheBlocksRatherThanAField)
	{
		rhi::backend_selection headless			   = selection(&minimal::register_headless, "minimal");
		const rhi::result<rhi::unique_device> bare = headless.create_device(rhi::device_desc{ .requireSwapchain = false });
		ASSERT_TRUE(test::ok(bare));

		const rhi::device_caps & declined = bare.value().get().get_caps();

		EXPECT_FALSE(declined.supportsSurfaces) << "present_api";
		EXPECT_FALSE(declined.supportsPlacedResources) << "placed_memory_api";
		EXPECT_FALSE(declined.supportsPipelineCache) << "pipeline_cache_api";
		EXPECT_FALSE(declined.supportsMemoryBudget) << "residency_api";
		EXPECT_FALSE(declined.supportsResourceAdoption) << "adoption_api";
		EXPECT_FALSE(declined.supportsRayTracing) << "ray_tracing_api and ray_tracing_command_api";
		EXPECT_FALSE(declined.supportsTimestampQueries) << "query_api and query_command_api";
		EXPECT_FALSE(declined.supportsMultiDrawIndirect) << "indirect_api";
		EXPECT_FALSE(declined.supportsIndirectCount) << "indirect_count_api";
		EXPECT_EQ(declined.sparseTier, rhi::sparse_tier::eNone) << "sparse_api";

		rhi::backend_selection presenting
		{
			rhi::backend_preference{
				.requested		  = "minimalPresenting",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(presenting.add(rhi::backend_entry{
			.id			   = rhi::make_graphics_api_id("azoth.rhi.test.minimalPresenting"),
			.canonicalName = "azoth.rhi.test.minimalPresenting",
			.displayName   = "Minimal presenting fixture",
			.Register	   = &minimal::register_presenting,
		})));

		const rhi::result<rhi::unique_device> withSurfaces = presenting.create_device(rhi::device_desc{});
		ASSERT_TRUE(test::ok(withSurfaces));

		const rhi::device_caps & provided = withSurfaces.value().get().get_caps();
		EXPECT_TRUE(provided.supportsSurfaces) << "publishing present_api did not turn the answer true";

		EXPECT_FALSE(provided.supportsPlacedResources);
		EXPECT_FALSE(provided.supportsRayTracing);
		EXPECT_EQ(provided.sparseTier, rhi::sparse_tier::eNone);
	}

	TEST(MinimalBackend, ABundledBackendReportsOnlyWhatItPublished)
	{
		for (const rhi::backend_entry & entry : rhi::available_backends())
		{
			rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
			ASSERT_TRUE(test::ok(backends.add(entry))) << entry.canonicalName;

			const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .requireSwapchain = false });
			if (!owner)
			{
				continue;
			}

			rhi::device device				  = owner.value().get();
			const rhi::device_caps & reported = device.get_caps();
			rhi::error error{};

			if (reported.sparseTier > rhi::sparse_tier::eNone)
			{
				rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
				ASSERT_TRUE(test::ok(queue.is_valid(), error));
				AZO_DISCARD(queue.bind_sparse(rhi::sparse_bind_desc{}, error));
				EXPECT_NE(error.code, rhi::error_code::eUnsupportedFeature)
					<< entry.canonicalName << " claims sparse binding and then declines the block behind it";
			}

			if (reported.supportsPipelineCache)
			{
				AZO_DISCARD(device.create_pipeline_cache(rhi::pipeline_cache_desc{}, error));
				EXPECT_NE(error.code, rhi::error_code::eUnsupportedFeature) << entry.canonicalName << " claims a pipeline cache it declined";
			}

			if (reported.supportsMemoryBudget)
			{
				rhi::memory_budget_info budget{};
				AZO_DISCARD(device.query_memory_budget(rhi::heap_type::eGpuLocal, budget, error));
				EXPECT_NE(error.code, rhi::error_code::eUnsupportedFeature) << entry.canonicalName << " claims a memory budget it declined";
			}
		}
	}

	TEST(MinimalBackend, ReleasesEverythingItAllocated)
	{
		const std::size_t before = minimal::live_object_count();

		{
			rhi::backend_selection backends				= selection(&minimal::register_headless, "minimal");
			const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .requireSwapchain = false });
			ASSERT_TRUE(test::ok(owner));
		}

		EXPECT_EQ(minimal::live_object_count(), before) << "tearing the device down left objects behind";
	}

	TEST(MinimalBackend, ValidationReachesStrangers)
	{
		if constexpr (!test::ValidatesHandles)
		{
			GTEST_SKIP() << "handle liveness is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;
		}

		rhi::backend_selection backends				= selection(&minimal::register_headless, "minimal");
		const rhi::result<rhi::unique_device> owner = backends.create_device(rhi::device_desc{ .requireSwapchain = false });
		ASSERT_TRUE(test::ok(owner));

		rhi::device device = owner.value().get();
		rhi::error error{};

		const rhi::buffer_handle never{};
		EXPECT_FALSE(device.destroy(never, {}, &error)) << "a handle this device never handed out was accepted";
		EXPECT_NE(error.code, rhi::error_code::eOk);

		const rhi::buffer_handle live = device.create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(live.is_valid(), error));
		ASSERT_TRUE(test::ok(device.destroy(live, {}, &error), error));

		error = {};
		EXPECT_FALSE(device.destroy(live, {}, &error)) << "a handle destroyed twice was accepted the second time";
		EXPECT_NE(error.code, rhi::error_code::eOk);

		error							  = {};
		const rhi::texture_handle texture = device.create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		ASSERT_TRUE(test::ok(device.destroy(texture, {}, &error), error));

		error									= {};
		const rhi::texture_view_handle fromDead = device.create_texture_view(texture, rhi::texture_view_desc{}, error);
		EXPECT_FALSE(fromDead.is_valid()) << "a view was made over a texture that had already gone back";
		EXPECT_NE(error.code, rhi::error_code::eOk);
	}

} // namespace

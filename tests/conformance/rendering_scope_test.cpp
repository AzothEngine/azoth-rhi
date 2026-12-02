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
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr rhi::resource_state StorageRead
	{
		.use	= rhi::resource_use::eStorageRead,
		.stages = rhi::stage::eCompute,
	};
	constexpr rhi::resource_state CopyDst
	{
		.use	= rhi::resource_use::eCopyDst,
		.stages = rhi::stage::eCopy,
	};

	class rendering_scope_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(rendering_scope_test);

	struct scene final
	{
		rhi::texture_handle target{};
		rhi::texture_view_handle view{};
		rhi::buffer_handle src{};
		rhi::buffer_handle dst{};

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return target.is_valid() && view.is_valid() && src.is_valid() && dst.is_valid();
		}
	};

	[[nodiscard]] ::scene make_scene(rhi::device device, rhi::error & error)
	{
		::scene scene{};
		scene.target = device.create_texture(test::samples::color_target_2d(), error);
		if (!scene.target.is_valid())
		{
			return {};
		}

		scene.view = device.create_texture_view(scene.target, test::samples::full_texture_view(), error);
		scene.src  = device.create_buffer(test::samples::storage_buffer(), error);
		scene.dst  = device.create_buffer(test::samples::storage_buffer(), error);

		return scene;
	}

	void destroy_scene(rhi::device device, const ::scene & scene)
	{
		AZO_DISCARD(device.destroy(scene.dst));
		AZO_DISCARD(device.destroy(scene.src));
		AZO_DISCARD(device.destroy(scene.view));
		AZO_DISCARD(device.destroy(scene.target));
	}

	[[nodiscard]] azo::array<rhi::rendering_attachment, 1> color_attachment(const rhi::texture_view_handle view)
	{
		return {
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
	}

	TEST_P(rendering_scope_test, TransfersAreRefusedInsideARenderingScope)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array colors = color_attachment(scene.view);
			const rhi::begin_rendering_desc rendering
			{
				.colors = colors,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
			};

			if (!recording.list().begin_rendering(rendering, error))
			{
				AZO_DISCARD(recording.end());
				destroy_scene(dev(), scene);
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			rhi::error copyError{};
			EXPECT_FALSE(recording.list().copy_buffer(scene.dst, 0, scene.src, 0, test::samples::BufferSize, copyError))
				<< "a buffer copy was accepted inside a rendering scope";
			EXPECT_TRUE(test::error_is_populated(copyError));

			rhi::error clearError{};
			EXPECT_FALSE(recording.list().clear_buffer(scene.dst, 0, test::samples::BufferSize, 0u, clearError))
				<< "a buffer clear was accepted inside a rendering scope";
			EXPECT_TRUE(test::error_is_populated(clearError));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error)) << "the rendering scope did not survive the refusal";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, TheSameTransferIsAcceptedBetweenPasses)
	{
		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().copy_buffer(scene.dst, 0, scene.src, 0, test::samples::BufferSize, error), error));
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(scene.dst, 0, test::samples::BufferSize, 0u, error), error));
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, DispatchIsRefusedInsideARenderingScope)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array colors = color_attachment(scene.view);
			const rhi::begin_rendering_desc rendering
			{
				.colors = colors,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
			};

			if (!recording.list().begin_rendering(rendering, error))
			{
				AZO_DISCARD(recording.end());
				destroy_scene(dev(), scene);
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			rhi::error dispatchError{};
			EXPECT_FALSE(recording.list().dispatch(1, 1, 1, dispatchError)) << "a dispatch was accepted inside a rendering scope";
			EXPECT_TRUE(test::error_is_populated(dispatchError));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error)) << "the rendering scope did not survive the refusal";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, SubmitIsRefusedWhileTheListIsStillRecording)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().copy_buffer(scene.dst, 0, scene.src, 0, test::samples::BufferSize, error), error));

			rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };

			rhi::error submitError{};
			EXPECT_FALSE(queue.submit(
				{
					.commandLists = lists,
					.debugName	  = "scope.unclosed",
				},
				submitError))
				<< "a command list was submitted while still recording, so end was never called on it";
			EXPECT_TRUE(test::error_is_populated(submitError));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, IndirectDrawsAreRefusedWhereTheirDirectFormsAre)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error directError{};
			EXPECT_FALSE(recording.list().draw(3, 1, 0, 0, directError)) << "a direct draw outside a rendering scope was accepted";

			rhi::error indirectError{};
			EXPECT_FALSE(recording.list().draw_indirect(scene.src, 0, 1, 0, indirectError))
				<< "an indirect draw outside a rendering scope was accepted while its direct form was refused";
			EXPECT_TRUE(test::error_is_populated(indirectError));

			rhi::error countError{};
			EXPECT_FALSE(recording.list().draw_indirect_count(scene.src, 0, scene.dst, 0, 1, 0, countError))
				<< "an indirect count draw outside a rendering scope was accepted while its direct form was refused";
			EXPECT_TRUE(test::error_is_populated(countError));

			rhi::error dispatchError{};
			EXPECT_FALSE(recording.list().dispatch_indirect(scene.src, 0, dispatchError))
				<< "an indirect dispatch with no compute pipeline bound was accepted while its direct form was refused";
			EXPECT_TRUE(test::error_is_populated(dispatchError));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, BarriersAreRefusedInsideARenderingScope)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array colors = color_attachment(scene.view);
			const rhi::begin_rendering_desc rendering
			{
				.colors = colors,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
			};

			if (!recording.list().begin_rendering(rendering, error))
			{
				AZO_DISCARD(recording.end());
				destroy_scene(dev(), scene);
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			const azo::array barriers
			{
				rhi::buffer_barrier{
					.buffer = scene.dst,
					.before = StorageRead,
					.after	= CopyDst,
				},
			};

			rhi::error barrierError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = barriers }, barrierError))
				<< "a barrier was accepted inside a rendering scope";
			EXPECT_TRUE(test::error_is_populated(barrierError));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error)) << "the rendering scope did not survive the refusal";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}

	TEST_P(rendering_scope_test, TheSameBarrierIsAcceptedBetweenPasses)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const ::scene scene = make_scene(dev(), error);
		ASSERT_TRUE(test::ok(scene.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array barriers
			{
				rhi::buffer_barrier{
					.buffer = scene.dst,
					.before = StorageRead,
					.after	= CopyDst,
				},
			};

			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = barriers }, error), error))
				<< "the same barrier was refused between passes, so the refusal above is not the rendering scope";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_scene(dev(), scene);
	}
} // namespace

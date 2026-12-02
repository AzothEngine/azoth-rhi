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
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/native_object.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "validation/decorator.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class decorator_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(decorator_test);

	[[nodiscard]] rhi::validation::device_validator * validator_of(const rhi::device & device) AZO_NOEXCEPT
	{
		return rhi::validation::validator_of(rhi::detail_rhi::facade_builder::impl_of(device));
	}

	template <class Fn>
	// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): check runs once per backend and forwarding would move from it.
	std::size_t for_each_backend_device(const rhi::validation_mode mode, Fn && check)
	{
		std::size_t declinedForAnotherReason = 0;
		for (const test::backend & backend : test::selected_backends())
		{
			rhi::device_desc desc = test::default_device_desc();
			desc.validation		  = mode;

			const test::device_harness device{ backend, desc };
			if (!device.is_valid())
			{
				declinedForAnotherReason += test::no_adapter_here(device.get_error()) ? 0 : 1;
				continue;
			}

			check(backend, device.get());
		}

		return declinedForAnotherReason;
	}

	TEST_P(decorator_test, ADeviceWithValidationOnIsBehindTheLayer)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		ASSERT_NE(validator_of(device.get()), nullptr) << "validation was asked for and the layer was not installed";
		EXPECT_EQ(validator_of(device.get())->mode(), rhi::validation_mode::eDeveloper);
	}

	TEST(Decorator, ADeviceWithValidationOffIsNotBehindAnything)
	{
		for_each_backend_device(rhi::validation_mode::eOff,
			[](const test::backend & backend, const rhi::device device)
			{
				EXPECT_EQ(validator_of(device), nullptr) << backend.displayName << " came up behind the validation layer with validation off";
			});
	}

	TEST(Decorator, ValidationOffIsFree)
	{
		for_each_backend_device(rhi::validation_mode::eOff,
			[](const test::backend & backend, const rhi::device device)
			{
				void * impl						  = rhi::detail_rhi::facade_builder::impl_of(device);
				const rhi::core_device_api * held = rhi::detail_rhi::facade_builder::blocks_of(device)->device().core;
				const auto * theirs				  = rhi::detail_rhi::query_block<rhi::core_device_api>(impl);

				ASSERT_NE(theirs, nullptr);
				EXPECT_EQ(held, theirs) << backend.displayName << " resolved something other than the block its backend published";
			});
	}

	TEST(Decorator, EveryBackendIsCheckedByTheSameCodeWhenValidationIsOn)
	{
		const rhi::core_device_api * shared = nullptr;
		std::size_t checked					= 0;

		const std::size_t declinedForAnotherReason = for_each_backend_device(rhi::validation_mode::eDeveloper,
			[&](const test::backend & backend, const rhi::device device)
			{
				const rhi::core_device_api * held = rhi::detail_rhi::facade_builder::blocks_of(device)->device().core;
				ASSERT_NE(held, nullptr);

				if (shared == nullptr)
				{
					shared = held;
				}

				EXPECT_EQ(held, shared) << backend.displayName << " is being checked by something other than the one validation layer";
				++checked;
			});

		if (checked == 0 && declinedForAnotherReason == 0)
		{
			GTEST_SKIP() << "no adapter on this machine can back any selected backend";
		}

		EXPECT_GT(checked, 0u) << "no backend came up, so this proved nothing";
	}

	TEST(Decorator, ValidationParity)
	{
		if constexpr (!test::ValidatesHandles)
		{
			GTEST_SKIP() << "handle liveness is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;
		}

		struct verdict final
		{
			bool refusedUnissued		  = false;
			bool refusedDestroyed		  = false;
			rhi::error_code unissuedCode  = rhi::error_code::eOk;
			rhi::error_code destroyedCode = rhi::error_code::eOk;
		};

		const test::backend * first = nullptr;
		verdict expected{};
		std::size_t compared = 0;

		for_each_backend_device(rhi::validation_mode::eDeveloper,
			[&](const test::backend & backend, rhi::device device)
			{
				rhi::error error{};
				verdict seen{};

				const rhi::buffer_handle never{};
				seen.refusedUnissued = !device.destroy(never, {}, &error);
				seen.unissuedCode	 = error.code;

				error						  = {};
				const rhi::buffer_handle live = device.create_buffer(test::samples::storage_buffer(), error);
				ASSERT_TRUE(test::ok(live.is_valid(), error)) << backend.displayName;
				ASSERT_TRUE(test::ok(device.destroy(live, {}, &error), error)) << backend.displayName;

				error				  = {};
				seen.refusedDestroyed = !device.destroy(live, {}, &error);
				seen.destroyedCode	  = error.code;

				if (first == nullptr)
				{
					first	 = &backend;
					expected = seen;

					EXPECT_TRUE(seen.refusedUnissued) << backend.displayName << " accepted a handle it never handed out";
					EXPECT_TRUE(seen.refusedDestroyed) << backend.displayName << " accepted a handle destroyed twice";
					EXPECT_NE(seen.unissuedCode, rhi::error_code::eOk) << backend.displayName;
					EXPECT_NE(seen.destroyedCode, rhi::error_code::eOk) << backend.displayName;
					return;
				}

				EXPECT_EQ(seen.refusedUnissued, expected.refusedUnissued)
					<< backend.displayName << " and " << first->displayName << " disagree on an unissued handle";
				EXPECT_EQ(seen.refusedDestroyed, expected.refusedDestroyed)
					<< backend.displayName << " and " << first->displayName << " disagree on a double destroy";
				EXPECT_EQ(seen.unissuedCode, expected.unissuedCode)
					<< backend.displayName << " and " << first->displayName << " report different codes for an unissued handle";
				EXPECT_EQ(seen.destroyedCode, expected.destroyedCode)
					<< backend.displayName << " and " << first->displayName << " report different codes for a double destroy";
				++compared;
			});

		if (compared == 0 && test::selected_backends().size() < 2)
		{
			GTEST_SKIP() << "this run selected one backend, so there is no second answer to compare against";
		}

		EXPECT_GT(compared, 0u) << "only one backend came up, so no two answers were compared";
	}

	TEST(Decorator, TheLayerDeclinesWhatTheBackendDeclined)
	{
		for_each_backend_device(rhi::validation_mode::eDeveloper,
			[](const test::backend & backend, const rhi::device device)
			{
				const rhi::device_caps & caps = device.get_caps();

				const rhi::device_blocks & blocks = rhi::detail_rhi::facade_builder::blocks_of(device)->device();
				EXPECT_EQ(caps.supportsSurfaces, blocks.present != nullptr) << backend.displayName;
				EXPECT_EQ(caps.supportsPlacedResources, blocks.placedMemory != nullptr) << backend.displayName;
				EXPECT_EQ(caps.supportsPipelineCache, blocks.pipelineCache != nullptr) << backend.displayName;
				EXPECT_EQ(caps.supportsMemoryBudget, blocks.residency != nullptr) << backend.displayName;
			});
	}

	TEST_P(decorator_test, RealWorkGoesThroughTheLayerUnchanged)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};

		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));
		EXPECT_EQ(queue.get_type(), rhi::queue_type::eGraphics);

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.validatedList", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.clear_buffer(buffer, 0, test::samples::BufferSize, 0, error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		EXPECT_EQ(validator_of(device.get())->failures(), 0u) << "ordinary work tripped a validation rule";
	}

	TEST_P(decorator_test, AHandleDestroyedTwiceIsRefusedTheSecondTime)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		EXPECT_EQ(validator_of(device.get())->failures(), 0u);

		EXPECT_FALSE(device.get().destroy(buffer, {}, &error)) << "a second destroy of the same handle was accepted";
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		EXPECT_TRUE(test::error_is_populated(error));
		EXPECT_EQ(validator_of(device.get())->failures(), 1u);
	}

	TEST_P(decorator_test, AHandleThisDeviceNeverHandedOutIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle invented
		{
			.index		= 4242,
			.generation = 7,
		};

		EXPECT_FALSE(device.get().destroy(invented, {}, &error)) << "a handle this device never handed out was accepted for destroy";
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		EXPECT_EQ(validator_of(device.get())->failures(), 1u);
	}

	TEST_P(decorator_test, AHandleHeldPastItsDestroyDoesNotComeBackWithTheSlot)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle first = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(first.is_valid(), error));
		ASSERT_TRUE(test::ok(device.get().destroy(first, {}, &error), error));

		const rhi::buffer_handle second = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(second.is_valid(), error));

		if (second.index == first.index)
		{
			EXPECT_FALSE(device.get().destroy(first, {}, &error)) << "a handle held across a destroy came back with its slot";
			EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		}

		EXPECT_TRUE(test::ok(device.get().destroy(second, {}, &error), error));
	}

	TEST_P(decorator_test, AHandleFromAnotherDeviceIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness first{ current_backend(), desc };
		ASSERT_TRUE(test::ok(first.is_valid(), first.get_error()));
		const test::device_harness second{ current_backend(), desc };
		ASSERT_TRUE(test::ok(second.is_valid(), second.get_error()));

		rhi::error error{};
		const rhi::buffer_handle theirs = first.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(theirs.is_valid(), error));

		EXPECT_FALSE(second.get().destroy(theirs, {}, &error)) << "one device accepted another device's handle";
		EXPECT_EQ(error.code, rhi::error_code::eValidationFailed);
		EXPECT_EQ(validator_of(second.get())->failures(), 1u);

		EXPECT_TRUE(test::ok(first.get().destroy(theirs, {}, &error), error));
	}

	TEST_P(decorator_test, ACommandRecordedOutsideBeginAndEndIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.unopened", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		rhi::error beforeError{};
		EXPECT_FALSE(list.barriers(rhi::barrier_batch{}, beforeError)) << "a barrier was recorded on a list that never opened";
		EXPECT_EQ(beforeError.code, rhi::error_code::eValidationFailed);

		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{}, error), error)) << "a barrier between begin and end was refused";
		ASSERT_TRUE(test::ok(list.end(error), error));

		rhi::error afterError{};
		EXPECT_FALSE(list.barriers(rhi::barrier_batch{}, afterError)) << "a barrier was recorded on a list that had already closed";
		EXPECT_EQ(afterError.code, rhi::error_code::eValidationFailed);
	}

	TEST_P(decorator_test, ARecordingIsRefusedOutOfOrder)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.scope", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		rhi::error endError{};
		EXPECT_FALSE(list.end(endError)) << "end was accepted on a list that is not recording";
		EXPECT_EQ(endError.code, rhi::error_code::eValidationFailed);

		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error beginError{};
		EXPECT_FALSE(list.begin(beginError)) << "begin was accepted on a list that is already recording";
		EXPECT_EQ(beginError.code, rhi::error_code::eValidationFailed);

		rhi::error drawError{};
		EXPECT_FALSE(list.draw(3, 1, 0, 0, drawError)) << "a draw outside a rendering scope was accepted";
		EXPECT_EQ(drawError.code, rhi::error_code::eValidationFailed);

		rhi::error dispatchError{};
		EXPECT_FALSE(list.dispatch(1, 1, 1, dispatchError)) << "a dispatch with no compute pipeline bound was accepted";
		EXPECT_EQ(dispatchError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(list.end(error), error));
		EXPECT_GT(validator_of(device.get())->failures(), 0u);
	}

	TEST_P(decorator_test, ACommandOnAClosedListSaysTheListIsClosedRatherThanNamingItsScope)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		const rhi::buffer_handle args = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(args.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.closed", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		constexpr std::string_view closed = "a command recorded on a list that is not between begin and end";

		rhi::error drawError{};
		EXPECT_FALSE(list.draw_indirect(args, 0, 1, 0, drawError)) << "an indirect draw was recorded on a list that had already closed";
		ASSERT_NE(drawError.message, nullptr);
		EXPECT_EQ(std::string_view{ drawError.message }, closed) << "the indirect draw reported its rendering scope instead of the closed list";

		rhi::error dispatchError{};
		EXPECT_FALSE(list.dispatch_indirect(args, 0, dispatchError)) << "an indirect dispatch was recorded on a list that had already closed";
		ASSERT_NE(dispatchError.message, nullptr);
		EXPECT_EQ(std::string_view{ dispatchError.message }, closed) << "the indirect dispatch reported its bound pipeline instead of the closed list";

		EXPECT_TRUE(test::ok(device.get().destroy(args, {}, &error), error));
	}

	TEST_P(decorator_test, ATraceIsRefusedUntilARayTracingPipelineIsBound)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		if (!device.get().get_caps().supportsRayTracing)
		{
			GTEST_SKIP() << "this backend registers no ray tracing blocks, so a trace never reaches validation";
		}

		rhi::error error{};
		const rhi::ray_tracing_pipeline_handle pipeline = device.get().create_ray_tracing_pipeline(rhi::ray_tracing_pipeline_desc{}, error);
		ASSERT_TRUE(test::ok(pipeline.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.trace", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error unboundError{};
		EXPECT_FALSE(list.trace_rays(rhi::shader_binding_table_desc{}, 1, 1, 1, unboundError)) << "a trace with no ray tracing pipeline bound was accepted";
		EXPECT_EQ(unboundError.code, rhi::error_code::eValidationFailed);

		ASSERT_TRUE(test::ok(list.set_ray_tracing_pipeline(pipeline, error), error));
		EXPECT_TRUE(test::ok(list.trace_rays(rhi::shader_binding_table_desc{}, 1, 1, 1, error), error))
			<< "a trace was refused after its pipeline was bound, so the refusal above proves nothing";

		EXPECT_TRUE(test::ok(list.end(error), error));

		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error rerecordedError{};
		EXPECT_FALSE(list.trace_rays(rhi::shader_binding_table_desc{}, 1, 1, 1, rerecordedError))
			<< "the binding survived begin, so a re-recorded list traced with whatever the last recording left bound";
		EXPECT_EQ(rerecordedError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(list.end(error), error));
	}

	TEST_P(decorator_test, PrerecordedListsFollowSubmissionStateOrder)
	{
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "seeded validation registry states");
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;
		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));
		rhi::error error{};
		const rhi::buffer_handle buffer	  = device.get().create_buffer(test::samples::storage_buffer(), error);
		const rhi::texture_handle texture = device.get().create_texture(test::samples::mipped_texture_2d(test::samples::TextureDim, 1), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		constexpr rhi::resource_state copied
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state source
		{
			.use	= rhi::resource_use::eCopySrc,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state stored
		{
			.use	= rhi::resource_use::eStorageRead,
			.stages = rhi::stage::eCompute,
		};

		constexpr rhi::resource_state sampled
		{
			.use	= rhi::resource_use::eSampledRead,
			.stages = rhi::stage::eFragmentShading,
		};
		auto & handles		 = validator_of(device.get())->handles();
		auto * bufferRecord	 = handles.lookup({
			.type		= rhi::resource_type::eBuffer,
			.index		= buffer.index,
			.generation = buffer.generation,
		});

		auto * textureRecord = handles.lookup({
			.type		= rhi::resource_type::eTexture,
			.index		= texture.index,
			.generation = texture.generation,
		});
		ASSERT_NE(bufferRecord, nullptr);
		ASSERT_NE(textureRecord, nullptr);
		bufferRecord->use.store(copied.use.bits());
		bufferRecord->useKnown.store(true);
		textureRecord->use.store(copied.use.bits());
		textureRecord->useKnown.store(true);
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list first	 = pool.allocate("azoth.rhi.test.arrival.first", error);
		rhi::command_list second = pool.allocate("azoth.rhi.test.arrival.second", error);
		ASSERT_TRUE(test::ok(first.begin(error), error));
		const azo::array firstBuffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copied,
				.after	= source,
			},
		};

		const azo::array firstTextures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copied,
				.after	 = source,
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(first.barriers(
								 {
									 .buffers  = firstBuffers,
									 .textures = firstTextures,
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(first.end(error), error));
		ASSERT_TRUE(test::ok(second.begin(error), error));
		const azo::array secondBuffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = source,
				.after	= stored,
			},
		};

		const azo::array secondTextures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = source,
				.after	 = sampled,
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(second.barriers(
								 {
									 .buffers  = secondBuffers,
									 .textures = secondTextures,
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(second.end(error), error));
		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics);
		azo::array<const rhi::command_list *, 2> reversed{ &second, &first };
		rhi::error reversedError{};
		EXPECT_FALSE(queue.submit({ .commandLists = reversed }, reversedError));
		EXPECT_EQ(reversedError.code, rhi::error_code::eValidationFailed);
		EXPECT_EQ(bufferRecord->use.load(), copied.use.bits());
		EXPECT_EQ(textureRecord->use.load(), copied.use.bits());
		azo::array<const rhi::command_list *, 2> ordered{ &first, &second };
		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = ordered }, error), error));
		EXPECT_EQ(bufferRecord->use.load(), stored.use.bits());
		EXPECT_EQ(textureRecord->use.load(), sampled.use.bits());
		bufferRecord->use.store(copied.use.bits());
		textureRecord->use.store(copied.use.bits());
		azo::array<const rhi::command_list *, 1> firstOnly{ &first };
		azo::array<const rhi::command_list *, 1> secondOnly{ &second };
		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = firstOnly }, error), error));
		EXPECT_EQ(bufferRecord->use.load(), source.use.bits());
		EXPECT_EQ(textureRecord->use.load(), source.use.bits());

		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = secondOnly }, error), error));
		EXPECT_EQ(bufferRecord->use.load(), stored.use.bits());
		EXPECT_EQ(textureRecord->use.load(), sampled.use.bits());

		EXPECT_TRUE(test::ok(device.get().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, PrerecordedListsFollowSubmissionOwnershipOrder)
	{
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "seeded validation registry ownership");
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;
		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));
		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		auto * record = validator_of(device.get())
							->handles()
							.lookup({
								.type		= rhi::resource_type::eBuffer,
								.index		= buffer.index,
								.generation = buffer.generation,
							});
		ASSERT_NE(record, nullptr);
		record->owner.store(std::to_underlying(rhi::queue_type::eCompute));
		record->owned.store(true);
		constexpr rhi::resource_state copied
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list acquire = pool.allocate("azoth.rhi.test.owner.acquire", error);
		rhi::command_list release = pool.allocate("azoth.rhi.test.owner.release", error);
		ASSERT_TRUE(test::ok(acquire.begin(error), error));
		const azo::array acquired
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = copied,
				.after	   = copied,
				.ownership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};
		ASSERT_TRUE(test::ok(acquire.barriers({ .buffers = acquired }, error), error));
		ASSERT_TRUE(test::ok(acquire.end(error), error));
		ASSERT_TRUE(test::ok(release.begin(error), error));
		const azo::array released
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = copied,
				.after	   = copied,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};
		ASSERT_TRUE(test::ok(release.barriers({ .buffers = released }, error), error));
		ASSERT_TRUE(test::ok(release.end(error), error));
		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics);
		azo::array<const rhi::command_list *, 2> reversed{ &release, &acquire };
		rhi::error reversedError{};
		EXPECT_FALSE(queue.submit({ .commandLists = reversed }, reversedError));
		EXPECT_EQ(reversedError.code, rhi::error_code::eValidationFailed);
		EXPECT_EQ(record->owner.load(), std::to_underlying(rhi::queue_type::eCompute));
		azo::array<const rhi::command_list *, 2> ordered{ &acquire, &release };
		auto * wrappedQueue					= static_cast<rhi::validation::wrapped_queue *>(rhi::detail_rhi::unwrapped_impl_of(queue));
		const rhi::queue_api * backendQueue = wrappedQueue->blocks.core;
		rhi::queue_api refusedQueue			= *backendQueue;
		refusedQueue.submit					= [](void *, const rhi::submit_desc &, rhi::error * failure) AZO_NOEXCEPT
		{
			*failure = {
				.code	 = rhi::error_code::eInvalidState,
				.message = "backend submit refusal",
			};

			return false;
		};
		wrappedQueue->blocks.core = &refusedQueue;
		rhi::error refusedError{};
		EXPECT_FALSE(queue.submit({ .commandLists = ordered }, refusedError));
		EXPECT_EQ(refusedError.code, rhi::error_code::eInvalidState);
		EXPECT_TRUE(record->owned.load());
		EXPECT_EQ(record->owner.load(), std::to_underlying(rhi::queue_type::eCompute));
		EXPECT_FALSE(record->useKnown.load());
		wrappedQueue->blocks.core = backendQueue;
		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = ordered }, error), error));
		EXPECT_TRUE(record->owned.load());
		EXPECT_EQ(record->owner.load(), std::to_underlying(rhi::queue_type::eCompute));
		azo::array<const rhi::command_list *, 1> acquireOnly{ &acquire };
		azo::array<const rhi::command_list *, 1> releaseOnly{ &release };
		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = acquireOnly }, error), error));
		EXPECT_EQ(record->owner.load(), std::to_underlying(rhi::queue_type::eGraphics));

		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = releaseOnly }, error), error));
		EXPECT_EQ(record->owner.load(), std::to_underlying(rhi::queue_type::eCompute));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, PrerecordedListsKeepSubresourceArrivalStates)
	{
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "seeded validation registry states");
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;
		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));
		rhi::error error{};
		const rhi::buffer_desc bufferDesc = test::samples::storage_buffer();
		rhi::texture_desc textureDesc	  = test::samples::mipped_texture_2d();
		textureDesc.arrayLayers			  = 2;
		const rhi::buffer_handle buffer	  = device.get().create_buffer(bufferDesc, error);
		const rhi::texture_handle texture = device.get().create_texture(textureDesc, error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		const auto split = bufferDesc.size / 2;
		const rhi::texture_subresource_range whole
		{
			.mipCount	= textureDesc.mipLevels,
			.layerCount = textureDesc.arrayLayers,
		};
		const rhi::texture_subresource_range corner{};
		constexpr rhi::resource_state copied
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state source
		{
			.use	= rhi::resource_use::eCopySrc,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state stored
		{
			.use	= rhi::resource_use::eStorageRead,
			.stages = rhi::stage::eCompute,
		};

		constexpr rhi::resource_state sampled
		{
			.use	= rhi::resource_use::eSampledRead,
			.stages = rhi::stage::eFragmentShading,
		};
		auto & handles		 = validator_of(device.get())->handles();
		auto * bufferRecord	 = handles.lookup({
			.type		= rhi::resource_type::eBuffer,
			.index		= buffer.index,
			.generation = buffer.generation,
		});

		auto * textureRecord = handles.lookup({
			.type		= rhi::resource_type::eTexture,
			.index		= texture.index,
			.generation = texture.generation,
		});
		ASSERT_NE(bufferRecord, nullptr);
		ASSERT_NE(textureRecord, nullptr);
		bufferRecord->use.store(copied.use.bits());
		bufferRecord->useKnown.store(true);
		textureRecord->use.store(copied.use.bits());
		textureRecord->useKnown.store(true);
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list first = pool.allocate("azoth.rhi.test.ranges.first", error);
		ASSERT_TRUE(test::ok(first.begin(error), error));
		const azo::array firstBuffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copied,
				.after	= source,
				.size	= split,
			},
		};

		const azo::array firstTextures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copied,
				.after	 = source,
				.range	 = corner,
			},
		};
		ASSERT_TRUE(test::ok(first.barriers(
								 {
									 .buffers  = firstBuffers,
									 .textures = firstTextures,
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(first.end(error), error));
		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics);
		for (const bool checkBuffer : { true, false })
		{
			for (const rhi::resource_state wrongBefore : { copied, source })
			{
				rhi::command_list wrong = pool.allocate("azoth.rhi.test.ranges.wrong", error);
				ASSERT_TRUE(test::ok(wrong.begin(error), error));
				const azo::array wrongBuffers
				{
					rhi::buffer_barrier{
						.buffer = buffer,
						.before = wrongBefore,
						.after	= stored,
					},
				};

				const azo::array wrongTextures
				{
					rhi::texture_barrier{
						.texture = texture,
						.before	 = wrongBefore,
						.after	 = sampled,
						.range	 = whole,
					},
				};
				ASSERT_TRUE(test::ok(
					wrong.barriers(checkBuffer ? rhi::barrier_batch{ .buffers = wrongBuffers } : rhi::barrier_batch{ .textures = wrongTextures }, error),
					error));
				ASSERT_TRUE(test::ok(wrong.end(error), error));
				azo::array<const rhi::command_list *, 2> mismatched{ &first, &wrong };
				rhi::error wrongError{};
				EXPECT_FALSE(queue.submit({ .commandLists = mismatched }, wrongError));
				EXPECT_EQ(wrongError.code, rhi::error_code::eValidationFailed);
			}
		}

		rhi::command_list second = pool.allocate("azoth.rhi.test.ranges.second", error);
		ASSERT_TRUE(test::ok(second.begin(error), error));
		const azo::array secondBuffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = source,
				.after	= stored,
				.size	= split,
			},
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copied,
				.after	= stored,
				.offset = split,
				.size	= bufferDesc.size - split,
			},
		};

		const azo::array secondTextures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = source,
				.after	 = sampled,
				.range	 = corner,
			},
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copied,
				.after	 = sampled,
				.range	 = {
					.baseLayer	= 1,
					.layerCount = textureDesc.arrayLayers - 1,
				},
			},
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copied,
				.after	 = sampled,
				.range	 = {
					.baseMip	= 1,
					.mipCount	= textureDesc.mipLevels - 1,
					.layerCount = textureDesc.arrayLayers,
				},
			},
		};
		ASSERT_TRUE(test::ok(second.barriers(
								 {
									 .buffers  = secondBuffers,
									 .textures = secondTextures,
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(second.end(error), error));
		rhi::command_list third = pool.allocate("azoth.rhi.test.ranges.third", error);
		ASSERT_TRUE(test::ok(third.begin(error), error));
		const azo::array thirdBuffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = stored,
				.after	= copied,
			},
		};

		const azo::array thirdTextures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = sampled,
				.after	 = copied,
				.range	 = whole,
			},
		};
		ASSERT_TRUE(test::ok(third.barriers(
								 {
									 .buffers  = thirdBuffers,
									 .textures = thirdTextures,
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(third.end(error), error));
		azo::array<const rhi::command_list *, 3> ordered{ &first, &second, &third };
		ASSERT_TRUE(test::ok(queue.submit({ .commandLists = ordered }, error), error));
		EXPECT_TRUE(bufferRecord->useKnown.load());
		EXPECT_TRUE(textureRecord->useKnown.load());
		EXPECT_EQ(bufferRecord->use.load(), copied.use.bits());
		EXPECT_EQ(textureRecord->use.load(), copied.use.bits());

		EXPECT_TRUE(test::ok(device.get().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, ARefusedBarrierCallLeavesEveryTrackedStateAsItWas)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		const rhi::texture_handle first = device.get().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(first.is_valid(), error));
		const rhi::texture_handle second = device.get().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(second.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.atomicBarriers", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		constexpr rhi::resource_state discarded{ .use = rhi::resource_use::eDiscard };
		constexpr rhi::resource_state target
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state source
		{
			.use	= rhi::resource_use::eCopySrc,
			.stages = rhi::stage::eCopy,
		};

		const auto bufferMove = [&](const rhi::resource_state & before, const rhi::resource_state & after)
		{
			return rhi::buffer_barrier{
				.buffer = buffer,
				.before = before,
				.after	= after,
			};
		};

		const auto textureMove = [](const rhi::texture_handle texture, const rhi::resource_state & before, const rhi::resource_state & after)
		{
			return rhi::texture_barrier{
				.texture = texture,
				.before	 = before,
				.after	 = after,
			};
		};

		const azo::array arrivingBuffer{ bufferMove(discarded, target) };
		const azo::array arrivingTextures{ textureMove(first, discarded, target), textureMove(second, discarded, target) };
		ASSERT_TRUE(test::ok(list.barriers(
								 rhi::barrier_batch{
									 .buffers  = arrivingBuffer,
									 .textures = arrivingTextures,
								 },
								 error),
			error));

		const azo::array movingBuffer{ bufferMove(target, source) };
		const azo::array oneWrong{ textureMove(first, target, source), textureMove(second, source, target) };
		rhi::error wrongError{};
		EXPECT_FALSE(list.barriers(
			rhi::barrier_batch{
				.buffers  = movingBuffer,
				.textures = oneWrong,
			},
			wrongError))
			<< "a batch whose last barrier names the wrong before-state was accepted";
		EXPECT_EQ(wrongError.code, rhi::error_code::eValidationFailed);

		const azo::array allRight{ textureMove(first, target, source), textureMove(second, target, source) };
		EXPECT_TRUE(test::ok(list.barriers(
								 rhi::barrier_batch{
									 .buffers  = movingBuffer,
									 .textures = allRight,
								 },
								 error),
			error))
			<< "the refused batch moved the buffer or the first texture anyway";

		ASSERT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(device.get().destroy(second, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(first, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, ABarrierCallTheBackendRefusesLeavesEveryTrackedStateAsItWas)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::texture_handle texture = device.get().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.backendRefusedBarriers", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		constexpr rhi::resource_state discarded{ .use = rhi::resource_use::eDiscard };
		constexpr rhi::resource_state target
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state source
		{
			.use	= rhi::resource_use::eCopySrc,
			.stages = rhi::stage::eCopy,
		};

		const azo::array arriving
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = discarded,
				.after	 = target,
			},
		};
		ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = arriving }, error), error));

		const azo::array moving
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = target,
				.after	 = source,
			},
		};

		const azo::array nameless
		{
			rhi::buffer_barrier{
				.before = discarded,
				.after	= target,
			},
		};
		rhi::error refusedError{};
		EXPECT_FALSE(list.barriers(
			rhi::barrier_batch{
				.buffers  = nameless,
				.textures = moving,
			},
			refusedError))
			<< "a batch naming no buffer was accepted";
		EXPECT_EQ(refusedError.code, rhi::error_code::eInvalidHandle)
			<< "the layer answered before the backend did, so this no longer drives a backend refusal: " << test::describe(refusedError);

		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = moving }, error), error))
			<< "the batch the backend refused moved the texture in the tracker anyway";

		ASSERT_TRUE(test::ok(list.end(error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(texture, {}, &error), error));
	}

	TEST_P(decorator_test, WorkThatDoesNothingSucceedsAndDrawsOneWarning)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::texture_desc targetDesc = test::samples::color_target_2d();
		targetDesc.usage |= rhi::texture_usage::eCopyDst;
		rhi::texture_desc multisampledDesc = test::samples::color_target_2d();
		multisampledDesc.usage			   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment) | rhi::texture_usage::eCopySrc;
		multisampledDesc.samples		   = rhi::sample_count::e4;

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		const rhi::buffer_handle upload = device.get().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		const rhi::texture_handle target = device.get().create_texture(targetDesc, error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle other = device.get().create_texture(targetDesc, error);
		ASSERT_TRUE(test::ok(other.is_valid(), error));
		const rhi::texture_handle multisampled = device.get().create_texture(multisampledDesc, error);
		ASSERT_TRUE(test::ok(multisampled.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.emptyWork", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		const auto warnings = [&]
		{
			return device.get().get_validation_message_counts().warnings;
		};
		const auto warns = [&](const char * what, const auto & call)
		{
			SCOPED_TRACE(what);
			const std::uint64_t before = warnings();
			rhi::error callError{};
			EXPECT_TRUE(test::ok(call(callError), callError)) << "work that does nothing was refused";
			EXPECT_EQ(warnings(), before + 1) << "work that does nothing did not draw exactly one warning";
		};

		constexpr rhi::resource_state discarded{ .use = rhi::resource_use::eDiscard };
		constexpr rhi::resource_state copied
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};
		const auto textureBarrier = [&](const rhi::texture_subresource_range & range)
		{
			return [&, range](rhi::error & callError)
			{
				const azo::array one
				{
					rhi::texture_barrier{
						.texture = target,
						.before	 = discarded,
						.after	 = copied,
						.range	 = range,
					},
				};

				return list.barriers(rhi::barrier_batch{ .textures = one }, callError);
			};
		};

		const auto bufferBarrier = [&](const std::uint64_t offset, const std::uint64_t size)
		{
			return [&, offset, size](rhi::error & callError)
			{
				const azo::array one
				{
					rhi::buffer_barrier{
						.buffer = buffer,
						.before = discarded,
						.after	= copied,
						.offset = offset,
						.size	= size,
					},
				};

				return list.barriers(rhi::barrier_batch{ .buffers = one }, callError);
			};
		};

		const auto clear = [&](const rhi::texture_subresource_range & range)
		{
			return [&, range](rhi::error & callError)
			{
				const azo::array one{ range };
				return list.clear_texture(target, rhi::clear_color{}, one, callError);
			};
		};

		constexpr rhi::texture_subresource_range NoAspect{ .aspects = {} };
		constexpr rhi::texture_subresource_range NoMips{ .mipCount = 0 };
		constexpr rhi::texture_subresource_range NoLayers{ .layerCount = 0 };
		constexpr rhi::texture_subresource_range PastTheEnd
		{
			.baseMip  = 1,
			.mipCount = rhi::AllMips,
		};

		constexpr rhi::extent_3d Flat
		{
			.width	= 0,
			.height = test::samples::TextureDim,
		};

		warns("a texture barrier naming no aspect", textureBarrier(NoAspect));
		warns("a texture barrier naming no mips", textureBarrier(NoMips));
		warns("a texture barrier naming no layers", textureBarrier(NoLayers));
		warns("a texture barrier whose sentinel starts past the end", textureBarrier(PastTheEnd));
		warns("a buffer barrier naming no bytes", bufferBarrier(0, 0));
		warns("a buffer barrier whose sentinel starts past the end", bufferBarrier(test::samples::BufferSize, rhi::WholeSize));
		warns("a clear naming no aspect", clear(NoAspect));
		warns("a clear naming no mips", clear(NoMips));
		warns("a clear naming no layers", clear(NoLayers));
		warns("a clear whose sentinel starts past the end", clear(PastTheEnd));
		warns("a clear of no ranges",
			[&](rhi::error & callError)
			{
				return list.clear_texture(target, rhi::clear_color{}, {}, callError);
			});
		warns("a buffer fill of no bytes",
			[&](rhi::error & callError)
			{
				return list.clear_buffer(buffer, 0, 0, 0, callError);
			});
		warns("a buffer fill whose sentinel starts at the end",
			[&](rhi::error & callError)
			{
				return list.clear_buffer(buffer, test::samples::BufferSize, rhi::WholeSize, 0, callError);
			});
		warns("a buffer copy of no bytes",
			[&](rhi::error & callError)
			{
				return list.copy_buffer(buffer, 0, upload, 0, 0, callError);
			});
		warns("a buffer to texture copy of no extent",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::buffer_texture_copy{ .textureExtent = Flat } };
				return list.copy_buffer_to_texture(target, upload, one, callError);
			});
		warns("a buffer to texture copy naming no aspect",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::buffer_texture_copy{ .subresource = { .aspects = {} } } };
				return list.copy_buffer_to_texture(target, upload, one, callError);
			});
		warns("a buffer to texture copy of no regions",
			[&](rhi::error & callError)
			{
				return list.copy_buffer_to_texture(target, upload, {}, callError);
			});
		warns("a texture to buffer copy of no extent",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::buffer_texture_copy{ .textureExtent = Flat } };
				return list.copy_texture_to_buffer(buffer, other, one, callError);
			});
		warns("a texture copy of no extent",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::texture_copy{ .extent = Flat } };
				return list.copy_texture(target, other, one, callError);
			});
		warns("a texture copy naming no source aspect",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::texture_copy{ .srcSubresource = { .aspects = {} } } };
				return list.copy_texture(target, other, one, callError);
			});
		warns("a resolve of no extent",
			[&](rhi::error & callError)
			{
				const azo::array one{ rhi::texture_resolve{ .extent = Flat } };
				return list.resolve_texture(target, multisampled, one, callError);
			});
		warns("mips generated for a chain of one level",
			[&](rhi::error & callError)
			{
				return list.generate_mips(other, callError);
			});
		if (device.get().get_caps().supportsScaledBlit)
		{
			warns("a blit into a flat box",
				[&](rhi::error & callError)
				{
					const azo::array one{ rhi::texture_blit{} };
					return list.blit(target, other, one, rhi::filter::eNearest, callError);
				});
		}

		const std::uint64_t beforeMixed = warnings();
		const azo::array mixed
		{
			rhi::texture_barrier{
				.texture = target,
				.before	 = discarded,
				.after	 = copied,
				.range	 = NoMips,
			},
			rhi::texture_barrier{
				.texture = target,
				.before	 = discarded,
				.after	 = copied,
			},
		};
		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = mixed }, error), error));
		EXPECT_EQ(warnings(), beforeMixed + 1) << "a batch holding one empty barrier did not draw exactly one warning";

		const std::uint64_t beforeReal = warnings();
		const azo::array real
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = discarded,
				.after	= copied,
			},
		};
		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = real }, error), error));
		const azo::array whole{ rhi::texture_subresource_range{} };
		EXPECT_TRUE(test::ok(list.clear_texture(target, rhi::clear_color{}, whole, error), error));
		EXPECT_EQ(warnings(), beforeReal) << "work that does something drew a warning";
		EXPECT_EQ(validator_of(device.get())->failures(), 0u) << "a call that does nothing was counted as a failure";

		ASSERT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(device.get().destroy(multisampled, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(upload, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, ABarrierReleasingFromAQueueThatDoesNotOwnTheResourceIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.ownership", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		constexpr rhi::resource_state untouched{};
		constexpr rhi::resource_state acquired
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		const azo::array released
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = untouched,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};
		ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = released }, error), error));

		const azo::array wrong
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = untouched,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCopy,
				},
			},
		};

		rhi::error wrongError{};
		EXPECT_FALSE(list.barriers(rhi::barrier_batch{ .buffers = wrong }, wrongError)) << "a release from a queue that does not own the resource was accepted";
		EXPECT_EQ(wrongError.code, rhi::error_code::eValidationFailed);

		const azo::array back
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = acquired,
				.ownership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};
		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = back }, error), error));

		AZO_DISCARD(list.end(error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, AQueueOwnershipReleaseMovesNothingUntilItsListIsSubmitted)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		constexpr rhi::resource_state untouched{};
		const azo::array toCompute
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = untouched,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};

		rhi::command_list discarded = pool.allocate("azoth.rhi.test.discarded", error);
		ASSERT_TRUE(test::ok(discarded.is_valid(), error));
		ASSERT_TRUE(test::ok(discarded.begin(error), error));
		ASSERT_TRUE(test::ok(discarded.barriers(rhi::barrier_batch{ .buffers = toCompute }, error), error));
		ASSERT_TRUE(test::ok(discarded.end(error), error));

		rhi::command_list submitted = pool.allocate("azoth.rhi.test.submitted", error);
		ASSERT_TRUE(test::ok(submitted.is_valid(), error));
		ASSERT_TRUE(test::ok(submitted.begin(error), error));
		EXPECT_TRUE(test::ok(submitted.barriers(rhi::barrier_batch{ .buffers = toCompute }, error), error))
			<< "a list that was never submitted moved the buffer to the compute queue, so this release read as coming from a queue that does not own it";
		ASSERT_TRUE(test::ok(submitted.end(error), error));

		const rhi::timeline_handle done = device.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(done.is_valid(), error));

		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		azo::array<const rhi::command_list *, 1> lists{ &submitted };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = done,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(test::ok(queue.submit(
								 {
									 .commandLists = lists,
									 .signals	   = signals,
									 .debugName	   = "azoth.rhi.test.ownership",
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));

		rhi::command_list after = pool.allocate("azoth.rhi.test.after", error);
		ASSERT_TRUE(test::ok(after.is_valid(), error));
		ASSERT_TRUE(test::ok(after.begin(error), error));

		rhi::error afterError{};
		ASSERT_TRUE(test::ok(after.barriers(rhi::barrier_batch{ .buffers = toCompute }, error), error));
		ASSERT_TRUE(test::ok(after.end(error), error));
		azo::array<const rhi::command_list *, 1> afterOnly{ &after };
		EXPECT_FALSE(queue.submit({ .commandLists = afterOnly }, afterError))
			<< "the submitted release never reached the device record, so the compute queue's ownership was forgotten";
		EXPECT_EQ(afterError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(device.get().destroy(done, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, ASecondReleaseOfAResourceAlreadyHandedAwayIsRefusedAtSubmit)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		constexpr rhi::resource_state untouched{};
		const azo::array toCompute
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = untouched,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};

		const auto record = [&](const char * name)
		{
			rhi::command_list list = pool.allocate(name, error);
			EXPECT_TRUE(test::ok(list.is_valid(), error));
			EXPECT_TRUE(test::ok(list.begin(error), error));
			EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = toCompute }, error), error));
			EXPECT_TRUE(test::ok(list.end(error), error));
			return list;
		};

		rhi::command_list first	 = record("azoth.rhi.test.release.first");
		rhi::command_list second = record("azoth.rhi.test.release.second");

		rhi::queue queue = device.get().get_queue(rhi::queue_type::eGraphics);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		azo::array<const rhi::command_list *, 1> firstOnly{ &first };
		ASSERT_TRUE(test::ok(queue.submit(
								 {
									 .commandLists = firstOnly,
									 .debugName	   = "azoth.rhi.test.firstRelease",
								 },
								 error),
			error))
			<< "the first release was refused, so the refusal below would prove nothing";

		azo::array<const rhi::command_list *, 1> secondOnly{ &second };

		rhi::error secondError{};
		EXPECT_FALSE(queue.submit(
			{
				.commandLists = secondOnly,
				.debugName	  = "azoth.rhi.test.secondRelease",
			},
			secondError))
			<< "a second release from graphics was accepted";
		EXPECT_EQ(secondError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(decorator_test, ADescriptorWriteDisagreeingWithItsLayoutIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};

		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.count	 = 1,
			},
		};
		const rhi::descriptor_set_layout_handle layout = device.get().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.oneStorageBinding",
			},
			error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::descriptor_arena arena = device.get().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = layout }, error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const azo::array agreeing
		{
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.buffer	 = buffer,
			},
		};
		EXPECT_TRUE(test::ok(device.get().update_descriptors(agreeing, error), error));

		const azo::array wrongType
		{
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
				.buffer	 = buffer,
			},
		};
		rhi::error typeError{};
		EXPECT_FALSE(device.get().update_descriptors(wrongType, typeError)) << "a write claiming a type the layout did not declare was accepted";
		EXPECT_EQ(typeError.code, rhi::error_code::eValidationFailed);

		const azo::array undeclared
		{
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 3,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.buffer	 = buffer,
			},
		};
		rhi::error bindingError{};
		EXPECT_FALSE(device.get().update_descriptors(undeclared, bindingError)) << "a write to a binding the layout never declared was accepted";
		EXPECT_EQ(bindingError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(layout, {}, &error), error));
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(device.get(), "the descriptor case produced native validation errors of its own");
	}

	TEST_P(decorator_test, AStaleHandleIsRefusedOnUseAndNotOnlyOnDestroy)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};

		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		const rhi::texture_handle texture = device.get().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.stale", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		ASSERT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		ASSERT_TRUE(test::ok(device.get().destroy(texture, {}, &error), error));

		const std::uint64_t before = validator_of(device.get())->failures();

		rhi::error mapError{};
		EXPECT_EQ(device.get().map(buffer, rhi::map_desc{}, mapError).data, nullptr) << "a destroyed buffer was mapped";
		EXPECT_EQ(mapError.code, rhi::error_code::eValidationFailed);

		rhi::error viewError{};
		EXPECT_FALSE(device.get().create_texture_view(texture, test::samples::full_texture_view(), viewError).is_valid())
			<< "a view was made of a destroyed texture";
		EXPECT_EQ(viewError.code, rhi::error_code::eValidationFailed);

		ASSERT_TRUE(test::ok(list.begin(error), error));
		rhi::error clearError{};
		EXPECT_FALSE(list.clear_buffer(buffer, 0, test::samples::BufferSize, 0, clearError)) << "a destroyed buffer was cleared";
		EXPECT_EQ(clearError.code, rhi::error_code::eValidationFailed);
		AZO_DISCARD(list.end(error));

		EXPECT_EQ(validator_of(device.get())->failures(), before + 3u) << "one of the three refusals came from somewhere other than this layer";
	}

	TEST_P(decorator_test, TheObjectBehindAFacadeIsReachableThroughTheLayer)
	{
		for (const rhi::validation_mode mode : { rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper })
		{
			rhi::device_desc desc = test::default_device_desc();
			desc.validation		  = mode;

			const test::device_harness harness{ current_backend(), desc };
			if (!harness.is_valid())
			{
				GTEST_SKIP() << current_backend().displayName << " has no driver here";
			}

			rhi::error error{};
			rhi::command_pool pool = harness.get().create_command_pool(test::samples::command_pool(), error);
			ASSERT_TRUE(test::ok(pool.is_valid(), error));
			rhi::command_list list = pool.allocate("azoth.rhi.test.unwrap", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			rhi::queue queue = harness.get().get_queue(rhi::queue_type::eGraphics, 0, error);
			ASSERT_TRUE(test::ok(queue.is_valid(), error));

			const azo::array<void *, 4> impls
			{
				rhi::detail_rhi::facade_builder::impl_of(harness.get()),
				rhi::detail_rhi::facade_builder::impl_of(pool),
				rhi::detail_rhi::facade_builder::impl_of(list),
				rhi::detail_rhi::facade_builder::impl_of(queue),
			};

			for (void * const impl : impls)
			{
				ASSERT_NE(impl, nullptr);
				void * const native = rhi::detail_rhi::native_impl_of(impl);

				EXPECT_EQ(rhi::detail_rhi::query_block<rhi::native_object_api>(native), nullptr) << "unwrapping stopped on something that is still a layer";

				if (mode == rhi::validation_mode::eOff)
				{
					EXPECT_EQ(native, impl) << "off there is no layer, so there is nothing to see through";
				}
				else
				{
					EXPECT_NE(native, impl) << "the layer was installed and the object behind it was not reachable";
				}
			}
		}
	}

	TEST_P(decorator_test, ACommandRecordedFromAnotherThreadIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.affinity", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error strayError{};
		bool accepted = true;
		std::thread stray(
			[&list, &strayError, &accepted]
			{
				accepted = list.begin_debug_label("azoth.rhi.test.stray", 0, strayError);
			});
		stray.join();

		EXPECT_FALSE(accepted) << "a command recorded from a thread other than the one that began the list was accepted";
		EXPECT_EQ(strayError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(test::ok(list.begin_debug_label("azoth.rhi.test.owned", 0, error), error));
		EXPECT_TRUE(test::ok(list.end_debug_label(error), error));
		EXPECT_TRUE(test::ok(list.end(error), error));
	}

	TEST_P(decorator_test, ACommandListSubmittedToAQueueOfAnotherTypeIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		rhi::queue graphics = device.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(graphics.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(rhi::queue_type::eCompute), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.wrongQueue", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };

		rhi::error submitError{};
		EXPECT_FALSE(graphics.submit(rhi::submit_desc{ .commandLists = lists }, submitError)) << "a compute list was accepted by a graphics queue";
		EXPECT_EQ(submitError.code, rhi::error_code::eValidationFailed);
	}

	TEST_P(decorator_test, AnOwnershipTransferBetweenOneQueueAndItselfIsRefused)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.selfTransfer", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		constexpr rhi::resource_state untouched{};
		constexpr rhi::resource_state settled
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		const azo::array toItself
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched,
				.after	   = untouched,
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eGraphics,
				},
			},
		};

		rhi::error selfError{};
		EXPECT_FALSE(list.barriers(rhi::barrier_batch{ .buffers = toItself }, selfError)) << "a transfer between one queue and itself was accepted";
		EXPECT_EQ(selfError.code, rhi::error_code::eValidationFailed);

		const azo::array neither
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched,
				.after	= settled,
			},
		};
		EXPECT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = neither }, error), error));

		AZO_DISCARD(list.end(error));
		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

} // namespace

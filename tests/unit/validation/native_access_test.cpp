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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/native/null_native.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class native_access_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(native_access_test);

	[[nodiscard]] rhi::resource_state untouched_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{ .use = rhi::resource_use::eDiscard };
	}

	[[nodiscard]] rhi::resource_state copy_destination_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};
	}

	[[nodiscard]] rhi::resource_state shader_read_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{
			.use	= rhi::resource_use::eSampledRead,
			.stages = rhi::stage::eFragmentShading,
		};
	}

	[[nodiscard]] bool submit_and_wait(rhi::device device, rhi::command_list & list, rhi::error & error)
	{
		const rhi::timeline_handle done = device.create_timeline(test::samples::timeline(), error);
		if (!done.is_valid())
		{
			return false;
		}

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics);
		if (!queue.is_valid())
		{
			return false;
		}

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = done,
				.value	  = 1,
			},
		};

		const bool ran = queue.submit(
							 {
								 .commandLists = lists,
								 .signals	   = signals,
								 .debugName	   = "azoth.rhi.test.nativeMutation",
							 },
							 error) &&
						 queue.wait(done, 1, test::WaitTimeoutNanoseconds, error);

		AZO_DISCARD(device.destroy(done));

		return ran;
	}

	TEST_P(native_access_test, NativeAccessIsModeInvariant)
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

			void * const facade = rhi::detail_rhi::facade_builder::impl_of(harness.get());
			ASSERT_NE(facade, nullptr);

			void * const native = rhi::detail_rhi::native_impl_of(facade);
			ASSERT_NE(native, nullptr);

			EXPECT_EQ(rhi::detail_rhi::query_block<rhi::native_object_api>(native), nullptr) << "resolving stopped on a layer and not on the backend";

			if (mode == rhi::validation_mode::eOff)
			{
				EXPECT_EQ(native, facade) << "off there is no layer, so there is nothing to resolve through";
			}
			else
			{
				EXPECT_NE(native, facade) << "the layer was installed and the backend's own object was not reached";
			}

			const auto * published = rhi::detail_rhi::query_block<rhi::core_device_api>(native);
			ASSERT_NE(published, nullptr) << "unwrapping reached something that publishes no core device block";

			EXPECT_EQ(rhi::detail_rhi::native_impl_of(facade, *published), native) << "the checked resolve refused the backend's own device";

			const rhi::core_device_api impostor{};
			EXPECT_EQ(rhi::detail_rhi::native_impl_of(facade, impostor), nullptr) << "a device that publishes another table was accepted";

			EXPECT_EQ(published->getGraphicsApiId(native), current_backend().id) << "the object behind the facade belongs to a different backend";
		}
	}

	TEST_P(native_access_test, EveryKindOfObjectIsReachedTheSameWay)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eDeveloper;

		const test::device_harness harness{ current_backend(), desc };
		ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));

		rhi::error error{};
		rhi::command_pool pool = harness.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.nativeAccess", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		void * const poolFacade = rhi::detail_rhi::facade_builder::impl_of(pool);
		void * const listFacade = rhi::detail_rhi::facade_builder::impl_of(list);

		EXPECT_EQ(rhi::detail_rhi::query_block<rhi::native_object_api>(rhi::detail_rhi::native_impl_of(poolFacade)), nullptr);
		EXPECT_EQ(rhi::detail_rhi::query_block<rhi::native_object_api>(rhi::detail_rhi::native_impl_of(listFacade)), nullptr);
		EXPECT_NE(rhi::detail_rhi::native_impl_of(poolFacade), poolFacade);
		EXPECT_NE(rhi::detail_rhi::native_impl_of(listFacade), listFacade);

		const auto * poolBlock = rhi::detail_rhi::query_block<rhi::command_pool_api>(rhi::detail_rhi::native_impl_of(poolFacade));
		const auto * listBlock = rhi::detail_rhi::query_block<rhi::render_command_api>(rhi::detail_rhi::native_impl_of(listFacade));
		ASSERT_NE(poolBlock, nullptr);
		ASSERT_NE(listBlock, nullptr);

		EXPECT_EQ(rhi::detail_rhi::native_impl_of(poolFacade, *poolBlock), rhi::detail_rhi::native_impl_of(poolFacade));
		EXPECT_EQ(rhi::detail_rhi::native_impl_of(listFacade, *listBlock), rhi::detail_rhi::native_impl_of(listFacade));

		EXPECT_EQ(rhi::detail_rhi::native_impl_of(poolFacade, *listBlock), nullptr) << "a command pool answered to a command list's table";
		EXPECT_EQ(rhi::detail_rhi::native_impl_of(listFacade, *poolBlock), nullptr) << "a command list answered to a command pool's table";
	}

	TEST_P(native_access_test, ANativeMutationMovesOnlyTheSubresourcesItNamed)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array wholeToCopy
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = {},
				.range	   = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = wholeToCopy }, error), error));

		constexpr rhi::texture_subresource_range secondMip
		{
			.aspects	= rhi::texture_aspect::eColor,
			.baseMip	= 1,
			.mipCount	= 1,
			.baseLayer	= 0,
			.layerCount = 1,
		};

		const azo::array touched
		{
			rhi::native_touched_texture{
				.texture	= texture,
				.access		= rhi::native_mutation_access::eReadWrite,
				.range		= secondMip,
				.finalState = shader_read_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{ .textures = touched }, [](const rhi::native::null_command_list_view &) {}, error),
			error));

		constexpr rhi::texture_subresource_range firstMip
		{
			.aspects	= rhi::texture_aspect::eColor,
			.baseMip	= 0,
			.mipCount	= 1,
			.baseLayer	= 0,
			.layerCount = 1,
		};

		const azo::array untouchedOnward
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = copy_destination_state(),
				.after	   = shader_read_state(),
				.ownership = {},
				.range	   = firstMip,
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = untouchedOnward }, error), error))
			<< "a mip the native scope never named lost the state this recording left it in";

		const azo::array staleOnTouched
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = copy_destination_state(),
				.after	   = shader_read_state(),
				.ownership = {},
				.range	   = secondMip,
			},
		};

		rhi::error staleError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .textures = staleOnTouched }, staleError))
			<< "the mip the native scope declared kept its old state, so the declared range was never read";
		EXPECT_EQ(staleError.code, rhi::error_code::eValidationFailed);

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(native_access_test, DiscardReplacesOnlyTheNamedRecordedSubresources)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array wholeToCopy
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = untouched_state(),
				.after	 = copy_destination_state(),
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = wholeToCopy }, error), error));

		constexpr rhi::texture_subresource_range firstMip
		{
			.aspects	= rhi::texture_aspect::eColor,
			.baseMip	= 0,
			.mipCount	= 1,
			.baseLayer	= 0,
			.layerCount = 1,
		};

		constexpr rhi::texture_subresource_range secondMip
		{
			.aspects	= rhi::texture_aspect::eColor,
			.baseMip	= 1,
			.mipCount	= 1,
			.baseLayer	= 0,
			.layerCount = 1,
		};

		const azo::array discarded
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = untouched_state(),
				.after	 = shader_read_state(),
				.range	 = firstMip,
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = discarded }, error), error));

		const azo::array stale
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copy_destination_state(),
				.after	 = shader_read_state(),
				.range	 = firstMip,
			},
		};
		rhi::error staleError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .textures = stale }, staleError));
		EXPECT_EQ(staleError.code, rhi::error_code::eValidationFailed);

		const azo::array untouched
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = copy_destination_state(),
				.after	 = shader_read_state(),
				.range	 = secondMip,
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = untouched }, error), error));
		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(native_access_test, DiscardAcceptsSubmittedBufferAndTextureStates)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		const azo::array buffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};

		const azo::array textures
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = untouched_state(),
				.after	 = copy_destination_state(),
				.range	 = test::samples::whole_color_range(),
			},
		};
		{
			test::recording first(dev());
			ASSERT_TRUE(test::ok(first.is_recording(), first.get_error()));
			ASSERT_TRUE(test::ok(first.list().barriers(
									 rhi::barrier_batch{
										 .buffers  = buffers,
										 .textures = textures,
									 },
									 error),
				error));
			ASSERT_TRUE(first.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), first.list(), error), error));
		}

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));
		EXPECT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = buffers }, error), error));
		EXPECT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .textures = textures }, error), error));
		EXPECT_TRUE(next.end());
		EXPECT_TRUE(test::ok(submit_and_wait(dev(), next.list(), error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, DiscardDoesNotBypassQueueOwnership)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "ownership bookkeeping without native queue transfers");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
		const azo::array release
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = {
					.op			 = rhi::ownership_op::eRelease,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = release }, error), error));

		rhi::error ownershipError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = release }, ownershipError));
		EXPECT_EQ(ownershipError.code, rhi::error_code::eValidationFailed);
		EXPECT_NE(std::string_view(ownershipError.message).find("does not own"), std::string_view::npos);
		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ABarrierNamingWhatANativeMutationDeclaredIsAccepted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer	  = dev().create_buffer(test::samples::storage_buffer(), error);
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array buffersToCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};

		const azo::array texturesToCopy
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = {},
				.range	   = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(
								 rhi::barrier_batch{
									 .memory   = {},
									 .buffers  = buffersToCopy,
									 .textures = texturesToCopy,
								 },
								 error),
			error));

		const azo::array touchedBuffers
		{
			rhi::native_touched_buffer{
				.buffer		= buffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		const azo::array touchedTextures
		{
			rhi::native_touched_texture{
				.texture	= texture,
				.access		= rhi::native_mutation_access::eReadWrite,
				.range		= test::samples::whole_color_range(),
				.finalState = shader_read_state(),
			},
		};

		bool recorded = false;
		ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{
									 .buffers  = touchedBuffers,
									 .textures = touchedTextures,
								 },
								 [&recorded](const rhi::native::null_command_list_view &)
								 {
									 recorded = true;
								 },
								 error),
			error));
		EXPECT_TRUE(recorded) << "the callback the scope brackets never ran";

		const azo::array buffersOnward
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = shader_read_state(),
				.after	= copy_destination_state(),
			},
		};

		const azo::array texturesOnward
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = shader_read_state(),
				.after	   = copy_destination_state(),
				.ownership = {},
				.range	   = test::samples::whole_color_range(),
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(
								 rhi::barrier_batch{
									 .memory   = {},
									 .buffers  = buffersOnward,
									 .textures = texturesOnward,
								 },
								 error),
			error))
			<< "a barrier naming exactly what the native scope declared was refused, so the declaration is not read";

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ABarrierNamingTheStateFromBeforeANativeMutationIsRefused)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer		= buffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
			error));

		const azo::array stale
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copy_destination_state(),
				.after	= shader_read_state(),
			},
		};

		rhi::error staleError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = stale }, staleError))
			<< "a barrier restating the state from before the native scope was accepted";
		EXPECT_TRUE(test::error_is_populated(staleError));

		AZO_DISCARD(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ALaterRecordingIsCheckedAgainstWhatTheNativeMutationDeclared)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle named	  = dev().create_buffer(test::samples::storage_buffer(), error);
		const rhi::buffer_handle misnamed = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(named.is_valid(), error));
		ASSERT_TRUE(test::ok(misnamed.is_valid(), error));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer		= named,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
			rhi::native_touched_buffer{
				.buffer		= misnamed,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		{
			test::recording moving(dev());
			ASSERT_TRUE(test::ok(moving.is_recording(), moving.get_error()));
			ASSERT_TRUE(test::ok(moving.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));
			ASSERT_TRUE(moving.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), moving.list(), error), error));
		}

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));

		const azo::array onward
		{
			rhi::buffer_barrier{
				.buffer = named,
				.before = shader_read_state(),
				.after	= copy_destination_state(),
			},
		};
		EXPECT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error))
			<< "a new recording refused a barrier naming what the native scope in the previous one declared";

		const azo::array cleared
		{
			rhi::buffer_barrier{
				.buffer = misnamed,
				.before = copy_destination_state(),
				.after	= copy_destination_state(),
			},
		};

		rhi::error clearedError{};
		ASSERT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = cleared }, error), error));
		ASSERT_TRUE(next.end());
		EXPECT_FALSE(submit_and_wait(dev(), next.list(), clearedError))
			<< "a submitted recording took a state the native scope had already moved the resource out of";
		EXPECT_TRUE(test::error_is_populated(clearedError));
		EXPECT_TRUE(test::ok(dev().destroy(misnamed, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(named, {}, &error), error));
	}

	TEST_P(native_access_test, ABarrierAfterANativeMutationWithAnUnknownFinalStateIsTrusted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array toCopy
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = untouched_state(),
					.after	= copy_destination_state(),
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));

			const azo::array touched
			{
				rhi::native_touched_buffer{
					.buffer			   = buffer,
					.access			   = rhi::native_mutation_access::eReadWrite,
					.finalStateUnknown = true,
				},
			};
			ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));

			const azo::array named
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = shader_read_state(),
					.after	= copy_destination_state(),
				},
			};
			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = named }, error), error))
				<< "a barrier after a native scope that declared its final state unknown was refused, so the caller cannot say where it left the resource";

			const azo::array stale
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = shader_read_state(),
					.after	= shader_read_state(),
				},
			};
			rhi::error staleError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = stale }, staleError))
				<< "tracking did not resume after the barrier that named the unknown state";
			EXPECT_TRUE(test::error_is_populated(staleError));

			ASSERT_TRUE(recording.end());
			EXPECT_TRUE(test::ok(submit_and_wait(dev(), recording.list(), error), error))
				<< "submit checked the trusted barrier against the state the resource held before the native scope";
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ALaterRecordingAfterAnUnknownFinalStateIsTrusted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		{
			test::recording moving(dev());
			ASSERT_TRUE(test::ok(moving.is_recording(), moving.get_error()));

			const azo::array toCopy
			{
				rhi::texture_barrier{
					.texture = texture,
					.before	 = untouched_state(),
					.after	 = copy_destination_state(),
					.range	 = test::samples::whole_color_range(),
				},
			};
			ASSERT_TRUE(test::ok(moving.list().barriers(rhi::barrier_batch{ .textures = toCopy }, error), error));

			const azo::array touched
			{
				rhi::native_touched_texture{
					.texture		   = texture,
					.access			   = rhi::native_mutation_access::eReadWrite,
					.finalStateUnknown = true,
					.range			   = test::samples::whole_color_range(),
				},
			};
			ASSERT_TRUE(test::ok(moving.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .textures = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));
			ASSERT_TRUE(moving.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), moving.list(), error), error));
		}

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));

		const azo::array onward
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = shader_read_state(),
				.after	 = copy_destination_state(),
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .textures = onward }, error), error));
		ASSERT_TRUE(next.end());
		EXPECT_TRUE(test::ok(submit_and_wait(dev(), next.list(), error), error))
			<< "a later submit checked its barrier against the state from before a native scope that declared its final state unknown";

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(native_access_test, AListSubmittedWithOneThatLeftAnUnknownFinalStateIsTrusted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording moving(dev());
		ASSERT_TRUE(test::ok(moving.is_recording(), moving.get_error()));
		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer			   = buffer,
				.access			   = rhi::native_mutation_access::eReadWrite,
				.finalStateUnknown = true,
			},
		};
		ASSERT_TRUE(test::ok(moving.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
			error));
		ASSERT_TRUE(moving.end());

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));
		const azo::array onward
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = shader_read_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error));
		ASSERT_TRUE(next.end());

		const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(done.is_valid(), error));
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
		ASSERT_TRUE(queue.is_valid());

		azo::array<const rhi::command_list *, 2> lists{ &moving.list(), &next.list() };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = done,
				.value	  = 1,
			},
		};
		EXPECT_TRUE(test::ok(queue.submit(
								 {
									 .commandLists = lists,
									 .signals	   = signals,
									 .debugName	   = "azoth.rhi.test.nativeMutation",
								 },
								 error) &&
								 queue.wait(done, 1, test::WaitTimeoutNanoseconds, error),
			error))
			<< "a submit checked the second list against the unknown state the first list's native scope left";

		EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, GenerateMipsAfterAnUnknownFinalStateWaitsForABarrier)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopy
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = untouched_state(),
				.after	 = copy_destination_state(),
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopy }, error), error));

		const azo::array touched
		{
			rhi::native_touched_texture{
				.texture		   = texture,
				.access			   = rhi::native_mutation_access::eReadWrite,
				.finalStateUnknown = true,
				.range			   = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{ .textures = touched }, [](const rhi::native::null_command_list_view &) {}, error),
			error));

		rhi::error refused{};
		EXPECT_FALSE(recording.list().generate_mips(texture, refused)) << "generateMips trusted a state no barrier had named since the native scope";
		EXPECT_TRUE(test::error_is_populated(refused));

		const rhi::resource_state copySource
		{
			.use	= rhi::resource_use::eCopySrc,
			.stages = rhi::stage::eCopy,
		};
		const azo::array named
		{
			rhi::texture_barrier{
				.texture = texture,
				.before	 = shader_read_state(),
				.after	 = copySource,
				.range	 = test::samples::whole_color_range(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = named }, error), error));
		EXPECT_TRUE(test::ok(recording.list().generate_mips(texture, error), error)) << "generateMips refused a chain a barrier had just named";

		AZO_DISCARD(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(native_access_test, ARefusedDestroyKeepsTheArrivalStateTheRecordHeld)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		rhi::swapchain swapchain = dev().create_swapchain(
			rhi::swapchain_desc{
				.width	= 64,
				.height = 64,
			},
			error);
		if (!swapchain.is_valid())
		{
			GTEST_SKIP() << "no swapchain without a surface on this backend: " << test::describe(error);
		}

		const rhi::texture_handle backBuffer = swapchain.get_back_buffer(0);
		ASSERT_TRUE(backBuffer.is_valid()) << "the swapchain handed out no back buffer";

		const azo::array touched
		{
			rhi::native_touched_texture{
				.texture	= backBuffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.range		= test::samples::whole_color_range(),
				.finalState = shader_read_state(),
			},
		};

		{
			test::recording moving(dev());
			ASSERT_TRUE(test::ok(moving.is_recording(), moving.get_error()));
			ASSERT_TRUE(test::ok(moving.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .textures = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));
			ASSERT_TRUE(moving.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), moving.list(), error), error));
		}

		rhi::error refused{};
		ASSERT_FALSE(dev().destroy(backBuffer, {}, &refused)) << "the backend accepted a destroy of a handle it lends out and still owns";
		EXPECT_TRUE(test::error_is_populated(refused));

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));

		const azo::array stale
		{
			rhi::texture_barrier{
				.texture = backBuffer,
				.before	 = copy_destination_state(),
				.after	 = copy_destination_state(),
				.range	 = test::samples::whole_color_range(),
			},
		};

		rhi::error staleError{};
		ASSERT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .textures = stale }, error), error));
		ASSERT_TRUE(next.end());
		EXPECT_FALSE(submit_and_wait(dev(), next.list(), staleError)) << "the refused destroy dropped the arrival state the native scope had declared";
		EXPECT_TRUE(test::error_is_populated(staleError));
	}

	TEST_P(native_access_test, ANativeMutationMovesNothingUntilItsListIsSubmitted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer		= buffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		{
			test::recording discarded(dev());
			ASSERT_TRUE(test::ok(discarded.is_recording(), discarded.get_error()));
			ASSERT_TRUE(test::ok(discarded.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));
			ASSERT_TRUE(discarded.end());
		}

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));

		const azo::array onward
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		EXPECT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error))
			<< "a native scope in a list that was never submitted changed the device's recorded state of the buffer";

		AZO_DISCARD(next.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, AReadOnlyTouchLeavesTheTrackedStateAlone)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer = buffer,
				.access = rhi::native_mutation_access::eReadOnly,
			},
		};

		ASSERT_TRUE(test::ok(recording.list().modify_native<rhi::null_api>(
								 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
			error));

		const azo::array onward
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copy_destination_state(),
				.after	= shader_read_state(),
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error))
			<< "a read-only touch overwrote the state the last barrier left";

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ASubmittedBarrierCarriesTheStateItLeftForTheNextRecording)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer		= buffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		{
			test::recording arriving(dev());
			ASSERT_TRUE(test::ok(arriving.is_recording(), arriving.get_error()));
			ASSERT_TRUE(test::ok(arriving.list().modify_native<rhi::null_api>(
									 rhi::native_mutation_desc{ .buffers = touched }, [](const rhi::native::null_command_list_view &) {}, error),
				error));
			ASSERT_TRUE(arriving.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), arriving.list(), error), error));
		}

		{
			test::recording moving(dev());
			ASSERT_TRUE(test::ok(moving.is_recording(), moving.get_error()));
			const azo::array onward
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = shader_read_state(),
					.after	= copy_destination_state(),
				},
			};
			ASSERT_TRUE(test::ok(moving.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error));
			ASSERT_TRUE(moving.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), moving.list(), error), error));
		}

		test::recording next(dev());
		ASSERT_TRUE(test::ok(next.is_recording(), next.get_error()));

		const azo::array onward
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copy_destination_state(),
				.after	= shader_read_state(),
			},
		};
		EXPECT_TRUE(test::ok(next.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error))
			<< "a submitted barrier's after-state never reached the device record, so the next recording was held to the state before it";

		AZO_DISCARD(next.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, AQueueThatAcquiresWhatAnotherReleasedToItIsAccepted)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording releasing(dev(), rhi::queue_type::eGraphics);
			ASSERT_TRUE(test::ok(releasing.is_recording(), releasing.get_error()));

			const azo::array handOver
			{
				rhi::buffer_barrier{
					.buffer	   = buffer,
					.before	   = untouched_state(),
					.after	   = copy_destination_state(),
					.ownership = {
						.op			 = rhi::ownership_op::eRelease,
						.counterpart = rhi::queue_type::eCompute,
					},
				},
			};
			ASSERT_TRUE(test::ok(releasing.list().barriers(rhi::barrier_batch{ .buffers = handOver }, error), error));
			ASSERT_TRUE(releasing.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), releasing.list(), error), error));
		}

		test::recording acquiring(dev(), rhi::queue_type::eCompute);
		ASSERT_TRUE(test::ok(acquiring.is_recording(), acquiring.get_error()));

		const azo::array takeOver
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = copy_destination_state(),
				.after	   = shader_read_state(),
				.ownership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eGraphics,
				},
			},
		};
		EXPECT_TRUE(test::ok(acquiring.list().barriers(rhi::barrier_batch{ .buffers = takeOver }, error), error))
			<< "the queue the release handed the buffer to was refused when it acquired it";

		AZO_DISCARD(acquiring.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(native_access_test, ANativeMutationNamingARetiredHandleIsRefused)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();
		AZO_RHI_REQUIRE_CAP(is_null_backend(), "recording against the Null API tag");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array touched
		{
			rhi::native_touched_buffer{
				.buffer		= buffer,
				.access		= rhi::native_mutation_access::eReadWrite,
				.finalState = shader_read_state(),
			},
		};

		bool recorded = false;
		rhi::error retiredError{};
		EXPECT_FALSE(recording.list().modify_native<rhi::null_api>(rhi::native_mutation_desc{ .buffers = touched },
			[&recorded](const rhi::native::null_command_list_view &)
			{
				recorded = true;
			},
			retiredError))
			<< "a scope declaring a handle this device has taken back was opened";
		EXPECT_FALSE(recorded) << "the callback ran against a resource that no longer exists";
		EXPECT_TRUE(test::error_is_populated(retiredError));

		EXPECT_TRUE(recording.end());
	}

} // namespace

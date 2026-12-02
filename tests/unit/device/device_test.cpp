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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class device_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(device_test);

	TEST_P(device_test, ReportsTheBackendThatCreatedIt)
	{
		EXPECT_EQ(dev().get_graphics_api_id(), current_backend().id);
		EXPECT_EQ(dev().get_graphics_api_name(), std::string_view{ current_backend().displayName });
	}

	TEST_P(device_test, CapsAndAdapterAgreeOnWhichBackendThisIs)
	{
		EXPECT_EQ(caps().apiId, current_backend().id);
		EXPECT_EQ(dev().get_adapter_info().apiId, current_backend().id);
	}

	TEST_P(device_test, ASparseTierComesWithATileSizeToBindWith)
	{
		if (caps().sparseTier == rhi::sparse_tier::eNone)
		{
			GTEST_SKIP() << "this device binds no sparse memory";
		}

		EXPECT_GT(caps().sparseTileSizeBytes, 0u) << "this device reports a sparse tier but no tile size, so nothing can be sized against it";
	}

	TEST_P(device_test, TheDescriptorLimitsAreFilledIn)
	{
		EXPECT_GT(caps().maxDescriptorSets, 0u) << "maxDescriptorSets reads zero";
		EXPECT_GT(caps().maxDescriptorsPerSet, 0u) << "maxDescriptorsPerSet reads zero";
	}

	TEST_P(device_test, TheBufferAlignmentsAreFilledIn)
	{
		EXPECT_GE(caps().minUniformBufferOffsetAlignment, 1u) << "minUniformBufferOffsetAlignment reads zero, which is not an alignment";
		EXPECT_GE(caps().minStorageBufferOffsetAlignment, 1u) << "minStorageBufferOffsetAlignment reads zero, which is not an alignment";
		EXPECT_GE(caps().minTexelBufferOffsetAlignment, 1u) << "minTexelBufferOffsetAlignment reads zero, which is not an alignment";
		EXPECT_GE(caps().optimalBufferCopyOffsetAlignment, 1u) << "optimalBufferCopyOffsetAlignment reads zero, which is not an alignment";
		EXPECT_GE(caps().optimalBufferCopyRowPitchAlignment, 1u) << "optimalBufferCopyRowPitchAlignment reads zero, which is not an alignment";
	}

	TEST_P(device_test, CapsAndAdapterAreStableReferencesRatherThanTemporaries)
	{
		const rhi::device_caps & first	= dev().get_caps();
		const rhi::device_caps & second = dev().get_caps();
		EXPECT_EQ(&first, &second);

		const rhi::adapter_info & firstAdapter	= dev().get_adapter_info();
		const rhi::adapter_info & secondAdapter = dev().get_adapter_info();
		EXPECT_EQ(&firstAdapter, &secondAdapter);
	}

	TEST_P(device_test, DescribesItsAdapter)
	{
		const rhi::adapter_info & adapter = dev().get_adapter_info();

		ASSERT_NE(adapter.name, nullptr) << "the adapter has no name to log or show a user";
		EXPECT_GT(std::string_view{ adapter.name }.size(), 0u);
	}

	TEST_P(device_test, ReportsTheDeviceIdentityAnImporterWouldMatchOn)
	{
		const rhi::adapter_info & adapter = dev().get_adapter_info();

		const auto anySet = [](const auto & bytes)
		{
			return std::ranges::any_of(bytes,
				[](const std::uint8_t byte)
				{
					return byte != 0;
				});
		};

		if (current_backend().id == rhi::vulkan_api::Id)
		{
			EXPECT_TRUE(anySet(adapter.deviceUUID)) << "Vulkan reported an all-zero device UUID";
			EXPECT_TRUE(anySet(adapter.driverUUID)) << "Vulkan reported an all-zero driver UUID";
		}

		if (adapter.deviceLUIDValid)
		{
			EXPECT_TRUE(anySet(adapter.deviceLUID)) << "the adapter claims a valid LUID and reported all zeroes for it";
		}

		const rhi::adapter_uuid_string deviceText = rhi::format_adapter_uuid(adapter.deviceUUID);
		EXPECT_EQ(std::string_view{ deviceText.data() }.size(), 36u) << "an adapter UUID did not format to the canonical 8-4-4-4-12 length";
		EXPECT_EQ(deviceText.at(8), '-');
		EXPECT_EQ(deviceText.at(13), '-');
		EXPECT_EQ(deviceText.at(18), '-');
		EXPECT_EQ(deviceText.at(23), '-');

		const rhi::adapter_luid_string luidText = rhi::format_adapter_luid(adapter.deviceLUID);
		EXPECT_EQ(std::string_view{ luidText.data() }.size(), 16u) << "an adapter LUID did not format to sixteen hexadecimal digits";
	}

	TEST_P(device_test, HasTheGraphicsQueueItWasCreatedWith)
	{
		ASSERT_GE(dev().get_queue_count(rhi::queue_type::eGraphics), 1u);

		rhi::error error{};
		const rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));
		EXPECT_EQ(queue.get_type(), rhi::queue_type::eGraphics);
	}

	TEST_P(device_test, ResolvesEveryQueueIndexItClaimsToHave)
	{
		for (const rhi::queue_type type : { rhi::queue_type::eGraphics, rhi::queue_type::eCompute, rhi::queue_type::eCopy })
		{
			const std::uint32_t count = dev().get_queue_count(type);
			for (std::uint32_t index = 0; index < count; ++index)
			{
				rhi::error error{};
				const rhi::queue queue = dev().get_queue(type, index, error);
				EXPECT_TRUE(test::ok(queue.is_valid(), error)) << "queue index " << index << " of " << count << " did not resolve";
				EXPECT_EQ(queue.get_type(), type);
			}
		}
	}

	TEST_P(device_test, RejectsAQueueIndexPastWhatItReports)
	{
		const std::uint32_t outOfRange = dev().get_queue_count(rhi::queue_type::eGraphics);

		rhi::error error{};
		const rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, outOfRange, error);

		EXPECT_FALSE(queue.is_valid());
		EXPECT_TRUE(test::error_is_populated(error));
	}

	TEST_P(device_test, AQueueThatFailedToResolveIsInertRatherThanDangerous)
	{
		const rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, dev().get_queue_count(rhi::queue_type::eGraphics));
		ASSERT_FALSE(queue.is_valid());

		EXPECT_FALSE(rhi::queue{}.is_valid());
	}

	TEST_P(device_test, ReportsFormatSupportForTheFormatItWasAsked)
	{
		for (const rhi::format format : { rhi::format::eRGBA8UNorm, rhi::format::eBGRA8Srgb, rhi::format::eD32Float, rhi::format::eR32Float })
		{
			const rhi::format_support support = dev().get_format_support(format);
			EXPECT_EQ(support.format, format) << "format support came back describing a different format";
		}
	}

	TEST_P(device_test, ReportsNoSupportForTheUndefinedFormat)
	{
		const rhi::format_support support = dev().get_format_support(rhi::format::eUndefined);

		EXPECT_FALSE(support.sampled);
		EXPECT_FALSE(support.storage);
		EXPECT_FALSE(support.colorAttachment);
		EXPECT_FALSE(support.depthStencilAttachment);
	}

	TEST_P(device_test, StartsWithNoNativeValidationErrors)
	{
		const rhi::validation_message_counts counts = dev().get_validation_message_counts();
		EXPECT_EQ(counts.errors, 0u) << "the device reported native validation errors before the test did anything";
	}

	TEST_P(device_test, AnswersForValidationCountsWhetherOrNotItCanCountThem)
	{
		const rhi::device_caps & caps				= dev().get_caps();
		const rhi::validation_message_counts counts = dev().get_validation_message_counts();

		if (!caps.reportsValidationMessageCounts)
		{
			EXPECT_EQ(counts.errors, 0u) << "a device that reports no counts returned a non-zero one";
			EXPECT_EQ(counts.warnings, 0u);
		}
	}

	TEST_P(device_test, CollectGarbageSucceedsWithNothingToCollect)
	{
		rhi::error error{};
		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(device_test, CollectGarbageReachesEveryKindADeferredDestroyCanQueueUnder)
	{
		rhi::error error{};

		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const rhi::sampler_handle sampler = dev().create_sampler(test::samples::linear_sampler(), error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error));

		const test::samples::uniform_layout setLayout{};
		const rhi::descriptor_set_layout_handle layout = dev().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout{ layout };
		const rhi::pipeline_layout_handle pipeline = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(pipeline.is_valid(), error));

		const rhi::binary_semaphore_handle semaphore = dev().create_binary_semaphore(rhi::binary_semaphore_desc{}, error);
		ASSERT_TRUE(test::ok(semaphore.is_valid(), error));

		const rhi::destroy_desc retired
		{
			.policy = rhi::destroy_policy::eDeferUntilSafe,
			.safeAfter =
				rhi::retire_point{
					.timeline = timeline,
					.value	  = 0,
				},
		};

		EXPECT_TRUE(test::ok(dev().destroy(view, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampler, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(pipeline, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(layout, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(semaphore, retired, &error), error));

		EXPECT_TRUE(test::ok(dev().collect_garbage(timeline, 0, error), error));
		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));

		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(device_test, EveryFacadeWithADefaultConstructorReportsWhetherItIsUsable)
	{
		EXPECT_FALSE(rhi::queue{}.is_valid());
		EXPECT_FALSE(rhi::command_pool{}.is_valid());
		EXPECT_FALSE(rhi::command_list{}.is_valid());
		EXPECT_FALSE(rhi::descriptor_arena{}.is_valid());
		EXPECT_FALSE(rhi::swapchain{}.is_valid());
		EXPECT_FALSE(rhi::device{}.is_valid());
		EXPECT_FALSE(rhi::unique_device{}.is_valid());

		EXPECT_TRUE(dev().is_valid());
	}

	TEST_P(device_test, ADeviceGrantsNoOptionalFeatureThatWasNotDeclared)
	{
		static constexpr azo::array everyFeature
		{
			rhi::device_feature::eTimestampQueries,
			rhi::device_feature::eSamplerAnisotropy,
			rhi::device_feature::eIndependentBlend,
			rhi::device_feature::eDepthBounds,
			rhi::device_feature::ePipelineStatisticsQueries,
			rhi::device_feature::eMultiDrawIndirect,
			rhi::device_feature::eDrawIndirectFirstInstance,
			rhi::device_feature::eShaderDrawParameters,
			rhi::device_feature::eSparseResources,
			rhi::device_feature::eSparseBuffers,
			rhi::device_feature::eSparseTextures,
			rhi::device_feature::eSparseVolumes,
			rhi::device_feature::eTextureViewSwizzle,
			rhi::device_feature::eMultiPlanarFormats,
			rhi::device_feature::eSamplerYcbcrConversion,
			rhi::device_feature::eTextureCubeArray,
		};

		rhi::device_desc silent	 = make_device_desc();
		silent.requiredFeatures	 = {};
		silent.preferredFeatures = {};

		test::device_harness undeclared(current_backend(), silent);
		if (!undeclared.is_valid())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(undeclared.get_error());
		}

		const rhi::device_caps & granted = undeclared.get().get_caps();
		for (const rhi::device_feature feature : everyFeature)
		{
			EXPECT_FALSE(granted.supports(feature)) << "a device granted an optional feature nobody asked for";
		}

		EXPECT_EQ(granted.sparseTier, rhi::sparse_tier::eNone) << "sparse is a ladder, so an undeclared device sits at the bottom of it, not partway up";

		const rhi::device_caps & declared = caps();
		const bool anyGranted			  = std::ranges::any_of(everyFeature,
			[&declared](const rhi::device_feature feature) AZO_NOEXCEPT
			{
				return declared.supports(feature);
			});

		for (const rhi::device_feature feature : everyFeature)
		{
			EXPECT_TRUE(declared.supports(feature) || !granted.supports(feature))
				<< "a feature was granted to the device that did not ask and withheld from the one that did";
		}

		if (!anyGranted)
		{
			GTEST_SKIP() << "this adapter exposes none of the declarable features, so there is nothing to have been granted";
		}
	}

	TEST_P(device_test, TheTimestampCapsThatHaveNoFeatureOfTheirOwnFollowTheOneThatDoes)
	{
		rhi::device_desc silent	 = make_device_desc();
		silent.requiredFeatures	 = {};
		silent.preferredFeatures = {};

		const test::device_harness undeclared(current_backend(), silent);
		if (!undeclared.is_valid())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(undeclared.get_error());
		}

		const rhi::device_caps & withheld = undeclared.get().get_caps();
		EXPECT_FALSE(withheld.supportsTimestampQueries) << "timestamp queries were granted to a device that declared nothing";
		EXPECT_FALSE(withheld.supportsTimestampWritesInScope) << "a device with no timestamp queries still offers to write one inside a scope";
		EXPECT_FALSE(withheld.supportsTimestampCalibration) << "a device with no timestamp queries still offers to correlate their clocks";
		EXPECT_FALSE(withheld.supportsOrderedTimestamps) << "a device with no timestamp queries still offers to order a pair of them";

		// The shared device requests timestamp queries. Every other timestamp capability depends on them.
		const rhi::device_caps & granted = caps();
		EXPECT_TRUE(granted.supportsTimestampQueries || !granted.supportsTimestampWritesInScope);
		EXPECT_TRUE(granted.supportsTimestampQueries || !granted.supportsTimestampCalibration);
		EXPECT_TRUE(granted.supportsTimestampQueries || !granted.supportsOrderedTimestamps);
	}

	TEST_P(device_test, ARequiredFeatureTheDeviceCannotGiveRefusesCreation)
	{
		static constexpr azo::array everyFeature
		{
			rhi::device_feature::eTimestampQueries,
			rhi::device_feature::eSamplerAnisotropy,
			rhi::device_feature::eIndependentBlend,
			rhi::device_feature::eDepthBounds,
			rhi::device_feature::ePipelineStatisticsQueries,
			rhi::device_feature::eMultiDrawIndirect,
			rhi::device_feature::eDrawIndirectFirstInstance,
			rhi::device_feature::eShaderDrawParameters,
			rhi::device_feature::eSparseResources,
			rhi::device_feature::eSparseBuffers,
			rhi::device_feature::eSparseTextures,
			rhi::device_feature::eSparseVolumes,
			rhi::device_feature::eTextureViewSwizzle,
			rhi::device_feature::eMultiPlanarFormats,
			rhi::device_feature::eSamplerYcbcrConversion,
			rhi::device_feature::eTextureCubeArray,
		};

		const rhi::device_caps & available = caps();
		// NOLINTNEXTLINE(readability-qualified-auto): this array iterator is a raw pointer on libc++ and not on MSVC.
		const auto missing = std::ranges::find_if(everyFeature,
			[&available](const rhi::device_feature feature) AZO_NOEXCEPT
			{
				return !available.supports(feature);
			});

		if (missing == everyFeature.end())
		{
			GTEST_SKIP() << "this adapter has every declarable feature, so none can be required and refused";
		}

		const azo::array<rhi::device_feature, 1> required{ *missing };
		rhi::device_desc desc = make_device_desc();
		desc.requiredFeatures = required;

		const test::device_harness impossible(current_backend(), desc);

		EXPECT_FALSE(impossible.is_valid()) << "a device came up without a feature the caller said it required";
		EXPECT_EQ(impossible.get_error().code, rhi::error_code::eUnsupportedFeature);
		EXPECT_NE(impossible.get_error().message, nullptr) << "a refusal has to say which feature could not be met";
	}

	TEST_P(device_test, TwoDevicesOnTheSameBackendAreIndependent)
	{
		test::device_harness second(current_backend(), make_device_desc());
		if (!second.is_valid())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(second.get_error());
		}

		rhi::error error{};
		const rhi::buffer_handle fromFirst = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(fromFirst.is_valid(), error));

		const rhi::buffer_handle fromSecond = second.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(fromSecond.is_valid(), error));

		if (test::ValidatesHandles)
		{
			rhi::error foreignError{};
			EXPECT_FALSE(second.get().destroy(fromFirst, {}, &foreignError)) << "one device accepted a handle minted by another";
		}

		EXPECT_TRUE(test::ok(dev().destroy(fromFirst, {}, &error), error));
		EXPECT_TRUE(test::ok(second.get().destroy(fromSecond, {}, &error), error));
	}

	TEST_P(device_test, RefusesADeviceThatCouldNotHoldOneOpenCommandList)
	{
		rhi::device_desc desc			 = make_device_desc();
		desc.maxOpenCommandListsPerQueue = 0;

		const test::device_harness impossible(current_backend(), desc);

		EXPECT_FALSE(impossible.is_valid()) << "a device came up that could not hold a single open command list";
		EXPECT_EQ(impossible.get_error().code, rhi::error_code::eInvalidArgument);
		EXPECT_NE(impossible.get_error().message, nullptr) << "a refusal has to say what was wrong with the setting";
	}

	TEST_P(device_test, ReportsWhetherItBoundsHowManyCommandListsStayOpen)
	{
		constexpr std::uint32_t bound = 16;

		rhi::device_desc desc			 = make_device_desc();
		desc.maxOpenCommandListsPerQueue = bound;

		const test::device_harness bounded(current_backend(), desc);
		if (!bounded.is_valid())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(bounded.get_error());
		}

		const std::uint32_t reported = bounded.get().get_caps().maxOpenCommandListsPerQueue;

		EXPECT_TRUE(reported == bound || reported == rhi::UnlimitedOpenCommandLists)
			<< "maxOpenCommandListsPerQueue reads " << reported << ", which is neither the setting nor unlimited";

		EXPECT_GT(caps().maxOpenCommandListsPerQueue, 0u) << "the default device reports a bound of zero, which would allow no recording at all";
	}

	class device_ownership_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(device_ownership_test);

	TEST_P(device_ownership_test, UniqueDeviceIsMoveOnly)
	{
		static_assert(!std::is_copy_constructible_v<rhi::unique_device>);
		static_assert(!std::is_copy_assignable_v<rhi::unique_device>);
		static_assert(std::is_move_constructible_v<rhi::unique_device>);
		static_assert(std::is_move_assignable_v<rhi::unique_device>);

		SUCCEED();
	}

	TEST_P(device_ownership_test, MovingAnOwnerLeavesTheSourceEmptyAndTheDeviceUsable)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(current_backend().RegisterInto(registry)));

		const azo::array preferred{ current_backend().id };
		rhi::result<rhi::unique_device> created = rhi::create_device(registry, preferred, make_device_desc());
		ASSERT_TRUE(test::ok(created));

		rhi::unique_device owner = std::move(created).value();
		ASSERT_TRUE(owner.is_valid());

		rhi::unique_device moved = std::move(owner);
		EXPECT_TRUE(moved.is_valid());
		EXPECT_FALSE(owner.is_valid()) << "the moved-from owner still claims to own a device"; // NOLINT(bugprone-use-after-move, clang-analyzer-cplusplus.Move)

		rhi::error error{};
		const rhi::buffer_handle buffer = moved.get().create_buffer(test::samples::storage_buffer(), error);
		EXPECT_TRUE(test::ok(buffer.is_valid(), error)) << "the moved device stopped working";
	}

	TEST_P(device_ownership_test, MoveAssignmentReleasesWhatTheTargetHeld)
	{
		rhi::graphics_api_registry firstRegistry;
		rhi::graphics_api_registry secondRegistry;
		ASSERT_TRUE(test::ok(current_backend().RegisterInto(firstRegistry)));
		ASSERT_TRUE(test::ok(current_backend().RegisterInto(secondRegistry)));

		const azo::array preferred{ current_backend().id };

		rhi::result<rhi::unique_device> first = rhi::create_device(firstRegistry, preferred, make_device_desc());
		ASSERT_TRUE(test::ok(first));
		rhi::result<rhi::unique_device> second = rhi::create_device(secondRegistry, preferred, make_device_desc());
		ASSERT_TRUE(test::ok(second));

		rhi::unique_device target = std::move(first).value();
		rhi::unique_device source = std::move(second).value();

		target = std::move(source);

		EXPECT_TRUE(target.is_valid());
		EXPECT_FALSE(source.is_valid()); // NOLINT(bugprone-use-after-move, clang-analyzer-cplusplus.Move)

		rhi::error error{};
		const rhi::buffer_handle buffer = target.get().create_buffer(test::samples::storage_buffer(), error);
		EXPECT_TRUE(test::ok(buffer.is_valid(), error));
	}

	TEST_P(device_ownership_test, BringingADeviceUpAndDownRepeatedlyAllowsRecreation)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(current_backend().RegisterInto(registry)));

		const azo::array preferred{ current_backend().id };

		rhi::error lastError{};
		const auto round = [&] -> bool
		{
			rhi::result<rhi::unique_device> created = rhi::create_device(registry, preferred, make_device_desc());
			if (!created)
			{
				lastError = created.get_error();
				return false;
			}

			const rhi::unique_device device = std::move(created).value();
			return device.is_valid();
		};

		if (!round())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(lastError);
		}

		constexpr int rounds = 8;
		for (int index = 0; index < rounds; ++index)
		{
			ASSERT_TRUE(round()) << "round " << index << " could not create a device: " << test::describe(lastError);
		}
	}

	TEST_P(device_ownership_test, ADefaultConstructedOwnerOwnsNothingAndTearsDownCleanly)
	{
		rhi::unique_device empty;
		EXPECT_FALSE(empty.is_valid());

		rhi::unique_device moved = std::move(empty);
		EXPECT_FALSE(moved.is_valid());
	}

} // namespace

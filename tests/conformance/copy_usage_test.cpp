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
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <cstring>
#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::uint64_t TextureBytes = static_cast<std::uint64_t>(test::samples::TextureDim) * test::samples::TextureDim * 4u;

	[[nodiscard]] testing::AssertionResult refused_for(const bool succeeded, const rhi::error & error, const std::string_view usage)
	{
		if (succeeded)
		{
			return testing::AssertionFailure() << "the command was recorded although its resource lacks " << usage;
		}

		if (error.code != rhi::error_code::eValidationFailed || error.message == nullptr ||
			std::string_view(error.message).find(usage) == std::string_view::npos)
		{
			return testing::AssertionFailure() << "expected a validation refusal naming " << usage << ", got " << test::describe(error);
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] rhi::buffer_texture_copy whole_texture_region() AZO_NOEXCEPT
	{
		rhi::buffer_texture_copy region{};
		region.textureExtent = rhi::extent_3d{
			.width	= test::samples::TextureDim,
			.height = test::samples::TextureDim,
			.depth	= 1,
		};

		return region;
	}

	[[nodiscard]] rhi::texture_copy whole_texture_copy() AZO_NOEXCEPT
	{
		rhi::texture_copy region{};
		region.extent = rhi::extent_3d{
			.width	= test::samples::TextureDim,
			.height = test::samples::TextureDim,
			.depth	= 1,
		};

		return region;
	}

	class copy_usage_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(copy_usage_test);

	TEST_P(copy_usage_test, RefusesABufferCopyFromASourceThatDeclaredNoCopySourceUsage)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		const rhi::buffer_handle storage = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(storage.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error copyError{};
			EXPECT_TRUE(
				refused_for(recording.list().copy_buffer(storage, 0, readback, 0, test::samples::BufferSize, copyError), copyError, "buffer_usage::eCopySrc"));

			EXPECT_TRUE(test::ok(recording.list().copy_buffer(readback, 0, storage, 0, test::samples::BufferSize, error), error));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(storage, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesABufferCopyIntoADestinationThatDeclaredNoCopyDestinationUsage)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		const rhi::buffer_handle storage = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(storage.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error copyError{};
			EXPECT_TRUE(
				refused_for(recording.list().copy_buffer(upload, 0, storage, 0, test::samples::BufferSize, copyError), copyError, "buffer_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.list().copy_buffer(storage, 0, upload, 0, test::samples::BufferSize, error), error));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(storage, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(upload, {}, &error), error));
	}

	TEST_P(copy_usage_test, CopiesBetweenResourcesWithTheirCopyUsagesRaiseNoValidationError)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		const rhi::texture_handle sampled = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(sampled.is_valid(), error));
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const azo::array bufferRegions{ whole_texture_region() };
		const azo::array textureRegions{ whole_texture_copy() };

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().copy_buffer(readback, 0, upload, 0, TextureBytes, error), error));
			EXPECT_TRUE(test::ok(recording.list().copy_buffer_to_texture(sampled, upload, bufferRegions, error), error));
			EXPECT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, target, bufferRegions, error), error));
			EXPECT_TRUE(test::ok(recording.list().copy_texture(sampled, target, textureRegions, error), error));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "copies between resources that declared their copy usages raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampled, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(upload, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesBufferTextureCopiesWithoutTheirCopyUsages)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		const rhi::texture_handle sampled = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(sampled.is_valid(), error));
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const azo::array regions{ whole_texture_region() };

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error readSource{};
			EXPECT_TRUE(refused_for(recording.list().copy_buffer_to_texture(sampled, readback, regions, readSource), readSource, "buffer_usage::eCopySrc"));
			rhi::error writeTexture{};
			EXPECT_TRUE(refused_for(recording.list().copy_buffer_to_texture(target, upload, regions, writeTexture), writeTexture, "texture_usage::eCopyDst"));
			rhi::error readTexture{};
			EXPECT_TRUE(refused_for(recording.list().copy_texture_to_buffer(readback, sampled, regions, readTexture), readTexture, "texture_usage::eCopySrc"));
			rhi::error writeBuffer{};
			EXPECT_TRUE(refused_for(recording.list().copy_texture_to_buffer(upload, target, regions, writeBuffer), writeBuffer, "buffer_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampled, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(upload, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesTextureToTextureTransfersWithoutTheirCopyUsages)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle sampled = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(sampled.is_valid(), error));
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const azo::array copies{ whole_texture_copy() };
		const azo::array resolves{ rhi::texture_resolve{ .extent = copies.at(0).extent } };
		rhi::texture_blit blit{};
		blit.srcOffsets.at(1) = rhi::offset_3d{
			.x = static_cast<std::int32_t>(test::samples::TextureDim),
			.y = static_cast<std::int32_t>(test::samples::TextureDim),
			.z = 1,
		};
		blit.dstOffsets.at(1) = blit.srcOffsets.at(1);
		const azo::array blits{ blit };

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error copySource{};
			EXPECT_TRUE(refused_for(recording.list().copy_texture(sampled, sampled, copies, copySource), copySource, "texture_usage::eCopySrc"));
			rhi::error copyDestination{};
			EXPECT_TRUE(refused_for(recording.list().copy_texture(target, target, copies, copyDestination), copyDestination, "texture_usage::eCopyDst"));
			rhi::error blitSource{};
			EXPECT_TRUE(refused_for(recording.list().blit(sampled, sampled, blits, rhi::filter::eLinear, blitSource), blitSource, "texture_usage::eCopySrc"));
			rhi::error blitDestination{};
			EXPECT_TRUE(
				refused_for(recording.list().blit(target, target, blits, rhi::filter::eLinear, blitDestination), blitDestination, "texture_usage::eCopyDst"));
			rhi::error resolveSource{};
			EXPECT_TRUE(refused_for(recording.list().resolve_texture(sampled, sampled, resolves, resolveSource), resolveSource, "texture_usage::eCopySrc"));
			rhi::error resolveDestination{};
			EXPECT_TRUE(
				refused_for(recording.list().resolve_texture(target, target, resolves, resolveDestination), resolveDestination, "texture_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampled, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesMipGenerationOnATextureWithoutBothCopyUsages)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::texture_desc unreadableDesc = test::samples::mipped_texture_2d();
		unreadableDesc.usage			 = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst;
		rhi::texture_desc unwritableDesc = test::samples::mipped_texture_2d();
		unwritableDesc.usage			 = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopySrc;

		rhi::error error{};
		const rhi::texture_handle unreadable = dev().create_texture(unreadableDesc, error);
		ASSERT_TRUE(test::ok(unreadable.is_valid(), error));
		const rhi::texture_handle unwritable = dev().create_texture(unwritableDesc, error);
		ASSERT_TRUE(test::ok(unwritable.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error readError{};
			EXPECT_TRUE(refused_for(recording.list().generate_mips(unreadable, readError), readError, "texture_usage::eCopySrc"));
			rhi::error writeError{};
			EXPECT_TRUE(refused_for(recording.list().generate_mips(unwritable, writeError), writeError, "texture_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(unwritable, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(unreadable, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesAQueryResolveIntoABufferWithoutCopyDestinationUsage)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries || is_null_backend(), "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error resolveError{};
			EXPECT_TRUE(refused_for(recording.list().resolve_query_data(pool, 0, 1, upload, 0, resolveError), resolveError, "buffer_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(upload, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(copy_usage_test, RefusesClearsOfResourcesWithoutCopyDestinationUsage)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::buffer_desc storageOnlyDesc = test::samples::storage_buffer();
		storageOnlyDesc.usage			 = rhi::buffer_usage::eStorage;

		rhi::error error{};
		const rhi::buffer_handle storageOnly = dev().create_buffer(storageOnlyDesc, error);
		ASSERT_TRUE(test::ok(storageOnly.is_valid(), error));
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const azo::array ranges{ rhi::texture_subresource_range{} };
		const rhi::clear_color color
		{
			.r = 0.0f,
			.g = 0.0f,
			.b = 0.0f,
			.a = 1.0f,
		};

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error bufferError{};
			EXPECT_TRUE(
				refused_for(recording.list().clear_buffer(storageOnly, 0, test::samples::BufferSize, 0u, bufferError), bufferError, "buffer_usage::eCopyDst"));
			rhi::error textureError{};
			EXPECT_TRUE(refused_for(recording.list().clear_texture(target, color, ranges, textureError), textureError, "texture_usage::eCopyDst"));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(storageOnly, {}, &error), error));
	}

	constexpr std::uint8_t CopiedPattern = 0x5a;
	constexpr std::uint8_t KeptPattern	 = 0xc3;

	TEST_P(copy_usage_test, AnEmptyBufferCopySucceedsAndChangesNothing)
	{
		rhi::error error{};
		const rhi::buffer_handle source = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle destination = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(destination.is_valid(), error));
		const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(done.is_valid(), error));

		const auto fill = [&](const rhi::buffer_handle buffer, const std::uint8_t pattern)
		{
			const rhi::mapped_memory mapped = dev().map(buffer, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
			ASSERT_NE(mapped.data, nullptr) << test::describe(error);
			std::memset(mapped.data, pattern, test::samples::BufferSize);
			if (!mapped.coherent)
			{
				ASSERT_TRUE(test::ok(dev().flush_mapped_range(buffer, 0, test::samples::BufferSize, error), error));
			}

			AZO_DISCARD(dev().unmap(buffer, error));
		};

		const bool mappable = !is_null_backend();
		if (mappable)
		{
			fill(source, CopiedPattern);
			fill(destination, KeptPattern);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().copy_buffer(destination, 0, source, 0, 0, error), error)) << "an empty copy was refused";
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));

			rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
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
										 .debugName	   = "copyUsage.emptyCopy",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));
		}

		if (mappable)
		{
			const rhi::mapped_memory mapped = dev().map(destination, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
			ASSERT_NE(mapped.data, nullptr) << test::describe(error);
			if (!mapped.coherent)
			{
				ASSERT_TRUE(test::ok(dev().invalidate_mapped_range(destination, 0, test::samples::BufferSize, error), error));
			}

			azo::vector<std::uint8_t> observed(test::samples::BufferSize, 0);
			std::memcpy(observed.data(), mapped.data, observed.size());
			AZO_DISCARD(dev().unmap(destination, error));
			EXPECT_EQ(observed, azo::vector<std::uint8_t>(test::samples::BufferSize, KeptPattern)) << "an empty copy changed its destination";
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "an empty copy raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(destination, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
	}

	[[nodiscard]] rhi::buffer_desc unflagged_buffer(const rhi::memory_usage memory, const char * name) AZO_NOEXCEPT
	{
		rhi::buffer_desc desc{};
		desc.size	   = test::samples::BufferSize;
		desc.usage	   = rhi::buffer_usage::eStorage;
		desc.memory	   = memory;
		desc.debugName = name;

		return desc;
	}

	class copy_usage_release_test : public test::backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			rhi::device_desc desc = test::default_device_desc();
			desc.validation		  = rhi::validation_mode::eReleaseLight;

			return desc;
		}
	};

	AZO_RHI_BACKEND_SUITE(copy_usage_release_test);

	TEST_P(copy_usage_release_test, ABackendThatReadsNoCopyUsageCopiesWithoutThemInReleaseAndDeveloperModeReportsIt)
	{
		AZO_RHI_REQUIRE_CAP(caps().apiId != rhi::vulkan_api::Id && !is_null_backend(), "a backend whose native copies read no usage flags");

		rhi::error error{};
		const rhi::buffer_handle source = dev().create_buffer(unflagged_buffer(rhi::memory_usage::eCpuUpload, "azoth.rhi.test.unflaggedSource"), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle destination =
			dev().create_buffer(unflagged_buffer(rhi::memory_usage::eCpuReadback, "azoth.rhi.test.unflaggedDestination"), error);
		ASSERT_TRUE(test::ok(destination.is_valid(), error));
		const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(done.is_valid(), error));

		{
			const rhi::mapped_memory mapped = dev().map(source, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
			ASSERT_NE(mapped.data, nullptr) << test::describe(error);
			std::memset(mapped.data, CopiedPattern, test::samples::BufferSize);
			if (!mapped.coherent)
			{
				ASSERT_TRUE(test::ok(dev().flush_mapped_range(source, 0, test::samples::BufferSize, error), error));
			}

			AZO_DISCARD(dev().unmap(source, error));
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().copy_buffer(destination, 0, source, 0, test::samples::BufferSize, error), error))
				<< "release mode refused a copy this backend performs natively";
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));

			rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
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
										 .debugName	   = "copyUsage.release",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));
		}

		const rhi::mapped_memory mapped = dev().map(destination, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
		ASSERT_NE(mapped.data, nullptr) << test::describe(error);
		if (!mapped.coherent)
		{
			ASSERT_TRUE(test::ok(dev().invalidate_mapped_range(destination, 0, test::samples::BufferSize, error), error));
		}

		azo::vector<std::uint8_t> observed(test::samples::BufferSize, 0);
		std::memcpy(observed.data(), mapped.data, observed.size());
		AZO_DISCARD(dev().unmap(destination, error));
		EXPECT_EQ(observed, azo::vector<std::uint8_t>(test::samples::BufferSize, CopiedPattern)) << "the copy recorded in release mode moved no bytes";

		EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(destination, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));

		rhi::device_desc developerDesc = test::default_device_desc();
		developerDesc.validation	   = rhi::validation_mode::eDeveloper;
		const test::device_harness developer{ current_backend(), developerDesc };
		ASSERT_TRUE(test::ok(developer.is_valid(), developer.get_error()));

		const rhi::buffer_handle developerSource =
			developer.get().create_buffer(unflagged_buffer(rhi::memory_usage::eCpuUpload, "azoth.rhi.test.unflaggedSource"), error);
		ASSERT_TRUE(test::ok(developerSource.is_valid(), error));
		const rhi::buffer_handle developerDestination =
			developer.get().create_buffer(unflagged_buffer(rhi::memory_usage::eCpuReadback, "azoth.rhi.test.unflaggedDestination"), error);
		ASSERT_TRUE(test::ok(developerDestination.is_valid(), error));

		{
			test::recording recording(developer.get());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::error copyError{};
			EXPECT_TRUE(refused_for(recording.list().copy_buffer(developerDestination, 0, developerSource, 0, test::samples::BufferSize, copyError),
				copyError,
				"buffer_usage::eCopySrc"));
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(developer.get().destroy(developerDestination, {}, &error), error));
		EXPECT_TRUE(test::ok(developer.get().destroy(developerSource, {}, &error), error));
	}

	TEST_P(copy_usage_test, AnInvalidHandleIsReportedBeforeAMissingUsageInEveryTier)
	{
		for (const rhi::validation_mode mode : { rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper })
		{
			SCOPED_TRACE(testing::Message() << "validation mode " << static_cast<int>(mode));
			rhi::device_desc desc = test::default_device_desc();
			desc.validation		  = mode;
			const test::device_harness harness{ current_backend(), desc };
			ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));

			rhi::error error{};
			const rhi::buffer_handle readback = harness.get().create_buffer(test::samples::readback_buffer(TextureBytes), error);
			ASSERT_TRUE(test::ok(readback.is_valid(), error));
			const rhi::texture_handle sampled = harness.get().create_texture(test::samples::sampled_texture_2d(), error);
			ASSERT_TRUE(test::ok(sampled.is_valid(), error));
			const azo::array regions{ whole_texture_region() };

			{
				test::recording recording(harness.get());
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				rhi::error copyError{};
				EXPECT_FALSE(recording.list().copy_buffer(rhi::buffer_handle{}, 0, readback, 0, test::samples::BufferSize, copyError));
				EXPECT_EQ(copyError.code, rhi::error_code::eInvalidHandle) << "copyBuffer: " << test::describe(copyError);
				rhi::error textureError{};
				EXPECT_FALSE(recording.list().copy_texture_to_buffer(rhi::buffer_handle{}, sampled, regions, textureError));
				EXPECT_EQ(textureError.code, rhi::error_code::eInvalidHandle) << "copyTextureToBuffer: " << test::describe(textureError);
				ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
			}

			EXPECT_TRUE(test::ok(harness.get().destroy(sampled, {}, &error), error));
			EXPECT_TRUE(test::ok(harness.get().destroy(readback, {}, &error), error));
		}
	}

	TEST_P(copy_usage_release_test, ABackendThatReadsNoCopyUsageRecordsClearsWithoutThemInRelease)
	{
		AZO_RHI_REQUIRE_CAP(caps().apiId != rhi::vulkan_api::Id && !is_null_backend(), "a backend whose native clears read no copy usage");

		rhi::error error{};
		const rhi::buffer_handle storageOnly = dev().create_buffer(unflagged_buffer(rhi::memory_usage::eGpuOnly, "azoth.rhi.test.unflaggedClear"), error);
		ASSERT_TRUE(test::ok(storageOnly.is_valid(), error));
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const azo::array ranges{ rhi::texture_subresource_range{} };
		const rhi::clear_color color
		{
			.r = 0.0f,
			.g = 0.0f,
			.b = 0.0f,
			.a = 1.0f,
		};

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(storageOnly, 0, test::samples::BufferSize, 0u, error), error))
				<< "release mode refused a buffer clear this backend performs natively";
			EXPECT_TRUE(test::ok(recording.list().clear_texture(target, color, ranges, error), error))
				<< "release mode refused a texture clear this backend performs natively";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(storageOnly, {}, &error), error));
	}

	TEST_P(copy_usage_release_test, ABackendThatReadsNoCopyUsageRecordsMipGenerationWithoutThemInRelease)
	{
		AZO_RHI_REQUIRE_CAP(caps().apiId != rhi::vulkan_api::Id && !is_null_backend(), "a backend whose native mip generation reads no copy usage");

		rhi::texture_desc unflaggedMipsDesc = test::samples::mipped_texture_2d();
		unflaggedMipsDesc.usage				= rhi::texture_usage::eSampled;

		rhi::error error{};
		const rhi::texture_handle unflaggedMips = dev().create_texture(unflaggedMipsDesc, error);
		ASSERT_TRUE(test::ok(unflaggedMips.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::error mipsError{};
			if (!recording.list().generate_mips(unflaggedMips, mipsError))
			{
				AZO_DISCARD(recording.end());
				AZO_DISCARD(dev().destroy(unflaggedMips));

				if (mipsError.code == rhi::error_code::eUnsupportedFeature)
				{
					GTEST_SKIP() << current_backend().displayName << " has no mip generation: " << test::describe(mipsError);
				}

				FAIL() << "release mode refused mip generation this backend performs natively: " << test::describe(mipsError);
			}

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(unflaggedMips, {}, &error), error));
	}

	TEST_P(copy_usage_test, LeavesMipGenerationOnASingleLevelTextureWithoutCopyUsagesUnrefused)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::texture_desc singleLevelDesc = test::samples::sampled_texture_2d();
		singleLevelDesc.mipLevels		  = 1;
		singleLevelDesc.usage			  = rhi::texture_usage::eSampled;

		rhi::error error{};
		const rhi::texture_handle singleLevel = dev().create_texture(singleLevelDesc, error);
		ASSERT_TRUE(test::ok(singleLevel.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().generate_mips(singleLevel, error), error)) << "a chain of one level was refused for its copy usages";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mip generation on a single level texture raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(singleLevel, {}, &error), error));
	}

	TEST_P(copy_usage_test, ReportsTheRenderingScopeBeforeTheCopyUsagesOfMipGeneration)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::texture_desc unflaggedMipsDesc = test::samples::mipped_texture_2d();
		unflaggedMipsDesc.usage				= rhi::texture_usage::eSampled;

		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_view_handle view = dev().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));
		const rhi::texture_handle unflaggedMips = dev().create_texture(unflaggedMipsDesc, error);
		ASSERT_TRUE(test::ok(unflaggedMips.is_valid(), error));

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

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			const rhi::begin_rendering_desc rendering
			{
				.colors = colors,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
			};
			if (!recording.list().begin_rendering(rendering, error))
			{
				AZO_DISCARD(recording.end());
				AZO_DISCARD(dev().destroy(unflaggedMips));
				AZO_DISCARD(dev().destroy(view));
				AZO_DISCARD(dev().destroy(target));
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			rhi::error mipsError{};
			EXPECT_TRUE(refused_for(recording.list().generate_mips(unflaggedMips, mipsError), mipsError, "rendering scope"));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(unflaggedMips, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

} // namespace

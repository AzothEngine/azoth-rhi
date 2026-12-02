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
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <cstring>
#include <limits>
#include <span>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class external_sharing_test : public test::backend_test
	{
	protected:
		[[nodiscard]] bool shared_type_for(const rhi::external_object_kind kind, rhi::external_handle_type & out) const
		{
			for (const rhi::external_handle_type handleType : rhi::AllExternalHandleTypes)
			{
				rhi::error error{};
				rhi::external_handle_support support{};
				const rhi::external_handle_support_desc desc
				{
					.adapterIndex = 0,
					.kind		  = kind,
					.handleType	  = handleType,
					.format		  = rhi::format::eRGBA8UNorm,
				};

				if (inst().query_external_handle_support(desc, support, error) && support.exportable && support.importable)
				{
					out = handleType;
					return true;
				}
			}

			return false;
		}

		[[nodiscard]] bool shares_anything() const
		{
			rhi::external_handle_type ignored = rhi::AllExternalHandleTypes.front();

			return shared_type_for(rhi::external_object_kind::eBuffer, ignored) || shared_type_for(rhi::external_object_kind::eTexture, ignored) ||
				   shared_type_for(rhi::external_object_kind::eHeap, ignored) || shared_type_for(rhi::external_object_kind::eTimeline, ignored) ||
				   shared_type_for(rhi::external_object_kind::eBinarySemaphore, ignored);
		}

		void SetUp() override
		{
			test::backend_test::SetUp();

			if (testing::Test::IsSkipped())
			{
				return;
			}

			rhi::instance_desc desc{};
			desc.applicationName = "external_sharing_test";
			desc.validation		 = rhi::validation_mode::eOff;

			const azo::array only{ current_backend().id };
			rhi::result<rhi::unique_instance> created = rhi::create_instance(harness().registry(), only, desc);
			ASSERT_TRUE(test::ok(created)) << "the backend under test could not make an instance to ask";
			m_instance = std::move(created).value();
		}

		[[nodiscard]] rhi::instance inst() const AZO_NOEXCEPT
		{
			return m_instance.get();
		}

	private:
		rhi::unique_instance m_instance;
	};

	AZO_RHI_BACKEND_SUITE(external_sharing_test);

	constexpr std::uint64_t NoTimeout = std::numeric_limits<std::uint64_t>::max();

	constexpr std::uint32_t Extent	   = 4;
	constexpr std::uint64_t ImageBytes = std::uint64_t{ Extent } * Extent * 4u;

	constexpr azo::array<std::uint8_t, 4> Texel{ 0x1Au, 0x2Bu, 0x3Cu, 0xFFu };

	[[nodiscard]] rhi::texture_desc shared_texture_desc(const rhi::external_handle_type handleType)
	{
		rhi::texture_desc desc	   = test::samples::sampled_texture_2d(Extent);
		desc.usage				   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eCopySrc) | rhi::texture_usage::eCopyDst | rhi::texture_usage::eSampled;
		desc.exportableHandleTypes = handleType;
		desc.debugName			   = "azoth.rhi.test.sharedTexture";

		return desc;
	}

	TEST_P(external_sharing_test, AWriteOnOneDeviceIsVisibleToAnotherAfterAnImportedTimelineWait)
	{
		rhi::external_handle_type textureType  = rhi::AllExternalHandleTypes.front();
		rhi::external_handle_type timelineType = rhi::AllExternalHandleTypes.front();
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTexture, textureType), "a shareable texture");
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTimeline, timelineType), "a shareable timeline");

		test::device_harness second(current_backend());
		ASSERT_TRUE(test::ok(second.is_valid(), second.get_error())) << "the second device on the same adapter could not be created";
		rhi::device consumer = second.get();

		rhi::error error{};
		const rhi::texture_handle produced = dev().create_texture(shared_texture_desc(textureType), error);
		ASSERT_TRUE(test::ok(produced.is_valid(), error)) << "an exportable texture the query reported supported was refused at creation";

		rhi::timeline_desc timelineDesc{};
		timelineDesc.exportableHandleTypes			= timelineType;
		timelineDesc.debugName						= "azoth.rhi.test.sharedTimeline";
		const rhi::timeline_handle producedTimeline = dev().create_timeline(timelineDesc, error);
		ASSERT_TRUE(test::ok(producedTimeline.is_valid(), error)) << "an exportable timeline the query reported supported was refused at creation";

		rhi::external_handle textureHandle{};
		ASSERT_TRUE(test::ok(dev().export_texture(produced, textureType, textureHandle, error), error)) << "exporting the texture failed";
		rhi::external_handle timelineHandle{};
		ASSERT_TRUE(test::ok(dev().export_timeline(producedTimeline, timelineType, timelineHandle, error), error)) << "exporting the timeline failed";

		rhi::texture_desc importedTextureDesc	  = shared_texture_desc(textureType);
		importedTextureDesc.exportableHandleTypes = {};
		const rhi::texture_handle consumed		  = consumer.import_texture(
			{
				.handle = textureHandle,
				.desc	= importedTextureDesc,
			},
			error);
		ASSERT_TRUE(test::ok(consumed.is_valid(), error)) << "importing the texture onto a second device on the same adapter failed";

		rhi::timeline_desc importedTimelineDesc{};
		importedTimelineDesc.debugName				= "azoth.rhi.test.importedTimeline";
		const rhi::timeline_handle consumedTimeline = consumer.import_timeline(
			{
				.handle = timelineHandle,
				.desc	= importedTimelineDesc,
			},
			error);
		ASSERT_TRUE(test::ok(consumedTimeline.is_valid(), error)) << "importing the timeline failed";

		const rhi::buffer_handle readback = consumer.create_buffer(test::samples::readback_buffer(ImageBytes), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));

		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(ImageBytes), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		{
			const rhi::mapped_memory staging = dev().map(upload, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
			ASSERT_NE(staging.data, nullptr) << "the upload buffer could not be mapped, so there was nothing to share";
			const std::span<std::uint8_t> bytes(static_cast<std::uint8_t *>(staging.data), staging.size);
			for (std::uint64_t texel = 0; texel < ImageBytes; texel += Texel.size())
			{
				std::memcpy(bytes.subspan(texel, Texel.size()).data(), Texel.data(), Texel.size());
			}

			if (!staging.coherent)
			{
				ASSERT_TRUE(test::ok(dev().flush_mapped_range(upload, 0, ImageBytes, error), error));
			}

			ASSERT_TRUE(test::ok(dev().unmap(upload, error), error));
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::queue producerQueue = dev().get_queue(rhi::queue_type::eGraphics);
			const azo::array toCopyDst
			{
				rhi::texture_barrier{
					.texture = produced,
					.before	 = { .use = rhi::resource_use::eDiscard },
					.after	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
				},
			};

			const azo::array release
			{
				rhi::texture_barrier{
					.texture = produced,
					.before	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.ownership = { .op = rhi::ownership_op::eReleaseToExternal },
				},
			};

			const azo::array uploadRegions
			{
				rhi::buffer_texture_copy{
					.subresource   = { .aspects = rhi::texture_aspect::eColor },
					.textureExtent = {
						.width	= Extent,
						.height = Extent,
						.depth	= 1,
					},
				},
			};

			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(produced, upload, uploadRegions, error), error));
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = release }, error), error));
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));

			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = producedTimeline,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(test::ok(producerQueue.submit(
									 {
										 .commandLists = lists,
										 .signals	   = signals,
										 .debugName	   = "external.produce",
									 },
									 error),
				error));
		}

		{
			test::recording recording(consumer);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::queue consumerQueue = consumer.get_queue(rhi::queue_type::eGraphics);
			const azo::array acquire
			{
				rhi::texture_barrier{
					.texture = consumed,
					.before	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.ownership = { .op = rhi::ownership_op::eAcquireFromExternal },
				},
			};

			const azo::array regions
			{
				rhi::buffer_texture_copy{
					.subresource   = { .aspects = rhi::texture_aspect::eColor },
					.textureExtent = {
						.width	= Extent,
						.height = Extent,
						.depth	= 1,
					},
				},
			};

			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = acquire }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, consumed, regions, error), error));
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));

			const rhi::timeline_handle done = consumer.create_timeline({}, error);
			ASSERT_TRUE(test::ok(done.is_valid(), error));

			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
			const azo::array waits
			{
				rhi::timeline_point{
					.timeline = consumedTimeline,
					.value	  = 1,
				},
			};

			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = done,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(test::ok(consumerQueue.submit(
									 {
										 .commandLists = lists,
										 .waits		   = waits,
										 .signals	   = signals,
										 .debugName	   = "external.consume",
									 },
									 error),
				error));

			ASSERT_TRUE(test::ok(consumerQueue.wait(done, 1, NoTimeout, error), error)) << "the consumer never reached its own completion signal";
		}

		const rhi::mapped_memory mapped = consumer.map(readback, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
		ASSERT_NE(mapped.data, nullptr) << "the readback buffer could not be mapped, so nothing was checked";
		if (!mapped.coherent)
		{
			ASSERT_TRUE(test::ok(consumer.invalidate_mapped_range(readback, 0, ImageBytes, error), error));
		}

		azo::array<std::uint8_t, Texel.size()> texel{};
		std::memcpy(texel.data(), mapped.data, texel.size());
		AZO_DISCARD(consumer.unmap(readback, error));

		EXPECT_EQ(texel, Texel) << "the imported texture does not carry what the exporting device wrote";

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "the producing device reported validation errors during the round trip");
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(consumer, "the consuming device reported validation errors during the round trip");

		EXPECT_TRUE(test::ok(dev().destroy(upload, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().close_exported_handle(textureHandle, error), error));
		EXPECT_TRUE(test::ok(dev().close_exported_handle(timelineHandle, error), error));
	}

	TEST_P(external_sharing_test, RefusesToExportAHandleTypeTheObjectNeverDeclared)
	{
		rhi::external_handle_type textureType = rhi::AllExternalHandleTypes.front();
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTexture, textureType), "a shareable texture");

		rhi::error error{};
		const rhi::texture_handle plain = dev().create_texture(test::samples::sampled_texture_2d(Extent), error);
		ASSERT_TRUE(test::ok(plain.is_valid(), error));

		rhi::external_handle handle{};
		EXPECT_FALSE(dev().export_texture(plain, textureType, handle, error)) << "a texture created with no export declaration was exported anyway";
		EXPECT_TRUE(test::error_is_populated(error));
		EXPECT_EQ(handle.fd, -1) << "a refused export left a handle behind";
		EXPECT_EQ(handle.handle, nullptr) << "a refused export left a handle behind";

		EXPECT_TRUE(test::ok(dev().destroy(plain, {}, &error), error));
	}

	TEST_P(external_sharing_test, RefusesToExportATimelineThatNeverDeclaredOne)
	{
		rhi::external_handle_type timelineType = rhi::AllExternalHandleTypes.front();
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTimeline, timelineType), "a shareable timeline");

		rhi::error error{};
		const rhi::timeline_handle plain = dev().create_timeline({}, error);
		ASSERT_TRUE(test::ok(plain.is_valid(), error));

		rhi::external_handle handle{};
		EXPECT_FALSE(dev().export_timeline(plain, timelineType, handle, error)) << "a timeline created with no export declaration was exported anyway";
		EXPECT_TRUE(test::error_is_populated(error));
		EXPECT_EQ(handle.handle, nullptr) << "a refused export left a handle behind";

		EXPECT_TRUE(test::ok(dev().destroy(plain, {}, &error), error));
	}

	TEST_P(external_sharing_test, RefusesAnImportOfAHandleThatNamesNothing)
	{
		rhi::external_handle_type textureType = rhi::AllExternalHandleTypes.front();
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTexture, textureType), "a shareable texture");

		rhi::error error{};
		const rhi::external_texture_import_desc desc
		{
			.handle = {
				.type	= textureType,
				.fd		= -1,
				.handle = nullptr,
			},
			.desc = test::samples::sampled_texture_2d(Extent),
		};

		const rhi::texture_handle imported = dev().import_texture(desc, error);
		EXPECT_FALSE(imported.is_valid()) << "an import of a handle carrying nothing produced a texture";
		EXPECT_TRUE(test::error_is_populated(error));
	}

	TEST_P(external_sharing_test, TheSurfaceIsPresentExactlyWhereTheAdapterReportsItCanShare)
	{
		const bool canShare = shares_anything();

		rhi::error error{};
		const rhi::texture_handle plain = dev().create_texture(test::samples::sampled_texture_2d(Extent), error);
		ASSERT_TRUE(test::ok(plain.is_valid(), error));

		rhi::external_handle handle{};
		EXPECT_FALSE(dev().export_texture(plain, rhi::external_handle_type::eOpaqueFd, handle, error));
		if (canShare)
		{
			EXPECT_NE(error.code, rhi::error_code::eUnsupportedFeature)
				<< "an adapter reporting it can share declined the sharing surface as absent, so the block was not published";
		}
		else
		{
			EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "an adapter reporting it can share nothing published a sharing surface";
		}

		EXPECT_TRUE(test::ok(dev().destroy(plain, {}, &error), error));
	}

	TEST_P(external_sharing_test, ClosingAnExportedHandleAfterItWasImportedIsSafe)
	{
		rhi::external_handle_type textureType = rhi::AllExternalHandleTypes.front();
		AZO_RHI_REQUIRE_CAP(shared_type_for(rhi::external_object_kind::eTexture, textureType), "a shareable texture");

		rhi::error error{};
		const rhi::texture_handle exported = dev().create_texture(shared_texture_desc(textureType), error);
		ASSERT_TRUE(test::ok(exported.is_valid(), error));

		rhi::external_handle handle{};
		ASSERT_TRUE(test::ok(dev().export_texture(exported, textureType, handle, error), error));

		rhi::texture_desc importedDesc	   = shared_texture_desc(textureType);
		importedDesc.exportableHandleTypes = {};
		const rhi::texture_handle imported = dev().import_texture(
			{
				.handle = handle,
				.desc	= importedDesc,
			},
			error);
		ASSERT_TRUE(test::ok(imported.is_valid(), error)) << "a device could not import a payload it had just exported itself";

		EXPECT_TRUE(test::ok(dev().close_exported_handle(handle, error), error));

		EXPECT_TRUE(test::ok(dev().destroy(imported, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(exported, {}, &error), error));
	}

} // namespace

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
#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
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
#include <optional>
#include <span>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::uint64_t TextureBytes = static_cast<std::uint64_t>(test::samples::TextureDim) * test::samples::TextureDim * 4u;
	constexpr std::uint8_t SeededPattern = 0x3c;
	constexpr std::uint8_t OtherPattern	 = 0xa5;

	constexpr rhi::resource_state Discarded{ .use = rhi::resource_use::eDiscard };
	constexpr rhi::resource_state CopyDst
	{
		.use	= rhi::resource_use::eCopyDst,
		.stages = rhi::stage::eCopy,
	};
	constexpr rhi::resource_state CopySrc
	{
		.use	= rhi::resource_use::eCopySrc,
		.stages = rhi::stage::eCopy,
	};

	constexpr rhi::extent_3d WholeExtent
	{
		.width	= test::samples::TextureDim,
		.height = test::samples::TextureDim,
		.depth	= 1,
	};
	constexpr rhi::extent_3d FlatExtent
	{
		.width	= 0,
		.height = test::samples::TextureDim,
		.depth	= 1,
	};

	[[nodiscard]] rhi::buffer_texture_copy buffer_region(const rhi::extent_3d extent) AZO_NOEXCEPT
	{
		rhi::buffer_texture_copy region{};
		region.textureExtent = extent;

		return region;
	}

	[[nodiscard]] rhi::texture_copy texture_region(const rhi::extent_3d extent) AZO_NOEXCEPT
	{
		rhi::texture_copy region{};
		region.extent = extent;

		return region;
	}

	[[nodiscard]] rhi::texture_resolve resolve_region(const rhi::extent_3d extent) AZO_NOEXCEPT
	{
		rhi::texture_resolve region{};
		region.extent = extent;

		return region;
	}

	[[nodiscard]] rhi::buffer_texture_copy aspectless_buffer_region() AZO_NOEXCEPT
	{
		rhi::buffer_texture_copy region = buffer_region(WholeExtent);
		region.subresource.aspects		= {};

		return region;
	}

	template <class Region>
	[[nodiscard]] azo::array<Region, 2> aspectless_on_each_side(const Region & whole) AZO_NOEXCEPT
	{
		Region noSource					= whole;
		noSource.srcSubresource.aspects = {};
		Region noDestination				 = whole;
		noDestination.dstSubresource.aspects = {};

		return { noSource, noDestination };
	}

	[[nodiscard]] rhi::texture_blit flat_blit() AZO_NOEXCEPT
	{
		rhi::texture_blit region{};
		region.srcOffsets.at(1) = rhi::offset_3d{
			.x = static_cast<std::int32_t>(test::samples::TextureDim),
			.y = static_cast<std::int32_t>(test::samples::TextureDim),
			.z = 1,
		};
		region.dstOffsets.at(1) = rhi::offset_3d{
			.x = 0,
			.y = static_cast<std::int32_t>(test::samples::TextureDim),
			.z = 1,
		};

		return region;
	}

	[[nodiscard]] rhi::texture_blit whole_blit() AZO_NOEXCEPT
	{
		constexpr rhi::offset_3d Corner
		{
			.x = static_cast<std::int32_t>(test::samples::TextureDim),
			.y = static_cast<std::int32_t>(test::samples::TextureDim),
			.z = 1,
		};
		rhi::texture_blit region{};
		region.srcOffsets.at(1) = Corner;
		region.dstOffsets.at(1) = Corner;

		return region;
	}

	[[nodiscard]] rhi::texture_barrier transition(const rhi::texture_handle texture, const rhi::resource_state before, const rhi::resource_state after) AZO_NOEXCEPT
	{
		return rhi::texture_barrier{
			.texture = texture,
			.before	 = before,
			.after	 = after,
		};
	}

	[[nodiscard]] bool refused_as_invalid_handle(const bool accepted, const rhi::error & error) AZO_NOEXCEPT
	{
		return !accepted && error.code == rhi::error_code::eInvalidHandle;
	}

	[[nodiscard]] rhi::texture_desc copyable_target() AZO_NOEXCEPT
	{
		rhi::texture_desc desc = test::samples::color_target_2d();
		desc.usage |= rhi::texture_usage::eCopyDst;

		return desc;
	}

	class empty_transfer_test : public test::backend_test
	{
	protected:
		[[nodiscard]] bool mappable() const
		{
			return !is_null_backend();
		}

		void fill(const rhi::buffer_handle buffer, const std::uint64_t size, const std::uint8_t pattern)
		{
			rhi::error error{};
			const rhi::mapped_memory mapped = dev().map(buffer, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
			ASSERT_NE(mapped.data, nullptr) << test::describe(error);
			std::memset(mapped.data, pattern, size);
			if (!mapped.coherent)
			{
				ASSERT_TRUE(test::ok(dev().flush_mapped_range(buffer, 0, size, error), error));
			}

			AZO_DISCARD(dev().unmap(buffer, error));
		}

		void expect_holds(const rhi::buffer_handle buffer, const std::uint64_t size, const std::uint8_t pattern)
		{
			rhi::error error{};
			const rhi::mapped_memory mapped = dev().map(buffer, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
			ASSERT_NE(mapped.data, nullptr) << test::describe(error);
			if (!mapped.coherent)
			{
				ASSERT_TRUE(test::ok(dev().invalidate_mapped_range(buffer, 0, size, error), error));
			}

			azo::vector<std::uint8_t> observed(size, 0);
			std::memcpy(observed.data(), mapped.data, observed.size());
			AZO_DISCARD(dev().unmap(buffer, error));
			EXPECT_EQ(observed, azo::vector<std::uint8_t>(size, pattern)) << "the destination does not hold what the calls should leave in it";
		}

		void submit(test::recording & recording)
		{
			rhi::error error{};
			const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
			ASSERT_TRUE(test::ok(done.is_valid(), error));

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
										 .debugName	   = "emptyTransfer",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));
			EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		}

		[[nodiscard]] bool has_blit(const rhi::texture_handle target, const rhi::texture_handle source)
		{
			test::recording probe(dev());
			rhi::error error{};
			const bool refused = !probe.list().blit(target, source, {}, rhi::filter::eNearest, error) && error.code == rhi::error_code::eUnsupportedFeature;
			AZO_DISCARD(probe.end());

			return !refused;
		}

		void seed_source(rhi::command_list & list, const rhi::texture_handle source, const rhi::buffer_handle upload)
		{
			rhi::error error{};
			const azo::array whole{ buffer_region(WholeExtent) };
			const azo::array toCopyDst{ transition(source, Discarded, CopyDst) };
			ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));
			ASSERT_TRUE(test::ok(list.copy_buffer_to_texture(source, upload, whole, error), error));
			const azo::array toCopySrc{ transition(source, CopyDst, CopySrc) };
			ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));
		}

		[[nodiscard]] rhi::buffer_handle upload_holding(const std::uint8_t pattern)
		{
			rhi::error error{};
			const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(TextureBytes), error);
			EXPECT_TRUE(test::ok(upload.is_valid(), error));
			if (upload.is_valid() && mappable())
			{
				fill(upload, TextureBytes, pattern);
			}

			return upload;
		}

		template <class Calls>
		void expect_target_kept(const rhi::texture_handle target, Calls && calls)
		{
			expect_target_holds(target, SeededPattern, AZO_FWD(calls));
		}

		template <class Calls>
		void expect_target_holds(const rhi::texture_handle target, const std::optional<std::uint8_t> expected, Calls && calls)
		{
			rhi::error error{};
			const rhi::buffer_handle seed = dev().create_buffer(test::samples::upload_buffer(TextureBytes), error);
			ASSERT_TRUE(test::ok(seed.is_valid(), error));
			const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(TextureBytes), error);
			ASSERT_TRUE(test::ok(readback.is_valid(), error));
			if (mappable())
			{
				fill(seed, TextureBytes, SeededPattern);
				fill(readback, TextureBytes, OtherPattern);
			}

			{
				test::recording recording(dev());
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				const azo::array whole{ buffer_region(WholeExtent) };
				const azo::array toCopyDst{ transition(target, Discarded, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(target, seed, whole, error), error));
				const azo::array afterSeed{ transition(target, CopyDst, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = afterSeed }, error), error));

				calls(recording.list());

				const azo::array toCopySrc{ transition(target, CopyDst, CopySrc) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, target, whole, error), error));
				submit(recording);
			}

			if (mappable() && expected.has_value())
			{
				expect_holds(readback, TextureBytes, *expected);
			}

			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a call with no work raised a validation error");

			EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(seed, {}, &error), error));
		}
	};

	AZO_RHI_BACKEND_SUITE(empty_transfer_test);

	TEST_P(empty_transfer_test, CopyBufferToTextureWithNoWorkSucceedsAndKeepsTheTexture)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::buffer_handle other = dev().create_buffer(test::samples::upload_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(other.is_valid(), error));
		if (mappable())
		{
			fill(other, TextureBytes, OtherPattern);
		}

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array flat{ buffer_region(FlatExtent) };
				EXPECT_TRUE(test::ok(list.copy_buffer_to_texture(target, other, {}, callError), callError)) << "an empty region list was refused";
				EXPECT_TRUE(test::ok(list.copy_buffer_to_texture(target, other, flat, callError), callError)) << "a zero-extent region was refused";
				const azo::array aspectless{ aspectless_buffer_region() };
				EXPECT_TRUE(test::ok(list.copy_buffer_to_texture(target, other, aspectless, callError), callError)) << "a region naming no aspect was refused";
				EXPECT_TRUE(refused_as_invalid_handle(list.copy_buffer_to_texture(rhi::texture_handle{}, other, {}, callError), callError))
					<< "an invalid texture was accepted";
				EXPECT_TRUE(refused_as_invalid_handle(list.copy_buffer_to_texture(target, rhi::buffer_handle{}, {}, callError), callError))
					<< "an invalid buffer was accepted";
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyTextureToBufferWithNoWorkSucceedsAndKeepsTheBuffer)
	{
		rhi::error error{};
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		if (mappable())
		{
			fill(readback, TextureBytes, SeededPattern);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::error callError{};
			const azo::array flat{ buffer_region(FlatExtent) };
			EXPECT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, source, {}, callError), callError)) << "an empty region list was refused";
			EXPECT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, source, flat, callError), callError)) << "a zero-extent region was refused";
			const azo::array aspectless{ aspectless_buffer_region() };
			EXPECT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, source, aspectless, callError), callError))
				<< "a region naming no aspect was refused";
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().copy_texture_to_buffer(rhi::buffer_handle{}, source, {}, callError), callError))
				<< "an invalid buffer was accepted";
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().copy_texture_to_buffer(readback, rhi::texture_handle{}, {}, callError), callError))
				<< "an invalid texture was accepted";
			submit(recording);
		}

		if (mappable())
		{
			expect_holds(readback, TextureBytes, SeededPattern);
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a call with no work raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyTextureWithNoWorkSucceedsAndKeepsTheTexture)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array flat{ texture_region(FlatExtent) };
				EXPECT_TRUE(test::ok(list.copy_texture(target, source, {}, callError), callError)) << "an empty region list was refused";
				EXPECT_TRUE(test::ok(list.copy_texture(target, source, flat, callError), callError)) << "a zero-extent region was refused";

				const azo::array aspectless = aspectless_on_each_side(texture_region(WholeExtent));
				EXPECT_TRUE(test::ok(list.copy_texture(target, source, aspectless, callError), callError)) << "a region naming no aspect was refused";
				EXPECT_TRUE(refused_as_invalid_handle(list.copy_texture(rhi::texture_handle{}, source, {}, callError), callError))
					<< "an invalid destination was accepted";
				EXPECT_TRUE(refused_as_invalid_handle(list.copy_texture(target, rhi::texture_handle{}, {}, callError), callError))
					<< "an invalid source was accepted";
			});

		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, BlitWithNoWorkSucceedsAndKeepsTheTexture)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));

		{
			test::recording probe(dev());
			ASSERT_TRUE(test::ok(probe.is_recording(), probe.get_error()));
			if (!probe.list().blit(target, source, {}, rhi::filter::eLinear, error) && error.code == rhi::error_code::eUnsupportedFeature)
			{
				AZO_DISCARD(probe.end());
				AZO_DISCARD(dev().destroy(source));
				AZO_DISCARD(dev().destroy(target));
				GTEST_SKIP() << current_backend().displayName << " has no blit: " << test::describe(error);
			}

			AZO_DISCARD(probe.end());
		}

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array flat{ flat_blit() };
				EXPECT_TRUE(test::ok(list.blit(target, source, {}, rhi::filter::eLinear, callError), callError)) << "an empty region list was refused";
				EXPECT_TRUE(test::ok(list.blit(target, source, flat, rhi::filter::eLinear, callError), callError)) << "a flat destination was refused";

				const azo::array aspectless = aspectless_on_each_side(whole_blit());
				EXPECT_TRUE(test::ok(list.blit(target, source, aspectless, rhi::filter::eLinear, callError), callError))
					<< "a region naming no aspect was refused";
				EXPECT_TRUE(refused_as_invalid_handle(list.blit(rhi::texture_handle{}, source, {}, rhi::filter::eLinear, callError), callError))
					<< "an invalid destination was accepted";
				EXPECT_TRUE(refused_as_invalid_handle(list.blit(target, rhi::texture_handle{}, {}, rhi::filter::eLinear, callError), callError))
					<< "an invalid source was accepted";
			});

		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, ResolveTextureWithNoWorkSucceedsAndKeepsTheTexture)
	{
		rhi::texture_desc multisampledDesc = test::samples::color_target_2d();
		multisampledDesc.usage			   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment) | rhi::texture_usage::eCopySrc;
		multisampledDesc.samples		   = rhi::sample_count::e4;

		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle multisampled = dev().create_texture(multisampledDesc, error);
		ASSERT_TRUE(test::ok(multisampled.is_valid(), error));

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array flat{ resolve_region(FlatExtent) };
				EXPECT_TRUE(test::ok(list.resolve_texture(target, multisampled, {}, callError), callError)) << "an empty region list was refused";
				EXPECT_TRUE(test::ok(list.resolve_texture(target, multisampled, flat, callError), callError)) << "a zero-extent region was refused";

				const azo::array aspectless = aspectless_on_each_side(resolve_region(WholeExtent));
				EXPECT_TRUE(test::ok(list.resolve_texture(target, multisampled, aspectless, callError), callError))
					<< "a region naming no aspect was refused";
				EXPECT_TRUE(refused_as_invalid_handle(list.resolve_texture(rhi::texture_handle{}, multisampled, {}, callError), callError))
					<< "an invalid destination was accepted";
				EXPECT_TRUE(refused_as_invalid_handle(list.resolve_texture(target, rhi::texture_handle{}, {}, callError), callError))
					<< "an invalid source was accepted";
			});

		EXPECT_TRUE(test::ok(dev().destroy(multisampled, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, ClearTextureWithNoWorkSucceedsAndKeepsTheTexture)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::clear_color color
		{
			.r = 1.0f,
			.g = 1.0f,
			.b = 1.0f,
			.a = 1.0f,
		};

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				rhi::texture_subresource_range noMips{};
				noMips.mipCount = 0;

				rhi::texture_subresource_range noLayers{};
				noLayers.layerCount = 0;
				const azo::array flat{ noMips, noLayers };
				EXPECT_TRUE(test::ok(list.clear_texture(target, color, {}, callError), callError)) << "an empty range list was refused";
				EXPECT_TRUE(test::ok(list.clear_texture(target, color, flat, callError), callError)) << "ranges naming no subresource were refused";
				EXPECT_TRUE(refused_as_invalid_handle(list.clear_texture(rhi::texture_handle{}, color, {}, callError), callError))
					<< "an invalid texture was accepted";
			});

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, ClearBufferWithNoBytesSucceedsAndKeepsTheBuffer)
	{
		rhi::error error{};
		const rhi::buffer_handle seed = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(seed.is_valid(), error));
		const rhi::buffer_handle storage = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(storage.is_valid(), error));
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		if (mappable())
		{
			fill(seed, test::samples::BufferSize, SeededPattern);
			fill(readback, test::samples::BufferSize, OtherPattern);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			const azo::array toCopyDst
			{
				rhi::buffer_barrier{
					.buffer = storage,
					.before = Discarded,
					.after	= CopyDst,
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopyDst }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(storage, 0, seed, 0, test::samples::BufferSize, error), error));

			rhi::error callError{};
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(storage, 0, 0, 0xffffffffu, callError), callError)) << "a zero-byte clear was refused";
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().clear_buffer(rhi::buffer_handle{}, 0, 0, 0xffffffffu, callError), callError))
				<< "an invalid buffer was accepted";

			const azo::array toCopySrc
			{
				rhi::buffer_barrier{
					.buffer = storage,
					.before = CopyDst,
					.after	= CopySrc,
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopySrc }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(readback, 0, storage, 0, test::samples::BufferSize, error), error));
			submit(recording);
		}

		if (mappable())
		{
			expect_holds(readback, test::samples::BufferSize, SeededPattern);
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a call with no work raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(storage, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(seed, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyBufferAndGenerateMipsRefuseAnInvalidHandle)
	{
		rhi::error error{};
		const rhi::buffer_handle source = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle destination = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(destination.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::error callError{};
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().copy_buffer(rhi::buffer_handle{}, 0, source, 0, 0, callError), callError))
				<< "an invalid destination was accepted";
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().copy_buffer(destination, 0, rhi::buffer_handle{}, 0, 0, callError), callError))
				<< "an invalid source was accepted";
			EXPECT_TRUE(refused_as_invalid_handle(recording.list().generate_mips(rhi::texture_handle{}, callError), callError))
				<< "an invalid texture was accepted";
			submit(recording);
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a refused call raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(destination, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyBufferToTextureSkipsOnlyTheEmptyRegions)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		expect_target_holds(target,
			OtherPattern,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array mixed{ buffer_region(FlatExtent), buffer_region(WholeExtent) };
				EXPECT_TRUE(test::ok(list.copy_buffer_to_texture(target, other, mixed, callError), callError)) << "a list with one empty region was refused";
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyTextureToBufferSkipsOnlyTheEmptyRegions)
	{
		rhi::error error{};
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(TextureBytes), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		if (mappable())
		{
			fill(readback, TextureBytes, SeededPattern);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			seed_source(recording.list(), source, other);
			rhi::error callError{};
			const azo::array mixed{ buffer_region(FlatExtent), buffer_region(WholeExtent) };
			EXPECT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, source, mixed, callError), callError))
				<< "a list with one empty region was refused";
			submit(recording);
		}

		if (mappable())
		{
			expect_holds(readback, TextureBytes, OtherPattern);
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a list with one empty region raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
	}

	TEST_P(empty_transfer_test, CopyTextureSkipsOnlyTheEmptyRegions)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		expect_target_holds(target,
			OtherPattern,
			[&](rhi::command_list & list)
			{
				seed_source(list, source, other);
				rhi::error callError{};
				const azo::array mixed{ texture_region(FlatExtent), texture_region(WholeExtent) };
				EXPECT_TRUE(test::ok(list.copy_texture(target, source, mixed, callError), callError)) << "a list with one empty region was refused";
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, BlitSkipsOnlyTheEmptyRegions)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));

		{
			test::recording probe(dev());
			ASSERT_TRUE(test::ok(probe.is_recording(), probe.get_error()));
			if (!probe.list().blit(target, source, {}, rhi::filter::eNearest, error) && error.code == rhi::error_code::eUnsupportedFeature)
			{
				AZO_DISCARD(probe.end());
				AZO_DISCARD(dev().destroy(source));
				AZO_DISCARD(dev().destroy(target));
				GTEST_SKIP() << current_backend().displayName << " has no blit: " << test::describe(error);
			}

			AZO_DISCARD(probe.end());
		}

		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		expect_target_holds(target,
			OtherPattern,
			[&](rhi::command_list & list)
			{
				seed_source(list, source, other);
				rhi::error callError{};
				const azo::array mixed{ flat_blit(), whole_blit() };
				EXPECT_TRUE(test::ok(list.blit(target, source, mixed, rhi::filter::eNearest, callError), callError))
					<< "a list with one empty region was refused";
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, ResolveTextureSkipsOnlyTheEmptyRegions)
	{
		rhi::texture_desc multisampledDesc = test::samples::color_target_2d();
		multisampledDesc.usage			   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment) | rhi::texture_usage::eCopySrc;
		multisampledDesc.samples		   = rhi::sample_count::e4;

		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle multisampled = dev().create_texture(multisampledDesc, error);
		ASSERT_TRUE(test::ok(multisampled.is_valid(), error));

		constexpr rhi::resource_state ResolveSrc
		{
			.use	= rhi::resource_use::eResolveSrc,
			.stages = rhi::stage::eResolve,
		};

		constexpr rhi::resource_state ResolveDst
		{
			.use	= rhi::resource_use::eResolveDst,
			.stages = rhi::stage::eResolve,
		};

		expect_target_holds(target,
			std::nullopt,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				const azo::array toResolve{ transition(multisampled, Discarded, ResolveSrc), transition(target, CopyDst, ResolveDst) };
				ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toResolve }, callError), callError));
				const azo::array mixed{ resolve_region(FlatExtent), resolve_region(WholeExtent) };
				EXPECT_TRUE(test::ok(list.resolve_texture(target, multisampled, mixed, callError), callError)) << "a list with one empty region was refused";
				const azo::array back{ transition(target, ResolveDst, CopyDst) };
				ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = back }, callError), callError));
			});

		EXPECT_TRUE(test::ok(dev().destroy(multisampled, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, ClearTextureSkipsOnlyTheEmptyRanges)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::clear_color color
		{
			.r = 1.0f,
			.g = 1.0f,
			.b = 1.0f,
			.a = 1.0f,
		};

		expect_target_holds(target,
			0xff,
			[&](rhi::command_list & list)
			{
				rhi::error callError{};
				rhi::texture_subresource_range noMips{};
				noMips.mipCount = 0;
				const azo::array mixed{ noMips, rhi::texture_subresource_range{} };
				EXPECT_TRUE(test::ok(list.clear_texture(target, color, mixed, callError), callError)) << "a list with one empty range was refused";
			});

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, PushConstantsWithNoBytesSucceeds)
	{
		rhi::error error{};
		const test::samples::uniform_layout setLayout;
		const rhi::descriptor_set_layout_handle set = dev().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));
		const test::samples::simple_pipeline_layout pipelineLayout(set);
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::error callError{};
			EXPECT_TRUE(test::ok(recording.list().push_constants(layout, rhi::shader_stage::eAll, 0, 0, nullptr, callError), callError))
				<< "an empty push was refused";
			EXPECT_TRUE(test::ok(recording.list().push_constants(layout, rhi::shader_stage::eAll, 4, 0, nullptr, callError), callError))
				<< "an empty push at an offset was refused";
			if (caps().apiId == rhi::vulkan_api::Id || caps().apiId == rhi::d3d12_api::Id)
			{
				EXPECT_FALSE(recording.list().push_constants(rhi::pipeline_layout_handle{}, rhi::shader_stage::eAll, 0, 0, nullptr, callError))
					<< "an empty push through an invalid layout was accepted";
			}

			submit(recording);
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "an empty push raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(set, {}, &error), error));
	}

	TEST_P(empty_transfer_test, BlitFromAFlatSourceStillWritesTheDestination)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		if (!has_blit(target, source))
		{
			AZO_DISCARD(dev().destroy(source, {}, &error));
			AZO_DISCARD(dev().destroy(target, {}, &error));
			GTEST_SKIP() << current_backend().displayName << " has no blit";
		}

		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		rhi::texture_blit flatSource  = whole_blit();
		flatSource.srcOffsets.at(0).x = 8;
		flatSource.srcOffsets.at(1).x = 8;

		expect_target_holds(target,
			OtherPattern,
			[&](rhi::command_list & list)
			{
				seed_source(list, source, other);
				rhi::error callError{};
				const azo::array regions{ flatSource };
				EXPECT_TRUE(test::ok(list.blit(target, source, regions, rhi::filter::eNearest, callError), callError))
					<< "a blit from a flat source into a real destination was refused";
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, BlitRefusesA2DRegionThatDoesNotSpanDepthZeroToOne)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		if (!has_blit(target, source))
		{
			AZO_DISCARD(dev().destroy(source, {}, &error));
			AZO_DISCARD(dev().destroy(target, {}, &error));
			GTEST_SKIP() << current_backend().displayName << " has no blit";
		}

		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		rhi::texture_blit flatDestinationDepth	= whole_blit();
		flatDestinationDepth.dstOffsets.at(1).z = 0;
		rhi::texture_blit flatSourceDepth		= whole_blit();
		flatSourceDepth.srcOffsets.at(1).z		= 0;

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				seed_source(list, source, other);
				rhi::error callError{};
				const azo::array destinationOnly{ flatDestinationDepth };
				EXPECT_FALSE(list.blit(target, source, destinationOnly, rhi::filter::eNearest, callError))
					<< "a 2D blit whose destination leaves z at zero was accepted";
				EXPECT_EQ(callError.code, rhi::error_code::eInvalidArgument);
				const azo::array sourceOnly{ flatSourceDepth };
				EXPECT_FALSE(list.blit(target, source, sourceOnly, rhi::filter::eNearest, callError)) << "a 2D blit whose source leaves z at zero was accepted";
				EXPECT_EQ(callError.code, rhi::error_code::eInvalidArgument);
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(empty_transfer_test, BlitRefusesABoxOutsideItsSubresourceAndRecordsNothingFromTheList)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_handle source = dev().create_texture(copyable_target(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		if (!has_blit(target, source))
		{
			AZO_DISCARD(dev().destroy(source));
			AZO_DISCARD(dev().destroy(target));
			GTEST_SKIP() << current_backend().displayName << " has no blit";
		}

		const rhi::buffer_handle other = upload_holding(OtherPattern);
		ASSERT_TRUE(other.is_valid());

		constexpr std::int32_t Dim		  = static_cast<std::int32_t>(test::samples::TextureDim);
		rhi::texture_blit pastTheRight	  = whole_blit();
		pastTheRight.dstOffsets.at(1).x	  = Dim + 1;
		rhi::texture_blit beforeTheLeft	  = whole_blit();
		beforeTheLeft.dstOffsets.at(0).x  = -1;
		rhi::texture_blit pastTheBottom	  = whole_blit();
		pastTheBottom.srcOffsets.at(1).y  = Dim + 1;
		rhi::texture_blit missingMip	  = whole_blit();
		missingMip.dstSubresource.mip	  = 1;
		rhi::texture_blit missingLayer	  = whole_blit();
		missingLayer.srcSubresource.layer = 1;

		expect_target_kept(target,
			[&](rhi::command_list & list)
			{
				seed_source(list, source, other);
				for (const rhi::texture_blit & outside : { pastTheRight, beforeTheLeft, pastTheBottom, missingMip, missingLayer })
				{
					rhi::error callError{};
					const azo::array regions{ outside };
					EXPECT_FALSE(list.blit(target, source, regions, rhi::filter::eNearest, callError)) << "a blit box outside its subresource was accepted";
					EXPECT_EQ(callError.code, rhi::error_code::eInvalidArgument);
				}

				rhi::error callError{};
				const azo::array mixed{ whole_blit(), pastTheRight };
				EXPECT_FALSE(list.blit(target, source, mixed, rhi::filter::eNearest, callError)) << "a list with one box outside its subresource was accepted";
				EXPECT_EQ(callError.code, rhi::error_code::eInvalidArgument);
			});

		EXPECT_TRUE(test::ok(dev().destroy(other, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

} // namespace

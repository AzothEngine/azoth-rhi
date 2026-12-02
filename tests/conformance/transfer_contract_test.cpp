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
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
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
#include <span>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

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

	[[nodiscard]] rhi::buffer_barrier buffer_transition(
		const rhi::buffer_handle buffer, const rhi::resource_state before, const rhi::resource_state after) AZO_NOEXCEPT
	{
		return rhi::buffer_barrier{
			.buffer = buffer,
			.before = before,
			.after	= after,
		};
	}

	[[nodiscard]] bool refused_as_invalid_argument(const bool accepted, const rhi::error & error) AZO_NOEXCEPT
	{
		return !accepted && error.code == rhi::error_code::eInvalidArgument;
	}

	// Writes value little-endian into each whole word from offset up to offset plus size.
	void write_words(azo::vector<std::uint8_t> & bytes, const std::uint64_t offset, const std::uint64_t size, const std::uint32_t value)
	{
		for (std::uint64_t at = offset; at + 4 <= offset + size; at += 4)
		{
			for (std::uint64_t lane = 0; lane < 4; ++lane)
			{
				bytes.at(at + lane) = static_cast<std::uint8_t>((value >> (lane * 8)) & 0xffu);
			}
		}
	}

	class transfer_contract_test : public test::backend_test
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

		[[nodiscard]] azo::vector<std::uint8_t> read(const rhi::buffer_handle buffer, const std::uint64_t size)
		{
			rhi::error error{};
			const rhi::mapped_memory mapped = dev().map(buffer, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
			EXPECT_NE(mapped.data, nullptr) << test::describe(error);
			if (mapped.data == nullptr)
			{
				return {};
			}

			if (!mapped.coherent)
			{
				EXPECT_TRUE(test::ok(dev().invalidate_mapped_range(buffer, 0, size, error), error));
			}

			azo::vector<std::uint8_t> observed(size, 0);
			std::memcpy(observed.data(), mapped.data, observed.size());
			AZO_DISCARD(dev().unmap(buffer, error));

			return observed;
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
										 .debugName	   = "transferContract",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));
			EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		}

		template <class Calls>
		void expect_storage_holds(const std::uint64_t size, const azo::vector<std::uint8_t> & expected, Calls && calls)
		{
			rhi::error error{};
			const rhi::buffer_handle storage = dev().create_buffer(test::samples::storage_buffer(size), error);
			ASSERT_TRUE(test::ok(storage.is_valid(), error));
			const rhi::buffer_handle seed = dev().create_buffer(test::samples::upload_buffer(size), error);
			ASSERT_TRUE(test::ok(seed.is_valid(), error));
			const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(size), error);
			ASSERT_TRUE(test::ok(readback.is_valid(), error));
			if (mappable())
			{
				fill(seed, size, SeededPattern);
				fill(readback, size, OtherPattern);
			}

			{
				test::recording recording(dev());
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				const azo::array toCopyDst{ buffer_transition(storage, Discarded, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopyDst }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_buffer(storage, 0, seed, 0, size, error), error));
				const azo::array afterSeed{ buffer_transition(storage, CopyDst, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = afterSeed }, error), error));

				calls(recording.list(), storage);

				const azo::array toCopySrc{ buffer_transition(storage, CopyDst, CopySrc) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopySrc }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_buffer(readback, 0, storage, 0, size, error), error));
				submit(recording);
			}

			if (mappable())
			{
				EXPECT_EQ(read(readback, size), expected) << "the buffer does not hold what the clears should leave in it";
			}

			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a clear raised a validation error");

			EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(seed, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(storage, {}, &error), error));
		}

		template <class Calls, class Cleared>
		void expect_texture_holds(const rhi::texture_type type, const std::uint32_t mips, const std::uint32_t layers, Calls && calls, Cleared && cleared)
		{
			constexpr std::uint32_t Dim = 16;

			rhi::texture_desc desc = test::samples::color_target_2d(Dim);
			desc.type			   = type;
			desc.mipLevels		   = mips;
			desc.arrayLayers	   = layers;
			desc.usage |= rhi::texture_usage::eCopyDst;

			azo::vector<rhi::buffer_texture_copy> regions;
			std::uint64_t totalBytes = 0;
			for (std::uint32_t layer = 0; layer < layers; ++layer)
			{
				for (std::uint32_t mip = 0; mip < mips; ++mip)
				{
					rhi::buffer_texture_copy region{};
					region.bufferOffset		 = totalBytes;
					region.subresource.mip	 = mip;
					region.subresource.layer = layer;
					region.textureExtent	 = rhi::extent_3d{
						.width	= Dim >> mip,
						.height = Dim >> mip,
						.depth	= 1,
					};
					regions.push_back(region);
					totalBytes += static_cast<std::uint64_t>(Dim >> mip) * (Dim >> mip) * 4u;
				}
			}

			rhi::error error{};
			const rhi::texture_handle target = dev().create_texture(desc, error);
			ASSERT_TRUE(test::ok(target.is_valid(), error));
			const rhi::buffer_handle seed = dev().create_buffer(test::samples::upload_buffer(totalBytes), error);
			ASSERT_TRUE(test::ok(seed.is_valid(), error));
			const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(totalBytes), error);
			ASSERT_TRUE(test::ok(readback.is_valid(), error));
			if (mappable())
			{
				fill(seed, totalBytes, SeededPattern);
				fill(readback, totalBytes, OtherPattern);
			}

			const auto whole = [&](const rhi::resource_state before, const rhi::resource_state after)
			{
				return rhi::texture_barrier{
					.texture = target,
					.before	 = before,
					.after	 = after,
					.range	 = test::samples::whole_color_range(),
				};
			};

			{
				test::recording recording(dev());
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				const azo::array toCopyDst{ whole(Discarded, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(target, seed, regions, error), error));
				const azo::array afterSeed{ whole(CopyDst, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = afterSeed }, error), error));

				calls(recording.list(), target);

				const azo::array toCopySrc{ whole(CopyDst, CopySrc) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, target, regions, error), error));
				submit(recording);
			}

			if (mappable())
			{
				const azo::vector<std::uint8_t> observed = read(readback, totalBytes);
				ASSERT_EQ(observed.size(), totalBytes);
				for (const rhi::buffer_texture_copy & region : regions)
				{
					const bool expectCleared  = cleared(region.subresource.mip, region.subresource.layer);
					const std::uint64_t bytes = static_cast<std::uint64_t>(region.textureExtent.width) * region.textureExtent.height * 4u;
					const auto first		  = observed.begin() + static_cast<std::ptrdiff_t>(region.bufferOffset);
					const azo::vector<std::uint8_t> subresource(first, first + static_cast<std::ptrdiff_t>(bytes));
					EXPECT_EQ(subresource, azo::vector<std::uint8_t>(bytes, expectCleared ? 0xff : SeededPattern))
						<< "mip " << region.subresource.mip << " layer " << region.subresource.layer
						<< (expectCleared ? " was not cleared" : " was cleared outside the range");
				}
			}

			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a clear raised a validation error");

			EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(seed, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		}
	};

	constexpr rhi::clear_color White
	{
		.r = 1.0f,
		.g = 1.0f,
		.b = 1.0f,
		.a = 1.0f,
	};

	[[nodiscard]] rhi::texture_subresource_range subresources(
		const std::uint32_t baseMip, const std::uint32_t mipCount, const std::uint32_t baseLayer, const std::uint32_t layerCount) AZO_NOEXCEPT
	{
		rhi::texture_subresource_range range{};
		range.baseMip	 = baseMip;
		range.mipCount	 = mipCount;
		range.baseLayer	 = baseLayer;
		range.layerCount = layerCount;

		return range;
	}

	AZO_RHI_BACKEND_SUITE(transfer_contract_test);

	TEST_P(transfer_contract_test, ClearBufferRefusesAnOffsetOrSizeOffTheWordGrid)
	{
		constexpr std::uint64_t Size = test::samples::BufferSize;
		const azo::vector<std::uint8_t> untouched(Size, SeededPattern);

		expect_storage_holds(Size,
			untouched,
			[&](rhi::command_list & list, const rhi::buffer_handle storage)
			{
				rhi::error callError{};
				EXPECT_TRUE(refused_as_invalid_argument(list.clear_buffer(storage, 2, 4, 0x01020304u, callError), callError))
					<< "a misaligned offset was accepted";
				EXPECT_TRUE(refused_as_invalid_argument(list.clear_buffer(storage, 0, 6, 0x01020304u, callError), callError))
					<< "a misaligned size was accepted";
				EXPECT_TRUE(refused_as_invalid_argument(list.clear_buffer(storage, 0, 3, 0xffffffffu, callError), callError))
					<< "a size below one word was accepted";
				EXPECT_TRUE(refused_as_invalid_argument(list.clear_buffer(storage, 2, rhi::WholeSize, 0x01020304u, callError), callError))
					<< "a misaligned offset with the whole size was accepted";
			});
	}

	TEST_P(transfer_contract_test, ClearBufferRefusesARangePastTheEndAndSkipsAnEmptyOneThere)
	{
		constexpr std::uint64_t Size = test::samples::BufferSize;
		const azo::vector<std::uint8_t> untouched(Size, SeededPattern);

		expect_storage_holds(Size,
			untouched,
			[&](rhi::command_list & list, const rhi::buffer_handle storage)
			{
				rhi::error callError{};
				EXPECT_TRUE(refused_as_invalid_argument(list.clear_buffer(storage, 4, Size, 0x01020304u, callError), callError))
					<< "a clear running past the end was accepted";
				EXPECT_TRUE(test::ok(list.clear_buffer(storage, Size + 4, rhi::WholeSize, 0x01020304u, callError), callError))
					<< "a whole-size clear starting past the end was refused";
				EXPECT_TRUE(test::ok(list.clear_buffer(storage, 2, 0, 0x01020304u, callError), callError))
					<< "an empty clear at a misaligned offset was refused";
			});
	}

	TEST_P(transfer_contract_test, ClearBufferFillsExactlyTheWordsItNames)
	{
		constexpr std::uint64_t Size = test::samples::BufferSize;
		azo::vector<std::uint8_t> expected(Size, SeededPattern);
		write_words(expected, 4, 8, 0x01020304u);
		write_words(expected, 32, 12, 0xa5a5a5a5u);

		expect_storage_holds(Size,
			expected,
			[&](rhi::command_list & list, const rhi::buffer_handle storage)
			{
				rhi::error callError{};
				EXPECT_TRUE(test::ok(list.clear_buffer(storage, 4, 8, 0x01020304u, callError), callError)) << "a clear of two words was refused";
				EXPECT_TRUE(test::ok(list.clear_buffer(storage, 32, 12, 0xa5a5a5a5u, callError), callError))
					<< "a byte-pattern clear of three words was refused";
			});
	}

	TEST_P(transfer_contract_test, ClearBufferWithTheWholeSizeFillsToTheLastWholeWord)
	{
		constexpr std::uint64_t Size = test::samples::BufferSize + 2;
		for (const std::uint32_t value : { 0x01020304u, 0xa5a5a5a5u })
		{
			SCOPED_TRACE(value);
			azo::vector<std::uint8_t> expected(Size, SeededPattern);
			write_words(expected, 8, Size - 8, value);

			expect_storage_holds(Size,
				expected,
				[&](rhi::command_list & list, const rhi::buffer_handle storage)
				{
					rhi::error callError{};
					EXPECT_TRUE(test::ok(list.clear_buffer(storage, 8, rhi::WholeSize, value, callError), callError)) << "a whole-size clear was refused";
					EXPECT_TRUE(test::ok(list.clear_buffer(storage, Size - 2, rhi::WholeSize, value, callError), callError))
						<< "a whole-size clear with less than one word left was refused";
				});
		}
	}

	TEST_P(transfer_contract_test, ClearTextureClearsEveryMipAndLayerOfItsRange)
	{
		expect_texture_holds(rhi::texture_type::eTex2D,
			3,
			3,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				rhi::error callError{};
				const azo::array ranges{ subresources(0, 2, 1, rhi::AllLayers) };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, ranges, callError), callError));
			},
			[](const std::uint32_t mip, const std::uint32_t layer)
			{
				return mip < 2 && layer >= 1;
			});
	}

	TEST_P(transfer_contract_test, ClearTextureClearsTheFacesOfACubeItNames)
	{
		expect_texture_holds(rhi::texture_type::eTexCube,
			1,
			6,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				rhi::error callError{};
				const azo::array ranges{ subresources(0, 1, 2, rhi::AllLayers) };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, ranges, callError), callError));
			},
			[](const std::uint32_t, const std::uint32_t layer)
			{
				return layer >= 2;
			});
	}

	TEST_P(transfer_contract_test, ClearTextureRefusesARangeThatRunsPastTheEnd)
	{
		expect_texture_holds(rhi::texture_type::eTex2D,
			3,
			3,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				const azo::array pastTheEnd
				{
					subresources(3, 1, 0, 1),
					subresources(0, 1, 3, 1),
					subresources(3, 1, 0, rhi::AllLayers),
					subresources(1, 3, 0, 1),
					subresources(0, 1, 2, 2),
				};
				for (const rhi::texture_subresource_range & range : pastTheEnd)
				{
					SCOPED_TRACE(
						testing::Message() << "mips " << range.baseMip << "+" << range.mipCount << " layers " << range.baseLayer << "+" << range.layerCount);
					rhi::error callError{};
					const azo::array ranges{ range };
					EXPECT_TRUE(refused_as_invalid_argument(list.clear_texture(target, White, ranges, callError), callError));
				}
			},
			[](const std::uint32_t, const std::uint32_t)
			{
				return false;
			});
	}

	TEST_P(transfer_contract_test, EmptyWorkIsANoOpAtAnyPositionWhileItsNeighborIsRefused)
	{
		constexpr std::uint64_t Size   = test::samples::BufferSize;
		constexpr std::uint32_t Mips   = 3;
		constexpr std::uint32_t Layers = 3;
		constexpr std::int32_t Dim	   = static_cast<std::int32_t>(test::samples::TextureDim);

		for (const rhi::validation_mode mode : { rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper })
		{
			SCOPED_TRACE(testing::Message() << "validation mode " << static_cast<int>(mode));
			rhi::device_desc deviceDesc = test::default_device_desc();
			deviceDesc.validation		= mode;
			const test::device_harness harness{ current_backend(), deviceDesc };
			ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));
			rhi::device device = harness.get();

			rhi::texture_desc layeredDesc = test::samples::color_target_2d(16);
			layeredDesc.mipLevels		  = Mips;
			layeredDesc.arrayLayers		  = Layers;
			layeredDesc.usage |= rhi::texture_usage::eCopyDst;
			rhi::texture_desc blitDesc = test::samples::color_target_2d();
			blitDesc.usage |= rhi::flags<rhi::texture_usage>(rhi::texture_usage::eCopyDst) | rhi::texture_usage::eCopySrc;

			rhi::error error{};
			const rhi::buffer_handle storage = device.create_buffer(test::samples::storage_buffer(Size), error);
			ASSERT_TRUE(test::ok(storage.is_valid(), error));
			const rhi::texture_handle layered = device.create_texture(layeredDesc, error);
			ASSERT_TRUE(test::ok(layered.is_valid(), error));
			const rhi::texture_handle target = device.create_texture(blitDesc, error);
			ASSERT_TRUE(test::ok(target.is_valid(), error));
			const rhi::texture_handle source = device.create_texture(blitDesc, error);
			ASSERT_TRUE(test::ok(source.is_valid(), error));

			{
				test::recording recording(device);
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				rhi::command_list & list = recording.list();

				const auto noOp = [](const bool accepted, const rhi::error & callError, const char * what)
				{
					EXPECT_TRUE(test::ok(accepted, callError)) << what << " was refused";
				};

				const auto refused = [](const bool accepted, const rhi::error & callError, const char * what)
				{
					EXPECT_TRUE(refused_as_invalid_argument(accepted, callError)) << what << " was accepted";
				};

				const auto clearBuffer = [&](const std::uint64_t offset, const std::uint64_t size, rhi::error & callError)
				{
					return list.clear_buffer(storage, offset, size, 0u, callError);
				};

				const auto clearTexture = [&](const rhi::texture_subresource_range & range, rhi::error & callError)
				{
					const azo::array ranges{ range };
					return list.clear_texture(layered, White, ranges, callError);
				};

				rhi::error e{};
				noOp(clearBuffer(Size, 0, e), e, "clearBuffer of 0 bytes at offset == size");
				refused(clearBuffer(Size, 4, e), e, "clearBuffer of a word at offset == size");
				noOp(clearBuffer(2, 0, e), e, "clearBuffer of 0 bytes at a misaligned offset");
				refused(clearBuffer(2, 4, e), e, "clearBuffer of a word at a misaligned offset");
				noOp(clearBuffer(Size + 8, 0, e), e, "clearBuffer of 0 bytes past the end");
				refused(clearBuffer(Size + 8, 4, e), e, "clearBuffer of a word past the end");
				noOp(clearBuffer(Size, rhi::WholeSize, e), e, "clearBuffer of WholeSize at offset == size");
				noOp(clearBuffer(Size + 8, rhi::WholeSize, e), e, "clearBuffer of WholeSize past the end");
				refused(clearBuffer(2, rhi::WholeSize, e), e, "clearBuffer of WholeSize from a misaligned offset");

				noOp(clearTexture(subresources(Mips, 0, 0, 1), e), e, "clearTexture of 0 mips at baseMip == mipLevels");
				refused(clearTexture(subresources(Mips, 1, 0, 1), e), e, "clearTexture of a mip at baseMip == mipLevels");
				noOp(clearTexture(subresources(0, 1, Layers, 0), e), e, "clearTexture of 0 layers at baseLayer == layers");
				refused(clearTexture(subresources(0, 1, Layers, 1), e), e, "clearTexture of a layer at baseLayer == layers");
				noOp(clearTexture(subresources(Mips, rhi::AllMips, 0, 1), e), e, "clearTexture of AllMips at baseMip == mipLevels");
				noOp(clearTexture(subresources(Mips + 1, rhi::AllMips, 0, 1), e), e, "clearTexture of AllMips one past the end");
				refused(clearTexture(subresources(1, Mips, 0, 1), e), e, "clearTexture of explicit mips running past the end");
				noOp(clearTexture(subresources(0, 1, Layers, rhi::AllLayers), e), e, "clearTexture of AllLayers at baseLayer == layers");
				noOp(clearTexture(subresources(0, 1, Layers + 1, rhi::AllLayers), e), e, "clearTexture of AllLayers one past the end");
				refused(clearTexture(subresources(0, 1, 2, 2), e), e, "clearTexture of explicit layers running past the end");
				noOp(clearTexture(subresources(1, 0, 1, 1), e), e, "clearTexture of an empty range inside");
				refused(clearTexture(subresources(1, 1, Layers + 1, 1), e), e, "clearTexture of a layer one past the end");

				if (list.blit(target, source, {}, rhi::filter::eNearest, e) || e.code != rhi::error_code::eUnsupportedFeature)
				{
					rhi::texture_blit flatAndDepthless{};
					flatAndDepthless.srcOffsets.at(1) = rhi::offset_3d{
						.x = Dim,
						.y = Dim,
						.z = 1,
					};
					flatAndDepthless.dstOffsets.at(0) = rhi::offset_3d{
						.x = Dim + 8,
						.y = 0,
						.z = 0,
					};
					flatAndDepthless.dstOffsets.at(1) = rhi::offset_3d{
						.x = Dim + 8,
						.y = Dim,
						.z = 0,
					};
					rhi::texture_blit depthless	 = flatAndDepthless;
					depthless.dstOffsets.at(0).x = 0;
					depthless.dstOffsets.at(1).x = Dim;
					const azo::array flat{ flatAndDepthless };
					const azo::array solid{ depthless };
					noOp(list.blit(target, source, flat, rhi::filter::eNearest, e), e, "a blit box flat in x past the end with z 0 to 0");
					refused(list.blit(target, source, solid, rhi::filter::eNearest, e), e, "a 2D blit box with z 0 to 0");
				}

				ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
			}

			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(device, "empty work at a bad position raised a validation error");

			EXPECT_TRUE(test::ok(device.destroy(source, {}, &error), error));
			EXPECT_TRUE(test::ok(device.destroy(target, {}, &error), error));
			EXPECT_TRUE(test::ok(device.destroy(layered, {}, &error), error));
			EXPECT_TRUE(test::ok(device.destroy(storage, {}, &error), error));
		}
	}

	TEST_P(transfer_contract_test, ClearTextureClearsARealRangeBesideSentinelRangesPastTheEnd)
	{
		expect_texture_holds(rhi::texture_type::eTex2D,
			3,
			3,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				rhi::error callError{};
				const azo::array ranges{ subresources(3, rhi::AllMips, 0, rhi::AllLayers), subresources(0, 1, 3, rhi::AllLayers), subresources(0, 1, 0, 1) };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, ranges, callError), callError));
			},
			[](const std::uint32_t mip, const std::uint32_t layer)
			{
				return mip == 0 && layer == 0;
			});
	}

	TEST_P(transfer_contract_test, ClearTextureRefusesAListWithOneBadRangeAndClearsNothingFromIt)
	{
		rhi::texture_subresource_range depthOnly = subresources(1, 1, 0, 1);
		depthOnly.aspects						 = rhi::texture_aspect::eDepth;
		rhi::texture_subresource_range stencil	 = subresources(1, 1, 0, 1);
		stencil.aspects |= rhi::texture_aspect::eStencil;
		rhi::texture_subresource_range noAspect		 = subresources(1, 1, 0, 1);
		noAspect.aspects							 = {};
		rhi::texture_subresource_range plane		 = subresources(1, 1, 0, 1);
		plane.aspects								 = rhi::texture_aspect::ePlane0;
		rhi::texture_subresource_range colorAndPlane = subresources(1, 1, 0, 1);
		colorAndPlane.aspects |= rhi::texture_aspect::ePlane1;

		expect_texture_holds(rhi::texture_type::eTex2D,
			3,
			3,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				for (const rhi::texture_subresource_range & bad : { subresources(3, 1, 0, 1), depthOnly, stencil, plane, colorAndPlane })
				{
					SCOPED_TRACE(testing::Message() << "mips " << bad.baseMip << "+" << bad.mipCount << " aspects " << bad.aspects.bits());
					rhi::error callError{};
					const azo::array ranges{ subresources(0, 1, 0, 1), bad };
					EXPECT_TRUE(refused_as_invalid_argument(list.clear_texture(target, White, ranges, callError), callError));
				}

				rhi::error callError{};
				rhi::texture_subresource_range emptyDepth = depthOnly;
				emptyDepth.mipCount						  = 0;
				const azo::array emptyOnly{ emptyDepth };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, emptyOnly, callError), callError)) << "an empty depth range was refused";
				rhi::texture_subresource_range noAspectPastTheEnd = noAspect;
				noAspectPastTheEnd.baseMip						  = 9;
				const azo::array noAspects{ noAspect, noAspectPastTheEnd };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, noAspects, callError), callError)) << "a range naming no aspect was refused";
			},
			[](const std::uint32_t, const std::uint32_t)
			{
				return false;
			});
	}

	TEST_P(transfer_contract_test, ClearTextureRefusesAMultiPlanarTexture)
	{
		rhi::device_desc deviceDesc = test::default_device_desc();
		deviceDesc.validation		= rhi::validation_mode::eOff;
		const test::device_harness harness{ current_backend(), deviceDesc };
		ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));
		rhi::device device = harness.get();
		AZO_RHI_REQUIRE_CAP(device.get_caps().supportsMultiPlanarFormats, "multi-planar formats");

		rhi::texture_desc planarDesc = test::samples::sampled_texture_2d(16, rhi::format::eG8B8R8Biplanar420UNorm);
		planarDesc.usage |= rhi::texture_usage::eColorAttachment;
		rhi::error error{};
		rhi::texture_handle planar = device.create_texture(planarDesc, error);
		if (!planar.is_valid())
		{
			planarDesc = test::samples::sampled_texture_2d(16, rhi::format::eG8B8R8Biplanar420UNorm);
			planar	   = device.create_texture(planarDesc, error);
		}

		ASSERT_TRUE(test::ok(planar.is_valid(), error));

		{
			test::recording recording(device);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error callError{};
			const azo::array whole{ subresources(0, 1, 0, 1) };
			EXPECT_TRUE(refused_as_invalid_argument(recording.list().clear_texture(planar, White, whole, callError), callError)) << test::describe(callError);
			EXPECT_STREQ(callError.message, rhi::detail_rhi::ClearFormatRule) << "something other than the format rule refused the clear";

			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(device, "a refused clear of a multi-planar texture raised a validation error");

		EXPECT_TRUE(test::ok(device.destroy(planar, {}, &error), error));
	}

	TEST_P(transfer_contract_test, ClearTextureRefusesATextureWithADepthOrCompressedFormat)
	{
		rhi::texture_desc depthDesc = test::samples::depth_target_2d(16);
		depthDesc.usage |= rhi::texture_usage::eCopyDst;
		const rhi::texture_desc compressedDesc = test::samples::sampled_texture_2d(16, rhi::format::eBC1RGBAUNorm);

		rhi::device_desc deviceDesc = test::default_device_desc();
		deviceDesc.validation		= rhi::validation_mode::eOff;
		const test::device_harness harness{ current_backend(), deviceDesc };
		ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));
		rhi::device device = harness.get();

		rhi::error error{};
		const rhi::texture_handle depth = device.create_texture(depthDesc, error);
		ASSERT_TRUE(test::ok(depth.is_valid(), error));
		const rhi::texture_handle compressed = device.create_texture(compressedDesc, error);
		ASSERT_TRUE(test::ok(compressed.is_valid(), error));

		{
			test::recording recording(device);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			for (const rhi::texture_handle target : { depth, compressed })
			{
				SCOPED_TRACE(testing::Message() << (target == depth ? "depth" : "compressed"));
				rhi::error callError{};
				const azo::array whole{ subresources(0, 1, 0, 1) };
				EXPECT_TRUE(refused_as_invalid_argument(recording.list().clear_texture(target, White, whole, callError), callError))
					<< test::describe(callError);
				EXPECT_STREQ(callError.message, rhi::detail_rhi::ClearFormatRule) << "something other than the format rule refused the clear";
				const azo::array empty{ subresources(0, 0, 0, 1) };
				EXPECT_TRUE(refused_as_invalid_argument(recording.list().clear_texture(target, White, empty, callError), callError))
					<< test::describe(callError);
				EXPECT_STREQ(callError.message, rhi::detail_rhi::ClearFormatRule) << "something other than the format rule refused the empty clear";
			}

			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(device, "a refused clear raised a validation error");

		EXPECT_TRUE(test::ok(device.destroy(compressed, {}, &error), error));
		EXPECT_TRUE(test::ok(device.destroy(depth, {}, &error), error));
	}

	TEST_P(transfer_contract_test, ClearTextureSkipsAnEmptyRangeAtAnyPosition)
	{
		expect_texture_holds(rhi::texture_type::eTex2D,
			3,
			3,
			[&](rhi::command_list & list, const rhi::texture_handle target)
			{
				rhi::error callError{};
				const azo::array pastTheEnd{ subresources(9, 0, 0, 1), subresources(0, 1, 9, 0), subresources(3, rhi::AllMips, 0, rhi::AllLayers) };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, pastTheEnd, callError), callError))
					<< "an empty range starting past the end was refused";
				const azo::array inside{ subresources(2, 0, 0, 1), subresources(0, 1, 2, 0) };
				EXPECT_TRUE(test::ok(list.clear_texture(target, White, inside, callError), callError)) << "an empty range starting inside was refused";
			},
			[](const std::uint32_t, const std::uint32_t)
			{
				return false;
			});
	}

} // namespace

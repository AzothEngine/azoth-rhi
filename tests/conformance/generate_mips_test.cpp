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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <cstring>
#include <ios>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class generate_mips_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(generate_mips_test);

	constexpr std::uint32_t BaseDim		  = 64;
	constexpr std::uint32_t Levels		  = 4;
	constexpr std::uint64_t BytesPerTexel = 4;

	constexpr azo::array<std::uint8_t, BytesPerTexel> Texel{ 0x20u, 0x48u, 0x90u, 0xFFu };

	constexpr std::uint64_t CopyAlignment = 256;

	[[nodiscard]] constexpr std::uint32_t level_dim(const std::uint32_t level) AZO_NOEXCEPT
	{
		const std::uint32_t dim = BaseDim >> level;

		return dim > 0 ? dim : 1;
	}

	[[nodiscard]] constexpr std::uint64_t level_bytes(const std::uint32_t level) AZO_NOEXCEPT
	{
		return std::uint64_t{ level_dim(level) } * level_dim(level) * BytesPerTexel;
	}

	[[nodiscard]] constexpr std::uint64_t level_offset(const std::uint32_t level) AZO_NOEXCEPT
	{
		std::uint64_t offset = 0;
		for (std::uint32_t below = 0; below < level; ++below)
		{
			offset += (level_bytes(below) + CopyAlignment - 1) / CopyAlignment * CopyAlignment;
		}

		return offset;
	}

	constexpr std::uint64_t ReadbackBytes = level_offset(Levels);

	[[nodiscard]] azo::vector<std::uint8_t> pattern(const std::uint64_t bytes)
	{
		azo::vector<std::uint8_t> data(static_cast<std::size_t>(bytes), 0);
		for (std::size_t byte = 0; byte < data.size(); ++byte)
		{
			data.at(byte) = Texel.at(byte % Texel.size());
		}

		return data;
	}

	[[nodiscard]] testing::AssertionResult matches_pattern(const azo::vector<std::uint8_t> & observed, const std::uint64_t offset, const std::uint64_t bytes)
	{
		if (observed.size() < offset + bytes)
		{
			return testing::AssertionFailure() << "the readback is " << observed.size() << " bytes, short of the level at " << offset;
		}

		for (std::uint64_t byte = 0; byte < bytes; ++byte)
		{
			const std::uint8_t expected = Texel.at(static_cast<std::size_t>(byte % Texel.size()));
			const std::uint8_t actual	= observed.at(static_cast<std::size_t>(offset + byte));
			if (actual != expected)
			{
				return testing::AssertionFailure() << "byte " << byte << " of the level reads 0x" << std::hex << unsigned{ actual } << " and not 0x"
												   << unsigned{ expected } << std::dec;
			}
		}

		return testing::AssertionSuccess();
	}

	struct mip_chain final
	{
		rhi::device device;
		rhi::texture_handle texture{};
		rhi::buffer_handle upload{};
		rhi::buffer_handle readback{};
		rhi::timeline_handle done{};

		explicit mip_chain(const rhi::device owner) AZO_NOEXCEPT : device(owner) {}

		mip_chain(const mip_chain &)			 = delete;
		mip_chain & operator=(const mip_chain &) = delete;
		mip_chain(mip_chain &&)					 = delete;
		mip_chain & operator=(mip_chain &&)		 = delete;

		~mip_chain()
		{
			if (done.is_valid())
			{
				AZO_DISCARD(device.destroy(done));
			}

			if (readback.is_valid())
			{
				AZO_DISCARD(device.destroy(readback));
			}

			if (upload.is_valid())
			{
				AZO_DISCARD(device.destroy(upload));
			}

			if (texture.is_valid())
			{
				AZO_DISCARD(device.destroy(texture));
			}
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return texture.is_valid() && upload.is_valid() && readback.is_valid() && done.is_valid();
		}
	};

	[[nodiscard]] bool fill_upload(rhi::device device, const rhi::buffer_handle upload, const azo::vector<std::uint8_t> & bytes, rhi::error & error)
	{
		const rhi::mapped_memory staging = device.map(upload, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
		if (staging.data == nullptr)
		{
			return false;
		}

		std::memcpy(staging.data, bytes.data(), bytes.size());
		if (!staging.coherent && !device.flush_mapped_range(upload, 0, bytes.size(), error))
		{
			return false;
		}

		return device.unmap(upload, error);
	}

	[[nodiscard]] bool build(mip_chain & chain, const std::uint32_t levels, rhi::error & error)
	{
		const azo::vector<std::uint8_t> source = pattern(level_bytes(0));

		chain.texture  = chain.device.create_texture(test::samples::mipped_texture_2d(BaseDim, levels), error);
		chain.upload   = chain.device.create_buffer(test::samples::upload_buffer(source.size()), error);
		chain.readback = chain.device.create_buffer(test::samples::readback_buffer(ReadbackBytes), error);
		chain.done	   = chain.device.create_timeline(test::samples::timeline(), error);

		return chain.is_valid() && fill_upload(chain.device, chain.upload, source, error);
	}

	[[nodiscard]] azo::array<rhi::texture_barrier, 1> whole_chain_to_copy_dst(const rhi::texture_handle texture, const std::uint32_t levels)
	{
		return {
			rhi::texture_barrier{
				.texture = texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = levels,
				},
			},
		};
	}

	[[nodiscard]] azo::array<rhi::texture_barrier, 1> level_zero_to_copy_src(const rhi::texture_handle texture)
	{
		return {
			rhi::texture_barrier{
				.texture = texture,
				.before	 = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.after = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = 1,
				},
			},
		};
	}

	[[nodiscard]] azo::array<rhi::buffer_texture_copy, 1> level_zero_region()
	{
		return {
			rhi::buffer_texture_copy{
				.subresource   = { .mip = 0 },
				.textureExtent = {
					.width	= level_dim(0),
					.height = level_dim(0),
				},
			},
		};
	}

	[[nodiscard]] azo::vector<rhi::buffer_texture_copy> levels_below_zero(const std::uint32_t levels)
	{
		azo::vector<rhi::buffer_texture_copy> regions;
		regions.reserve(levels - 1);
		for (std::uint32_t level = 1; level < levels; ++level)
		{
			regions.push_back(rhi::buffer_texture_copy{
				.bufferOffset  = level_offset(level),
				.subresource   = { .mip = level },
				.textureExtent = {
					.width	= level_dim(level),
					.height = level_dim(level),
				},
			});
		}

		return regions;
	}

	[[nodiscard]] azo::vector<std::uint8_t> read_back(rhi::device device, const rhi::buffer_handle readback, rhi::error & error)
	{
		const rhi::mapped_memory mapped = device.map(readback, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
		if (mapped.data == nullptr)
		{
			return {};
		}

		if (!mapped.coherent && !device.invalidate_mapped_range(readback, 0, ReadbackBytes, error))
		{
			return {};
		}

		azo::vector<std::uint8_t> observed(static_cast<std::size_t>(ReadbackBytes), 0);
		std::memcpy(observed.data(), mapped.data, observed.size());
		AZO_DISCARD(device.unmap(readback, error));

		return observed;
	}

	[[nodiscard]] testing::AssertionResult run_and_wait(test::recording & recording, rhi::device device, const rhi::timeline_handle done)
	{
		rhi::error error{};

		if (!recording.end())
		{
			return testing::AssertionFailure() << "the recording did not close: " << test::describe(recording.get_error());
		}

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics);
		azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = done,
				.value	  = 1,
			},
		};
		if (!queue.submit(
				{
					.commandLists = lists,
					.signals	  = signals,
					.debugName	  = "generateMips",
				},
				error))
		{
			return testing::AssertionFailure() << "the submit was refused: " << test::describe(error);
		}

		if (!queue.wait(done, 1, test::WaitTimeoutNanoseconds, error))
		{
			return testing::AssertionFailure() << "the mip generation never completed: " << test::describe(error);
		}

		return testing::AssertionSuccess();
	}

	TEST_P(generate_mips_test, FillsEveryLevelBelowZeroFromTheContentsOfLevelZero)
	{
		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array toCopyDst = whole_chain_to_copy_dst(chain.texture, Levels);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));

			const azo::array upload = level_zero_region();
			ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(chain.texture, chain.upload, upload, error), error));

			const azo::array toCopySrc = level_zero_to_copy_src(chain.texture);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));

			if (!recording.list().generate_mips(chain.texture, error))
			{
				if (error.code == rhi::error_code::eUnsupportedFeature)
				{
					GTEST_SKIP() << current_backend().displayName << " has no mip generation: " << test::describe(error);
				}

				FAIL() << "generateMips was refused: " << test::describe(error);
			}

			const azo::vector regions = levels_below_zero(Levels);
			ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(chain.readback, chain.texture, regions, error), error));

			ASSERT_TRUE(run_and_wait(recording, dev(), chain.done));
		}

		const azo::vector<std::uint8_t> observed = read_back(dev(), chain.readback, error);
		ASSERT_FALSE(observed.empty()) << "the readback buffer could not be mapped, so nothing was checked: " << test::describe(error);

		if (!is_null_backend())
		{
			for (std::uint32_t level = 1; level < Levels; ++level)
			{
				EXPECT_TRUE(matches_pattern(observed, level_offset(level), level_bytes(level))) << "level " << level << " does not carry level zero's contents";
			}
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mip generation reported errors to the native validation layer");
	}

	TEST_P(generate_mips_test, TakesTheSplitEntryStateTheContractAsksFor)
	{
		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array toCopyDst = whole_chain_to_copy_dst(chain.texture, 1);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));

			const azo::array upload = level_zero_region();
			ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(chain.texture, chain.upload, upload, error), error));

			const azo::array split
			{
				rhi::texture_barrier{
					.texture = chain.texture,
					.before	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.range = {
						.baseMip  = 0,
						.mipCount = 1,
					},
				},
				rhi::texture_barrier{
					.texture = chain.texture,
					.before	 = { .use = rhi::resource_use::eDiscard },
					.after	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.range = {
						.baseMip  = 1,
						.mipCount = Levels - 1,
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = split }, error), error))
				<< "the entry states command_list::generate_mips documents cannot be recorded";

			if (!recording.list().generate_mips(chain.texture, error))
			{
				if (error.code == rhi::error_code::eUnsupportedFeature)
				{
					GTEST_SKIP() << current_backend().displayName << " has no mip generation: " << test::describe(error);
				}

				FAIL() << "generateMips was refused: " << test::describe(error);
			}

			const azo::array toSampled
			{
				rhi::texture_barrier{
					.texture = chain.texture,
					.before	 = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eSampledRead,
						.stages = rhi::stage::eFragmentShading,
					},
					.range = {
						.baseMip  = 0,
						.mipCount = Levels,
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toSampled }, error), error))
				<< "the exit state command_list::generate_mips documents cannot be claimed afterwards";

			const azo::array backToCopySrc
			{
				rhi::texture_barrier{
					.texture = chain.texture,
					.before	 = {
						.use	= rhi::resource_use::eSampledRead,
						.stages = rhi::stage::eFragmentShading,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.range = {
						.baseMip  = 0,
						.mipCount = Levels,
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = backToCopySrc }, error), error));

			const azo::vector regions = levels_below_zero(Levels);
			ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(chain.readback, chain.texture, regions, error), error));

			ASSERT_TRUE(run_and_wait(recording, dev(), chain.done));
		}

		const azo::vector<std::uint8_t> observed = read_back(dev(), chain.readback, error);
		ASSERT_FALSE(observed.empty()) << "the readback buffer could not be mapped, so nothing was checked: " << test::describe(error);

		if (!is_null_backend())
		{
			for (std::uint32_t level = 1; level < Levels; ++level)
			{
				EXPECT_TRUE(matches_pattern(observed, level_offset(level), level_bytes(level))) << "level " << level << " does not carry level zero's contents";
			}
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mip generation reported errors to the native validation layer");
	}

	TEST_P(generate_mips_test, LeavesASingleLevelTextureAsACopySourceHoldingItsContents)
	{
		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, 1, error))
		{
			GTEST_SKIP() << "this backend did not give up a texture and the buffers to round trip through: " << test::describe(error);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array toCopyDst = whole_chain_to_copy_dst(chain.texture, 1);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));

			const azo::array upload = level_zero_region();
			ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(chain.texture, chain.upload, upload, error), error));

			const azo::array toCopySrc = level_zero_to_copy_src(chain.texture);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));

			EXPECT_TRUE(test::ok(recording.list().generate_mips(chain.texture, error), error)) << "a single-level texture was refused";

			const azo::array regions
			{
				rhi::buffer_texture_copy{
					.subresource   = { .mip = 0 },
					.textureExtent = {
						.width	= level_dim(0),
						.height = level_dim(0),
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(chain.readback, chain.texture, regions, error), error));

			ASSERT_TRUE(run_and_wait(recording, dev(), chain.done));
		}

		const azo::vector<std::uint8_t> observed = read_back(dev(), chain.readback, error);
		ASSERT_FALSE(observed.empty()) << "the readback buffer could not be mapped, so nothing was checked: " << test::describe(error);

		if (!is_null_backend())
		{
			EXPECT_TRUE(matches_pattern(observed, level_offset(0), level_bytes(0))) << "the single level did not survive the call that had nothing to do";
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mip generation reported errors to the native validation layer");
	}

	TEST_P(generate_mips_test, TakesASecondChainInTheSameRecording)
	{
		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array split
		{
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = 1,
				},
			},
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 1,
					.mipCount = Levels - 1,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = split }, error), error));

		if (!recording.list().generate_mips(chain.texture, error))
		{
			if (error.code == rhi::error_code::eUnsupportedFeature)
			{
				GTEST_SKIP() << current_backend().displayName << " has no mip generation: " << test::describe(error);
			}

			FAIL() << "the first generateMips was refused: " << test::describe(error);
		}

		const azo::array again
		{
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.after = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 1,
					.mipCount = Levels - 1,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = again }, error), error));

		EXPECT_TRUE(test::ok(recording.list().generate_mips(chain.texture, error), error))
			<< "the entry states are the ones the contract asks for, so the second chain has to be taken too";

		EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
	}

	TEST_P(generate_mips_test, TakesAChainDeclaredThroughTheWholeRangeSentinel)
	{
		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array whole
		{
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.mipCount	= rhi::AllMips,
					.layerCount = rhi::AllLayers,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = whole }, error), error));

		const azo::array below
		{
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.after = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 1,
					.mipCount = Levels - 1,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = below }, error), error));

		if (!recording.list().generate_mips(chain.texture, error))
		{
			if (error.code == rhi::error_code::eUnsupportedFeature)
			{
				GTEST_SKIP() << current_backend().displayName << " has no mip generation: " << test::describe(error);
			}

			FAIL() << "the entry states are the ones the contract asks for, reached through the sentinel: " << test::describe(error);
		}

		EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
	}

	TEST_P(generate_mips_test, IsRefusedWhenLevelZeroIsNotACopySource)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopyDst = whole_chain_to_copy_dst(chain.texture, Levels);
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));

		rhi::error entryError{};
		EXPECT_FALSE(recording.list().generate_mips(chain.texture, entryError)) << "the whole chain was left a copy destination and generateMips took it";
		EXPECT_TRUE(test::error_is_populated(entryError));
		EXPECT_NE(entryError.code, rhi::error_code::eUnsupportedFeature) << "refused for having no mip generation, so the entry state was never reached";

		EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
	}

	TEST_P(generate_mips_test, IsRefusedWhenALevelBelowZeroIsNotACopyDestination)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		mip_chain chain(dev());
		if (!build(chain, Levels, error))
		{
			GTEST_SKIP() << "this backend did not give up a mipped texture and the buffers to round trip through: " << test::describe(error);
		}

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array split
		{
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = 1,
				},
			},
			rhi::texture_barrier{
				.texture = chain.texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eSampledRead,
					.stages = rhi::stage::eFragmentShading,
				},
				.range = {
					.baseMip  = 1,
					.mipCount = Levels - 1,
				},
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = split }, error), error));

		rhi::error entryError{};
		EXPECT_FALSE(recording.list().generate_mips(chain.texture, entryError)) << "the levels below zero were left readable and generateMips took it";
		EXPECT_TRUE(test::error_is_populated(entryError));
		EXPECT_NE(entryError.code, rhi::error_code::eUnsupportedFeature) << "refused for having no mip generation, so the entry state was never reached";

		EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
	}

} // namespace

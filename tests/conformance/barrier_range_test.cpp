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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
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

	class barrier_range_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(barrier_range_test);

	constexpr std::uint32_t Levels = 4;

	constexpr rhi::resource_state Discard{ .use = rhi::resource_use::eDiscard };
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
	constexpr rhi::resource_state Sampled
	{
		.use	= rhi::resource_use::eSampledRead,
		.stages = rhi::stage::eFragmentShading,
	};

	[[nodiscard]] rhi::texture_barrier over(const rhi::texture_handle texture, const std::uint32_t baseMip, const std::uint32_t mipCount,
		const rhi::resource_state & before, const rhi::resource_state & after)
	{
		return rhi::texture_barrier{
			.texture = texture,
			.before	 = before,
			.after	 = after,
			.range	 = {
				.baseMip  = baseMip,
				.mipCount = mipCount,
			},
		};
	}

	class mipped_texture final
	{
	public:
		explicit mipped_texture(const rhi::device device) : m_device(device)
		{
			m_texture = m_device.create_texture(test::samples::mipped_texture_2d(test::samples::TextureDim, Levels), m_error);
		}

		mipped_texture(const mipped_texture &)			   = delete;
		mipped_texture & operator=(const mipped_texture &) = delete;
		mipped_texture(mipped_texture &&)				   = delete;
		mipped_texture & operator=(mipped_texture &&)	   = delete;

		~mipped_texture()
		{
			if (m_texture.is_valid())
			{
				AZO_DISCARD(m_device.destroy(m_texture));
			}
		}

		[[nodiscard]] rhi::texture_handle get() const AZO_NOEXCEPT
		{
			return m_texture;
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_texture.is_valid();
		}

		[[nodiscard]] rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

	private:
		rhi::device m_device;
		rhi::texture_handle m_texture{};
		rhi::error m_error{};
	};

	TEST_P(barrier_range_test, TakesTwoStatesOverOneTextureInOneBatch)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const mipped_texture texture(dev());
		ASSERT_TRUE(test::ok(texture.is_valid(), texture.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array split
		{
			over(texture.get(), 0, 1, Discard, CopySrc),
			over(texture.get(), 1, Levels - 1, Discard, CopyDst),
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = split }, error), error))
			<< "two ranges of one texture in one batch were refused, which is the state the tracker cannot express";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, StillRefusesARangeThatDisagreesWithWhatTheWholeTextureWasLeftIn)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const mipped_texture texture(dev());
		ASSERT_TRUE(test::ok(texture.is_valid(), texture.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array whole{ over(texture.get(), 0, Levels, Discard, CopyDst) };
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = whole }, error), error));

		const azo::array wrong{ over(texture.get(), 1, 1, CopySrc, Sampled) };

		rhi::error wrongError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .textures = wrong }, wrongError))
			<< "a range claiming a before-state the whole-texture barrier did not leave it in was accepted";
		EXPECT_TRUE(test::error_is_populated(wrongError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, TakesARangeOverlappingATrackedOneWhenTheOverlapAgrees)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const mipped_texture texture(dev());
		ASSERT_TRUE(test::ok(texture.is_valid(), texture.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array lower{ over(texture.get(), 0, 2, Discard, CopyDst) };
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = lower }, error), error));

		const azo::array overlapping{ over(texture.get(), 1, 2, CopyDst, CopySrc) };
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = overlapping }, error), error))
			<< "an overlapping range whose tracked half agrees was refused";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesARangeOverlappingATrackedOneWhenTheOverlapDisagrees)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const mipped_texture texture(dev());
		ASSERT_TRUE(test::ok(texture.is_valid(), texture.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array lower{ over(texture.get(), 0, 2, Discard, CopyDst) };
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = lower }, error), error));

		const azo::array overlapping{ over(texture.get(), 1, 2, CopySrc, Sampled) };

		rhi::error wrongError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .textures = overlapping }, wrongError))
			<< "an overlapping range whose tracked half disagrees was accepted, so the untracked half is deciding for both";
		EXPECT_TRUE(test::error_is_populated(wrongError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesATextureRangeNamingAMissingSubresourceAndSkipsAnEmptyOneInEveryTier)
	{
		for (const rhi::validation_mode mode : { rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper })
		{
			SCOPED_TRACE(testing::Message() << "validation mode " << static_cast<int>(mode));
			rhi::device_desc deviceDesc = test::default_device_desc();
			deviceDesc.validation		= mode;
			const test::device_harness harness{ current_backend(), deviceDesc };
			ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));

			const auto answered = [&](const bool accepted, const rhi::error & callError, const rhi::error_code backendCode)
			{
				return !accepted && callError.code == (mode == rhi::validation_mode::eDeveloper ? rhi::error_code::eValidationFailed : backendCode);
			};

			const mipped_texture texture(harness.get());
			ASSERT_TRUE(test::ok(texture.is_valid(), texture.get_error()));
			rhi::texture_barrier missingLayer = over(texture.get(), 0, 1, Discard, CopyDst);
			missingLayer.range.baseLayer	  = 1;
			rhi::texture_barrier noLayers	  = over(texture.get(), 0, 1, Discard, CopyDst);
			noLayers.range.layerCount		  = 0;
			rhi::texture_barrier layersPast	  = over(texture.get(), 0, 1, Discard, CopyDst);
			layersPast.range.baseLayer		  = 1;
			layersPast.range.layerCount		  = rhi::AllLayers;
			rhi::texture_barrier noAspect	  = over(texture.get(), 0, 1, Discard, CopyDst);
			noAspect.range.aspects			  = {};
			rhi::texture_barrier noAspectPast = over(texture.get(), Levels + 1, 1, Discard, CopyDst);
			noAspectPast.range.aspects		  = {};

			test::recording recording(harness.get());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			const auto take = [&](const rhi::texture_barrier & barrier, rhi::error & callError)
			{
				const azo::array one{ barrier };
				return recording.list().barriers(rhi::barrier_batch{ .textures = one }, callError);
			};

			for (const rhi::texture_barrier & missing :
				{ over(texture.get(), 0, Levels + 1, Discard, CopyDst), over(texture.get(), Levels, 1, Discard, CopyDst), missingLayer })
			{
				rhi::error callError{};
				const bool accepted = take(missing, callError);
				EXPECT_TRUE(answered(accepted, callError, rhi::error_code::eInvalidArgument))
					<< "a barrier over mips " << missing.range.baseMip << "+" << missing.range.mipCount << " layers " << missing.range.baseLayer
					<< " was answered " << accepted << ": " << test::describe(callError);
			}

			rhi::error handleError{};
			const bool namelessAccepted = take(over(rhi::texture_handle{}, 0, 1, Discard, CopyDst), handleError);
			EXPECT_TRUE(answered(namelessAccepted, handleError, rhi::error_code::eInvalidHandle))
				<< "a barrier naming no texture was answered " << namelessAccepted << ": " << test::describe(handleError);

			for (const rhi::texture_barrier & empty : { over(texture.get(), Levels, rhi::AllMips, Discard, CopyDst),
					 over(texture.get(), Levels + 1, rhi::AllMips, Discard, CopyDst),
					 over(texture.get(), 2, 0, Discard, CopyDst),
					 noLayers,
					 layersPast,
					 noAspect,
					 noAspectPast })
			{
				rhi::error callError{};
				EXPECT_TRUE(test::ok(take(empty, callError), callError))
					<< "an empty barrier over mips " << empty.range.baseMip << "+" << empty.range.mipCount << " was refused";
			}

			rhi::error callError{};
			const azo::array mixed{ over(texture.get(), 0, 1, Discard, CopyDst), over(texture.get(), 1, Levels, Discard, CopyDst) };
			const bool mixedAccepted = recording.list().barriers(rhi::barrier_batch{ .textures = mixed }, callError);
			EXPECT_TRUE(answered(mixedAccepted, callError, rhi::error_code::eInvalidArgument))
				<< "a batch with one range past the end was answered " << mixedAccepted << ": " << test::describe(callError);

			EXPECT_TRUE(test::ok(take(over(texture.get(), 0, Levels, Discard, CopyDst), callError), callError)) << "the whole chain was refused";
			EXPECT_TRUE(test::ok(take(over(texture.get(), Levels - 1, rhi::AllMips, CopyDst, CopySrc), callError), callError))
				<< "the last mip by sentinel was refused";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(harness.get(), "a barrier range raised a validation error");
		}
	}

	[[nodiscard]] rhi::buffer_barrier bytes(const rhi::buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size,
		const rhi::resource_state & before, const rhi::resource_state & after)
	{
		return rhi::buffer_barrier{
			.buffer = buffer,
			.before = before,
			.after	= after,
			.offset = offset,
			.size	= size,
		};
	}

	class tracked_buffer final
	{
	public:
		explicit tracked_buffer(const rhi::device device) : m_device(device)
		{
			m_buffer = m_device.create_buffer(test::samples::storage_buffer(), m_error);
		}

		tracked_buffer(const tracked_buffer &)			   = delete;
		tracked_buffer & operator=(const tracked_buffer &) = delete;
		tracked_buffer(tracked_buffer &&)				   = delete;
		tracked_buffer & operator=(tracked_buffer &&)	   = delete;

		~tracked_buffer()
		{
			if (m_buffer.is_valid())
			{
				AZO_DISCARD(m_device.destroy(m_buffer));
			}
		}

		[[nodiscard]] rhi::buffer_handle get() const AZO_NOEXCEPT
		{
			return m_buffer;
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_buffer.is_valid();
		}

		[[nodiscard]] rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

	private:
		rhi::device m_device;
		rhi::buffer_handle m_buffer{};
		rhi::error m_error{};
	};

	TEST_P(barrier_range_test, TakesTwoDisjointByteRangesOfOneBufferInOneBatch)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array split
		{
			bytes(buffer.get(), 0, test::samples::BufferSize / 2, Discard, CopySrc),
			bytes(buffer.get(), test::samples::BufferSize / 2, test::samples::BufferSize / 2, Discard, CopyDst),
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = split }, error), error))
			<< "two disjoint byte ranges of one buffer in one batch were refused";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesAByteRangeThatDisagreesWithWhatTheWholeBufferWasLeftIn)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array whole{ bytes(buffer.get(), 0, test::samples::BufferSize, Discard, CopyDst) };
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = whole }, error), error));

		const azo::array wrong{ bytes(buffer.get(), 0, test::samples::BufferSize / 2, CopySrc, Sampled) };

		rhi::error wrongError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = wrong }, wrongError))
			<< "a byte range claiming a before-state the whole-buffer barrier did not leave it in was accepted";
		EXPECT_TRUE(test::error_is_populated(wrongError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesAByteRangeOverlappingATrackedOneWhenTheOverlapDisagrees)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array lower{ bytes(buffer.get(), 0, 128, Discard, CopyDst) };
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = lower }, error), error));

		const azo::array overlapping{ bytes(buffer.get(), 64, 128, CopySrc, Sampled) };

		rhi::error wrongError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = overlapping }, wrongError))
			<< "an overlapping byte range whose tracked half disagrees was accepted, so the untracked half is deciding for both";
		EXPECT_TRUE(test::error_is_populated(wrongError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesAByteRangeStartingPastTheEndOfTheBuffer)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array outside{ bytes(buffer.get(), test::samples::BufferSize, 16, Discard, CopyDst) };

		rhi::error outsideError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = outside }, outsideError))
			<< "a byte range beginning past the end of the buffer was taken";
		EXPECT_TRUE(test::error_is_populated(outsideError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesAByteRangeExtendingPastTheEndOfTheBuffer)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array overrunning{ bytes(buffer.get(), test::samples::BufferSize - 16, 32, Discard, CopyDst) };

		rhi::error overrunError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = overrunning }, overrunError))
			<< "a byte range running off the end of the buffer was taken";
		EXPECT_TRUE(test::error_is_populated(overrunError));

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, TakesAByteRangeEndingExactlyAtTheEndOfTheBuffer)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array flush{ bytes(buffer.get(), test::samples::BufferSize / 2, test::samples::BufferSize / 2, Discard, CopyDst) };
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = flush }, error), error))
			<< "a byte range ending exactly at the end of the buffer was refused";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, TakesTheWholeBufferSentinelAtAnOffset)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array remainder
		{
			rhi::buffer_barrier{
				.buffer = buffer.get(),
				.before = Discard,
				.after	= CopyDst,
				.offset = test::samples::BufferSize / 2,
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = remainder }, error), error))
			<< "the whole-buffer sentinel was refused at an offset inside the buffer";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, TakesABufferBarrierNamingNoBytesAsNoWorkAndWarns)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const tracked_buffer buffer(dev());
		ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const std::uint64_t warningsBefore = dev().get_validation_message_counts().warnings;
		const azo::array empty{ bytes(buffer.get(), 0, 0, Discard, CopyDst) };

		rhi::error emptyError{};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = empty }, emptyError), emptyError))
			<< "a buffer barrier over no bytes was refused";
		EXPECT_EQ(dev().get_validation_message_counts().warnings, warningsBefore + 1) << "a barrier doing no work drew no warning";

		const azo::array whole{ bytes(buffer.get(), 0, test::samples::BufferSize, Discard, CopyDst) };
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = whole }, emptyError), emptyError))
			<< "the empty barrier moved the state it was tracked in";

		AZO_DISCARD(recording.end());
	}

	TEST_P(barrier_range_test, RefusesAByteRangePastTheEndAndSkipsAnEmptyOneInEveryTier)
	{
		for (const rhi::validation_mode mode : { rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper })
		{
			SCOPED_TRACE(testing::Message() << "validation mode " << static_cast<int>(mode));
			rhi::device_desc deviceDesc = test::default_device_desc();
			deviceDesc.validation		= mode;
			const test::device_harness harness{ current_backend(), deviceDesc };
			ASSERT_TRUE(test::ok(harness.is_valid(), harness.get_error()));

			const tracked_buffer buffer(harness.get());
			ASSERT_TRUE(test::ok(buffer.is_valid(), buffer.get_error()));
			test::recording recording(harness.get());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			const auto take = [&](const std::uint64_t offset, const std::uint64_t size, rhi::error & callError)
			{
				const azo::array one{ bytes(buffer.get(), offset, size, Discard, CopyDst) };
				return recording.list().barriers(rhi::barrier_batch{ .buffers = one }, callError);
			};

			struct byte_range final
			{
				std::uint64_t offset = 0;
				std::uint64_t size	 = 0;
			};
			constexpr std::uint64_t Size = test::samples::BufferSize;
			for (const byte_range & past : { byte_range{ Size, 16 }, byte_range{ Size - 16, 32 }, byte_range{ Size + 4, 4 } })
			{
				rhi::error callError{};
				const bool accepted = take(past.offset, past.size, callError);
				EXPECT_FALSE(accepted) << "a barrier over bytes " << past.offset << "+" << past.size << " was taken";
				EXPECT_EQ(callError.code, mode == rhi::validation_mode::eDeveloper ? rhi::error_code::eValidationFailed : rhi::error_code::eInvalidArgument)
					<< test::describe(callError);
			}

			for (const byte_range & empty :
				{ byte_range{ 0, 0 }, byte_range{ Size, 0 }, byte_range{ Size * 2, 0 }, byte_range{ Size, rhi::WholeSize }, byte_range{ Size + 8, rhi::WholeSize } })
			{
				rhi::error callError{};
				EXPECT_TRUE(test::ok(take(empty.offset, empty.size, callError), callError))
					<< "an empty barrier over bytes " << empty.offset << "+" << empty.size << " was refused";
			}

			rhi::error callError{};
			EXPECT_TRUE(test::ok(take(Size / 2, rhi::WholeSize, callError), callError)) << "the second half by sentinel was refused";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(harness.get(), "a buffer barrier range raised a validation error");
		}
	}

} // namespace

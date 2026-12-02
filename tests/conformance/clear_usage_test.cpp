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

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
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

	class clear_usage_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(clear_usage_test);

	TEST_P(clear_usage_test, RefusesAClearOfABufferThatDeclaredNoStorageUsage)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(readback.is_valid(), error));
		const rhi::buffer_handle storage = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(storage.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error clearError{};
			EXPECT_FALSE(recording.list().clear_buffer(readback, 0, test::samples::BufferSize, 0u, clearError))
				<< "a buffer created without buffer_usage::eStorage was cleared";
			EXPECT_TRUE(test::error_is_populated(clearError));

			EXPECT_TRUE(test::ok(recording.list().clear_buffer(storage, 0, test::samples::BufferSize, 0u, error), error));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(storage, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
	}

	TEST_P(clear_usage_test, RefusesAClearOfATextureThatDeclaredNoColorAttachmentUsage)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle sampled = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(sampled.is_valid(), error));

		rhi::texture_desc targetDesc = test::samples::color_target_2d();
		targetDesc.usage |= rhi::texture_usage::eCopyDst;
		const rhi::texture_handle target = dev().create_texture(targetDesc, error);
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

			rhi::error clearError{};
			EXPECT_FALSE(recording.list().clear_texture(sampled, color, ranges, clearError))
				<< "a texture created without texture_usage::eColorAttachment was cleared";
			EXPECT_TRUE(test::error_is_populated(clearError));

			EXPECT_TRUE(test::ok(recording.list().clear_texture(target, color, ranges, error), error));

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampled, {}, &error), error));
	}

} // namespace

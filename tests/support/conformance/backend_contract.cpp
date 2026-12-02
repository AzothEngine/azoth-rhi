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

#include "conformance/backend_contract.hpp"

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/overload_contract.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <string_view>

namespace azo::rhi::test::oracle
{

	void check_device_identity(rhi::device device, const backend_identity & expected)
	{
		EXPECT_EQ(device.get_graphics_api_id(), expected.id);
		EXPECT_EQ(device.get_graphics_api_name(), std::string_view{ expected.displayName });

		EXPECT_EQ(device.get_caps().apiId, expected.id);
		EXPECT_EQ(device.get_adapter_info().apiId, expected.id);
		EXPECT_NE(device.get_adapter_info().name, nullptr) << "the adapter record has no name";
	}

	void check_queue_availability(rhi::device device)
	{
		const std::uint32_t graphicsCount = device.get_queue_count(queue_type::eGraphics);
		ASSERT_GE(graphicsCount, 1u) << "a device created with the default queue set has no graphics queue";

		rhi::error error{};
		const rhi::queue queue = device.get_queue(queue_type::eGraphics, 0, error);
		EXPECT_TRUE(ok(queue.is_valid(), error));
		EXPECT_EQ(queue.get_type(), queue_type::eGraphics);

		for (std::uint32_t index = 0; index < graphicsCount; ++index)
		{
			rhi::error indexError{};
			const rhi::queue indexed = device.get_queue(queue_type::eGraphics, index, indexError);
			EXPECT_TRUE(ok(indexed.is_valid(), indexError)) << "queue index " << index << " of " << graphicsCount << " did not resolve";
		}
	}

	void check_resource_lifecycle(rhi::device device)
	{
		rhi::error error{};

		const buffer_handle first = device.create_buffer(samples::storage_buffer(), error);
		ASSERT_TRUE(ok(first.is_valid(), error));

		const buffer_handle second = device.create_buffer(samples::storage_buffer(), error);
		ASSERT_TRUE(ok(second.is_valid(), error));

		EXPECT_NE(first, second) << "two live buffers were handed the same handle";

		const texture_handle texture = device.create_texture(samples::sampled_texture_2d(), error);
		ASSERT_TRUE(ok(texture.is_valid(), error));

		EXPECT_TRUE(ok(device.destroy(texture, {}, &error), error));
		EXPECT_TRUE(ok(device.destroy(second, {}, &error), error));
		EXPECT_TRUE(ok(device.destroy(first, {}, &error), error));
	}

	void check_failures_carry_diagnostics(rhi::device device)
	{
		rhi::error error{};
		const rhi::queue queue = device.get_queue(queue_type::eGraphics, device.get_queue_count(queue_type::eGraphics), error);
		ASSERT_FALSE(queue.is_valid());
		EXPECT_TRUE(error_is_populated(error));

		const rhi::queue good = device.get_queue(queue_type::eGraphics, 0, error);
		ASSERT_TRUE(good.is_valid());
		EXPECT_EQ(error.code, error_code::eOk) << "a successful call left the previous failure's error behind";
	}

	void check_command_list_lifecycle(rhi::device device)
	{
		test::recording recording(device);
		ASSERT_TRUE(ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(recording.end()) << describe(recording.get_error());

		rhi::error error{};
		command_list second = recording.pool().allocate("azoth.rhi.test.secondList", error);
		ASSERT_TRUE(ok(second.is_valid(), error));
		EXPECT_TRUE(ok(second.begin(error), error));
		EXPECT_TRUE(ok(second.end(error), error));
	}

	void check_garbage_collection(rhi::device device)
	{
		rhi::error error{};
		azo::vector<buffer_handle> buffers;
		buffers.reserve(8);
		for (int index = 0; index < 8; ++index)
		{
			const buffer_handle buffer = device.create_buffer(samples::storage_buffer(), error);
			ASSERT_TRUE(ok(buffer.is_valid(), error));
			buffers.push_back(buffer);
		}

		for (const buffer_handle buffer : buffers)
		{
			ASSERT_TRUE(ok(device.destroy(buffer, {}, &error), error));
		}

		EXPECT_TRUE(ok(device.collect_garbage(error), error));
	}

	void check_whole_contract(rhi::device device, const backend_identity & expected)
	{
		check_device_identity(device, expected);
		check_queue_availability(device);
		check_resource_lifecycle(device);
		check_overloads_agree(device);
		check_failures_carry_diagnostics(device);
		check_command_list_lifecycle(device);
		check_garbage_collection(device);
	}

} // namespace azo::rhi::test::oracle

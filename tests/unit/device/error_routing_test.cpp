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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>

namespace rhi = azo::rhi;

namespace
{

	rhi::buffer_handle g_Handle{};
	rhi::memory_info g_MemoryInfo{};
	rhi::mapped_memory g_Mapped{};
	rhi::error g_Reported{};

	void answer(const rhi::error & reported) AZO_NOEXCEPT
	{
		if (reported.code != rhi::error_code::eOk)
		{
			g_Reported = reported;
		}
	}

	rhi::buffer_handle create_buffer(void * /*impl*/, const rhi::buffer_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = g_Reported;
		}

		return g_Handle;
	}

	bool get_buffer_memory_info(void * /*impl*/, const rhi::buffer_desc & /*desc*/, rhi::memory_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = g_Reported;
		}

		*out = g_MemoryInfo;

		return g_MemoryInfo.size != 0;
	}

	rhi::mapped_memory map(void * /*impl*/, rhi::buffer_handle /*buffer*/, const rhi::map_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = g_Reported;
		}

		return g_Mapped;
	}

	rhi::device_caps g_Caps{};

	const rhi::device_caps & get_caps(void * /*impl*/) AZO_NOEXCEPT
	{
		return g_Caps;
	}

	rhi::core_device_api g_Core{};
	rhi::placed_memory_api g_Placed{};

	const rhi::core_device_api & core_block() AZO_NOEXCEPT
	{
		return g_Core;
	}

	const rhi::placed_memory_api & placed_block() AZO_NOEXCEPT
	{
		return g_Placed;
	}

	struct fake_device final
	{
		const rhi::backend_object * object = nullptr;
	};

	class error_routing_test : public testing::Test
	{
	protected:
		void SetUp() override
		{
			g_Handle	 = {};
			g_MemoryInfo = {};
			g_Mapped	 = {};
			g_Reported	 = {};

			g_Core				= rhi::core_device_api{};
			g_Core.createBuffer = &create_buffer;
			g_Core.map			= &map;

			g_Core.getCaps	= &get_caps;
			g_Core.getQueue = [](void *, rhi::queue_type, std::uint32_t, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(nullptr);
			};
			g_Core.createCommandPool = [](void *, const rhi::command_pool_desc &, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(nullptr);
			};

			g_Placed					 = rhi::placed_memory_api{};
			g_Placed.getBufferMemoryInfo = &get_buffer_memory_info;

			m_device.object =
				rhi::publishing_object<rhi::published<rhi::core_device_api, &core_block>, rhi::published<rhi::placed_memory_api, &placed_block>>();
			m_blocks = std::make_unique<rhi::backend_block_set>(&m_device, rhi::device_desc{});
		}

		[[nodiscard]] rhi::device dev()
		{
			return rhi::detail_rhi::facade_builder::make_device(&m_device, m_blocks.get());
		}

		fake_device m_device{};
		std::unique_ptr<rhi::backend_block_set> m_blocks;
	};

	constexpr rhi::buffer_handle Plausible
	{
		.index		= 7,
		.generation = 1,
	};

	TEST_F(error_routing_test, AHandleHandedBackBesideAFailureIsRefusedByAllThreeForms)
	{
		g_Handle = Plausible;
		answer(rhi::error{
			.code	 = rhi::error_code::eOutOfDeviceMemory,
			.message = "out of memory, here is a handle anyway",
		});

		EXPECT_FALSE(dev().create_buffer(rhi::buffer_desc{}).is_valid()) << "the plain form handed back a handle the backend also failed on";

		rhi::error error{};
		EXPECT_FALSE(dev().create_buffer(rhi::buffer_desc{}, error).is_valid());
		EXPECT_EQ(error.code, rhi::error_code::eOutOfDeviceMemory);

		const rhi::result<rhi::buffer_handle> asResult = dev().create_buffer_with_result(rhi::buffer_desc{});
		EXPECT_FALSE(asResult.has_value());
		EXPECT_EQ(asResult.get_error().code, rhi::error_code::eOutOfDeviceMemory);
	}

	TEST_F(error_routing_test, AFailureWithNoCodeStillReadsAsAFailure)
	{
		g_Handle = {};

		rhi::error error{};
		EXPECT_FALSE(dev().create_buffer(rhi::buffer_desc{}, error).is_valid());
		EXPECT_NE(error.code, rhi::error_code::eOk);
		EXPECT_NE(error.message, nullptr);

		const rhi::result<rhi::buffer_handle> asResult = dev().create_buffer_with_result(rhi::buffer_desc{});
		EXPECT_FALSE(asResult.has_value());
		EXPECT_EQ(asResult.get_error().code, error.code);
	}

	TEST_F(error_routing_test, ACleanSuccessIsStillASuccessInAllThreeForms)
	{
		g_Handle = Plausible;

		EXPECT_TRUE(dev().create_buffer(rhi::buffer_desc{}).is_valid());

		rhi::error error{};
		EXPECT_TRUE(dev().create_buffer(rhi::buffer_desc{}, error).is_valid());
		EXPECT_EQ(error.code, rhi::error_code::eOk);

		const rhi::result<rhi::buffer_handle> asResult = dev().create_buffer_with_result(rhi::buffer_desc{});
		ASSERT_TRUE(asResult.has_value());
		EXPECT_EQ(asResult.value(), Plausible);
	}

	TEST_F(error_routing_test, AnAnsweredQueryBesideAFailureIsRefusedAndClearsItsOutput)
	{
		g_MemoryInfo = rhi::memory_info{
			.size	   = 256,
			.alignment = 256,
		};

		answer(rhi::error{
			.code	 = rhi::error_code::eNativeApiError,
			.message = "the driver refused, here is a footprint anyway",
		});

		rhi::memory_info info{ .size = 1 };
		rhi::error error{};
		EXPECT_FALSE(dev().get_buffer_memory_info(rhi::buffer_desc{}, info, error));
		EXPECT_EQ(info.size, 0u) << "a refused query left a plausible footprint behind";
		EXPECT_EQ(error.code, rhi::error_code::eNativeApiError);

		const rhi::result<rhi::memory_info> asResult = dev().get_buffer_memory_info_with_result(rhi::buffer_desc{});
		EXPECT_FALSE(asResult.has_value());
		EXPECT_EQ(asResult.get_error().code, rhi::error_code::eNativeApiError);
	}

	TEST_F(error_routing_test, AMappingHandedBackBesideAFailureIsRefused)
	{
		int storage	  = 0;
		g_Mapped.data = &storage;
		g_Mapped.size = sizeof(storage);
		answer(rhi::error{
			.code	 = rhi::error_code::eInvalidState,
			.message = "not mappable, here is a pointer anyway",
		});

		EXPECT_EQ(dev().map(rhi::buffer_handle{}, rhi::map_desc{}).data, nullptr);

		const rhi::result<rhi::mapped_memory> asResult = dev().map_with_result(rhi::buffer_handle{}, rhi::map_desc{});
		EXPECT_FALSE(asResult.has_value());
		EXPECT_EQ(asResult.get_error().code, rhi::error_code::eInvalidState);
	}

} // namespace

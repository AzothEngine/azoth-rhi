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
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint> // NOLINT
#include <iterator>
#include <new>
#include <span>
#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	[[nodiscard]] rhi::backend_create_info stub_backend(const char * displayName)
	{
		rhi::backend_create_info info{};
		info.info.displayName		   = displayName;
		info.info.canonicalName		   = "azoth.rhi.stub";
		info.info.supportsSurfaces	   = false;
		info.info.supportsDebugMarkers = true;
		info.createInstance			   = nullptr;

		return info;
	}

	TEST(GraphicsApiRegistry, StartsEmpty)
	{
		const rhi::graphics_api_registry registry;

		EXPECT_TRUE(registry.enumerate_backends().empty());
		EXPECT_FALSE(registry.is_registered(rhi::vulkan_api::Id));
		EXPECT_FALSE(registry.is_registered(rhi::null_api::Id));
	}

	TEST(GraphicsApiRegistry, RegistersABackendUnderTheTagsId)
	{
		rhi::graphics_api_registry registry;

		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(stub_backend("stub"))));

		EXPECT_TRUE(registry.is_registered(rhi::vulkan_api::Id));
		EXPECT_FALSE(registry.is_registered(rhi::d3d12_api::Id));
		EXPECT_EQ(registry.enumerate_backends().size(), 1u);
	}

	TEST(GraphicsApiRegistry, StampsTheIdFromTheTagRatherThanFromTheCreateInfo)
	{
		rhi::graphics_api_registry registry;

		rhi::backend_create_info info = stub_backend("stub");
		info.info.id				  = rhi::d3d12_api::Id;

		ASSERT_TRUE(test::ok(registry.Register<rhi::metal_api>(info)));

		EXPECT_TRUE(registry.is_registered(rhi::metal_api::Id));
		EXPECT_FALSE(registry.is_registered(rhi::d3d12_api::Id)) << "the create-info id overrode the tag";
		EXPECT_EQ(registry.enumerate_backends().front().id, rhi::metal_api::Id);
	}

	TEST(GraphicsApiRegistry, RefusesToRegisterTheSameApiTwice)
	{
		rhi::graphics_api_registry registry;

		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(stub_backend("first"))));

		const rhi::result<void> second = registry.Register<rhi::vulkan_api>(stub_backend("second"));
		EXPECT_TRUE(test::failed(second, rhi::error_code::eInvalidState));
		EXPECT_TRUE(test::error_is_populated(second.get_error()));

		ASSERT_EQ(registry.enumerate_backends().size(), 1u);
		EXPECT_EQ(registry.enumerate_backends().front().displayName, "first") << "the rejected registration still replaced the first";
	}

	TEST(GraphicsApiRegistry, HoldsSeveralBackendsAtOnceInRegistrationOrder)
	{
		rhi::graphics_api_registry registry;

		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(stub_backend("vulkan"))));
		ASSERT_TRUE(test::ok(registry.Register<rhi::metal_api>(stub_backend("metal"))));
		ASSERT_TRUE(test::ok(registry.Register<rhi::null_api>(stub_backend("null"))));

		const std::span<const rhi::backend_info> backends = registry.enumerate_backends();
		ASSERT_EQ(backends.size(), 3u);
		const azo::array expected{ rhi::vulkan_api::Id, rhi::metal_api::Id, rhi::null_api::Id };
		const auto disagreement = std::ranges::mismatch(backends, expected, {}, &rhi::backend_info::id);
		EXPECT_EQ(disagreement.in1, backends.end()) << "the order differs at " << std::ranges::distance(backends.begin(), disagreement.in1);

		EXPECT_TRUE(registry.is_registered(rhi::vulkan_api::Id));
		EXPECT_TRUE(registry.is_registered(rhi::metal_api::Id));
		EXPECT_TRUE(registry.is_registered(rhi::null_api::Id));
		EXPECT_FALSE(registry.is_registered(rhi::d3d12_api::Id));
	}

	TEST(GraphicsApiRegistry, KeepsTheStaticInformationABackendDeclared)
	{
		rhi::graphics_api_registry registry;

		rhi::backend_create_info info = stub_backend("stub");
		info.info.apiVersionMajor	  = 1;
		info.info.apiVersionMinor	  = 4;
		info.info.supportsSurfaces	  = true;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(info)));

		const rhi::backend_info & stored = registry.enumerate_backends().front();
		EXPECT_EQ(stored.apiVersionMajor, 1u);
		EXPECT_EQ(stored.apiVersionMinor, 4u);
		EXPECT_TRUE(stored.supportsSurfaces);
		EXPECT_TRUE(stored.supportsDebugMarkers);
		EXPECT_FALSE(stored.supportsExternalNativeAccess);
	}

	TEST(CreateInstance, ReportsAnUnsupportedApiWhenNothingPreferredIsRegistered)
	{
		rhi::graphics_api_registry registry;
		constexpr azo::array preferred{ rhi::vulkan_api::Id };

		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});
		EXPECT_TRUE(test::failed(instance, rhi::error_code::eUnsupportedApi));
		EXPECT_TRUE(test::error_is_populated(instance.get_error()));
	}

	TEST(CreateInstance, ReportsAnUnsupportedApiForAnEmptyPreferenceList)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(stub_backend("stub"))));

		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, std::span<const rhi::graphics_api_id>{}, rhi::instance_desc{});
		EXPECT_TRUE(test::failed(instance, rhi::error_code::eUnsupportedApi));
	}

	TEST(CreateInstance, SkipsARegisteredBackendThatOffersNoEntryPoint)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(stub_backend("no entry point"))));

		constexpr azo::array preferred{ rhi::vulkan_api::Id, rhi::metal_api::Id };
		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});

		EXPECT_TRUE(test::failed(instance, rhi::error_code::eUnsupportedApi));
	}

	TEST(CreateInstance, ReleasesTheBackendInstanceRatherThanLeavingItForProcessExit)
	{
		std::uint32_t created = 0;
		for (const test::backend & backend : test::selected_backends())
		{
			rhi::graphics_api_registry registry;
			ASSERT_TRUE(test::ok(backend.RegisterInto(registry)));

			const azo::array preferred{ backend.id };
			rhi::instance_desc desc{};
			desc.validation = test::ValidationMode;

			const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, desc);
			if (!instance)
			{
				continue;
			}

			++created;
			EXPECT_TRUE(instance.value().is_valid());

			rhi::error error{};
			std::uint32_t adapters = 0;
			EXPECT_TRUE(test::ok(instance.value().get().enumerate_adapters({}, adapters, error), error));
		}

		if (created == 0)
		{
			GTEST_SKIP() << "no selected backend could create an instance here";
		}
	}

	TEST(CreateDevice, ReportsAnUnsupportedApiRatherThanCrashingOnAnEmptyRegistry)
	{
		rhi::graphics_api_registry registry;
		constexpr azo::array preferred{ rhi::null_api::Id };

		rhi::device_desc desc{};
		desc.requireSwapchain = false;

		const rhi::result<rhi::unique_device> device = rhi::create_device(registry, preferred, desc);
		EXPECT_TRUE(test::failed(device, rhi::error_code::eUnsupportedApi));
	}

	TEST(AvailableBackends, EveryOneRegistersUnderItsOwnId)
	{
		for (const test::backend & backend : test::available_backends())
		{
			rhi::graphics_api_registry registry;
			ASSERT_NE(backend.RegisterInto, nullptr) << backend.shortName << " is listed as available with no entry point";
			ASSERT_TRUE(test::ok(backend.RegisterInto(registry))) << backend.shortName << " failed to register";

			EXPECT_TRUE(registry.is_registered(backend.id)) << backend.shortName << " registered under a different id";
			ASSERT_EQ(registry.enumerate_backends().size(), 1u);
			EXPECT_EQ(registry.enumerate_backends().front().canonicalName, backend.canonicalName);
		}
	}

	TEST(AvailableBackends, CoexistInOneRegistry)
	{
		rhi::graphics_api_registry registry;

		for (const test::backend & backend : test::available_backends())
		{
			EXPECT_TRUE(test::ok(backend.RegisterInto(registry))) << backend.shortName << " could not join a registry holding the others";
		}

		EXPECT_EQ(registry.enumerate_backends().size(), test::available_backends().size());
	}

	namespace holed
	{

		struct stub_instance final
		{
			const rhi::backend_object * object = nullptr;
		};

		inline rhi::instance_api g_Table{};
		inline stub_instance g_Instance{};

		[[nodiscard]] const void * query_interface(void * /*object*/, const rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			if (id != rhi::interface_traits<rhi::instance_api>::Id || minVersion > rhi::interface_traits<rhi::instance_api>::Version)
			{
				return nullptr;
			}

			return &g_Table;
		}

		constexpr rhi::backend_object Published{ .queryInterface = &query_interface };
		inline std::uint32_t g_DestroyCalls = 0;

		void destroy_instance(void * /*impl*/) AZO_NOEXCEPT
		{
			++g_DestroyCalls;
		}

		void reset_table() AZO_NOEXCEPT
		{
			g_DestroyCalls = 0;
			g_Table		   = rhi::instance_api{};

			g_Table.getGraphicsApiId = [](void *) AZO_NOEXCEPT
			{
				return rhi::vulkan_api::Id;
			};
			g_Table.enumerateAdapters = [](void *, std::span<rhi::adapter_info>, std::uint32_t *, rhi::error *) AZO_NOEXCEPT
			{
				return false;
			};
			g_Table.createDevice = [](void *, const rhi::device_desc &, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(nullptr);
			};
			g_Table.destroyInstance = &destroy_instance;

			g_Instance.object = &Published;
		}

		[[nodiscard]] rhi::backend_create_info backend()
		{
			rhi::backend_create_info info{};
			info.info.displayName	= "holed external backend";
			info.info.canonicalName = "azoth.rhi.holed";
			info.createInstance		= [](const void *, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(&g_Instance);
			};

			return info;
		}

	} // namespace holed

	TEST(CreateInstance, RejectsABackendThatLeftADispatchEntryUnsetRatherThanCallingThroughIt)
	{
		holed::reset_table();
		holed::g_Table.createDevice = nullptr;

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id };
		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});

		ASSERT_TRUE(test::failed(instance, rhi::error_code::eValidationFailed));
		ASSERT_NE(instance.get_error().message, nullptr);
		EXPECT_EQ(std::string_view{ instance.get_error().message }, "instance_api::createDevice is null") << "the diagnostic did not name the gap";
	}

	TEST(CreateInstance, HandsBackAnInstanceItRejectsRatherThanStrandingIt)
	{
		holed::reset_table();
		holed::g_Table.enumerateAdapters = nullptr;

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id };
		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});

		EXPECT_TRUE(test::failed(instance, rhi::error_code::eValidationFailed));
		EXPECT_EQ(holed::g_DestroyCalls, 1u) << "the rejected instance was left for process exit";
	}

	TEST(CreateInstance, AbandonsARejectedInstanceWhenTheEntryThatWouldReleaseItIsTheMissingOne)
	{
		holed::reset_table();
		holed::g_Table.destroyInstance = nullptr;

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id };
		const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});

		EXPECT_TRUE(test::failed(instance, rhi::error_code::eValidationFailed));
		EXPECT_EQ(holed::g_DestroyCalls, 0u);
	}

	TEST(CreateDevice, MovesOnToTheNextBackendWhenOneComesUpWithNoDeviceToGive)
	{
		const test::backend * null = test::find_backend(rhi::null_api::Id);
		if (null == nullptr)
		{
			GTEST_SKIP() << "this build has no Null backend to fall through to";
		}

		holed::reset_table();

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));
		ASSERT_TRUE(test::ok(null->RegisterInto(registry)));

		constexpr azo::array preferred{ rhi::vulkan_api::Id, rhi::null_api::Id };

		rhi::device_desc desc{};
		desc.requireSwapchain = false;

		const rhi::result<rhi::unique_device> device = rhi::create_device(registry, preferred, desc);

		ASSERT_TRUE(test::ok(device)) << "the backend in front refused and the one behind it was never asked";
		EXPECT_EQ(device.value().get().get_graphics_api_id(), rhi::null_api::Id);
		EXPECT_EQ(holed::g_DestroyCalls, 1u) << "the refusing backend's instance was left behind when the order moved on";
	}

	TEST(CreateDevice, ReportsTheRefusalOfTheBackendNearestWhatWasAskedFor)
	{
		holed::reset_table();

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id, rhi::null_api::Id };

		rhi::device_desc desc{};
		desc.requireSwapchain = false;

		const rhi::result<rhi::unique_device> device = rhi::create_device(registry, preferred, desc);

		ASSERT_FALSE(device.has_value());
		EXPECT_NE(device.get_error().code, rhi::error_code::eUnsupportedApi)
			<< "a backend was tried and refused, so the report is its reason and not an absence";
	}

	TEST(CreateDevice, RejectsAHoledInstanceTableBeforeReachingCreateDeviceThroughIt)
	{
		holed::reset_table();
		holed::g_Table.createDevice = nullptr;

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id };
		const rhi::result<rhi::unique_device> device = rhi::create_device(registry, preferred, rhi::device_desc{});

		EXPECT_TRUE(test::failed(device, rhi::error_code::eValidationFailed));
		EXPECT_EQ(holed::g_DestroyCalls, 1u);
	}

	TEST(CreateInstance, AcceptsAnExternalBackendWhoseTableIsWhole)
	{
		holed::reset_table();

		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(registry.Register<rhi::vulkan_api>(holed::backend())));

		constexpr azo::array preferred{ rhi::vulkan_api::Id };
		{
			const rhi::result<rhi::unique_instance> instance = rhi::create_instance(registry, preferred, rhi::instance_desc{});
			ASSERT_TRUE(test::ok(instance));
			EXPECT_TRUE(instance.value().is_valid());
		}

		EXPECT_EQ(holed::g_DestroyCalls, 1u) << "the owner released it on the way out";
	}

} // namespace

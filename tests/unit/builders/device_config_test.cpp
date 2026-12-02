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
#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/native/device_config.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{
	namespace builder_config_test
	{
		struct api final : rhi::graphics_api_tag_root
		{
			static constexpr std::string_view CanonicalName = "test.rhi.builder-config";
			static constexpr std::string_view DisplayName	= "Builder config fixture";
			static constexpr rhi::graphics_api_id Id		= rhi::make_graphics_api_id(CanonicalName);
		};

		struct other_api final : rhi::graphics_api_tag_root
		{
			static constexpr std::string_view CanonicalName = "test.rhi.other-builder-config";
			static constexpr std::string_view DisplayName	= "Other builder config fixture";
			static constexpr rhi::graphics_api_id Id		= rhi::make_graphics_api_id(CanonicalName);
		};

		struct device_config final
		{
			rhi::interface_header header
			{
				.byteSize = sizeof(device_config),
				.version  = 1,
			};
			std::uint32_t queueLimit   = 0;
			std::uint32_t memoryBudget = 0;
		};

		struct instance_config final
		{
			rhi::interface_header header
			{
				.byteSize = sizeof(instance_config),
				.version  = 1,
			};
			std::uint32_t adapterLimit = 0;
		};

		struct observations final
		{
			std::size_t deviceBlocks   = 0;
			std::size_t instanceBlocks = 0;
			std::uint32_t queueLimit   = 0;
			std::uint32_t memoryBudget = 0;
			std::uint32_t adapterLimit = 0;
			std::uint32_t deviceCalls  = 0;
		};

		observations g_Observed{};
		void record_instance(const rhi::instance_desc & desc) AZO_NOEXCEPT;
		void * record_device(const rhi::device_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	} // namespace builder_config_test
} // namespace

namespace azo::rhi::native
{
	template <>
	struct device_config_for<builder_config_test::api> final
	{
		using config = builder_config_test::device_config;
	};

	template <>
	struct device_config_for<builder_config_test::other_api> final
	{
		using config = builder_config_test::device_config;
	};

	template <>
	struct instance_config_for<builder_config_test::api> final
	{
		using config = builder_config_test::instance_config;
	};
} // namespace azo::rhi::native

namespace
{
	namespace builder_config_test
	{
		void record_instance(const rhi::instance_desc & desc) AZO_NOEXCEPT
		{
			g_Observed.instanceBlocks = desc.backendConfigs.size();
			const auto config		  = rhi::native::find_instance_config<api>(desc.backendConfigs);
			if (config.block != nullptr)
			{
				g_Observed.adapterLimit = config.block->adapterLimit;
			}
		}

		void * record_device(const rhi::device_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			++g_Observed.deviceCalls;
			g_Observed.deviceBlocks = desc.backendConfigs.size();
			const auto config		= rhi::native::find_device_config<api>(desc.backendConfigs);
			if (config.block != nullptr)
			{
				g_Observed.queueLimit	= config.block->queueLimit;
				g_Observed.memoryBudget = config.block->memoryBudget;
			}

			*error = rhi::error{
				.code	 = rhi::error_code::eUnsupportedFeature,
				.message = "the configuration fixture only observes device creation",
			};

			return nullptr;
		}

		const rhi::instance_api & instance_block() AZO_NOEXCEPT
		{
			static const rhi::instance_api block
			{
				.getGraphicsApiId =
					[](void *) AZO_NOEXCEPT
				{
					return api::Id;
				},
				.enumerateAdapters =
					[](void *, std::span<rhi::adapter_info>, std::uint32_t * out, rhi::error *) AZO_NOEXCEPT
				{
					*out = 0;
					return true;
				},
				.createDevice =
					[](void *, const rhi::device_desc & desc, rhi::error * error) AZO_NOEXCEPT
				{
					return record_device(desc, error);
				},
				.destroyInstance = [](void *) AZO_NOEXCEPT {},
			};

			return block;
		}

		const void * query_interface(void * /*object*/, rhi::interface_id id, std::uint32_t version) AZO_NOEXCEPT
		{
			return id == rhi::interface_traits<rhi::instance_api>::Id && version <= 1 ? &instance_block() : nullptr;
		}

		struct instance final
		{
			const rhi::backend_object * object;
		};

		const rhi::backend_object Object{ .queryInterface = &query_interface };
		instance g_Instance{ .object = &Object };

		rhi::backend_create_info create_info()
		{
			rhi::backend_create_info info{};
			info.info.canonicalName = api::CanonicalName;
			info.info.displayName	= api::DisplayName;
			info.createInstance		= [](const void * desc, rhi::error *) AZO_NOEXCEPT
			{
				record_instance(*static_cast<const rhi::instance_desc *>(desc));
				return static_cast<void *>(&g_Instance);
			};

			return info;
		}
	} // namespace builder_config_test
} // namespace

namespace azo::rhi
{
	template <>
	rhi::result<unique_device> create_device<builder_config_test::api>(const device_desc & desc)
	{
		builder_config_test::record_instance(instance_desc_for_device(desc));
		rhi::error refusal{};
		builder_config_test::record_device(desc, &refusal);

		return refusal;
	}
} // namespace azo::rhi

namespace
{
	using builder_config_test::api;
	using builder_config_test::g_Observed;

	class device_builder_config : public testing::Test
	{
	protected:
		void SetUp() override
		{
			g_Observed = {};
			ASSERT_TRUE(test::ok(m_registry.Register<api>(builder_config_test::create_info())));
		}

		void observe(const rhi::device_builder & builder)
		{
			g_Observed = {};
			const azo::array preferred{ api::Id };
			EXPECT_TRUE(test::failed(builder.build(m_registry, preferred), rhi::error_code::eUnsupportedFeature));
			EXPECT_EQ(g_Observed.deviceCalls, 1u);
		}

		rhi::graphics_api_registry m_registry;
	};

	TEST_F(device_builder_config, RoutesCustomDeviceAndInstanceBlocksSeparately)
	{
		rhi::device_builder builder;
		builder
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 7;
				})
			.configure_instance<api>(
				[](auto & config)
				{
					config.adapterLimit = 11;
				});
		observe(builder);
		EXPECT_EQ(g_Observed.deviceBlocks, 1u);
		EXPECT_EQ(g_Observed.instanceBlocks, 1u);
		EXPECT_EQ(g_Observed.queueLimit, 7u);
		EXPECT_EQ(g_Observed.adapterLimit, 11u);
	}

	TEST_F(device_builder_config, StaticBuildCarriesBothScopes)
	{
		rhi::device_builder builder;
		builder
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 7;
				})
			.configure_instance<api>(
				[](auto & config)
				{
					config.adapterLimit = 11;
				});
		EXPECT_TRUE(test::failed(builder.build<api>(), rhi::error_code::eUnsupportedFeature));
		EXPECT_EQ(g_Observed.deviceCalls, 1u);
		EXPECT_EQ(g_Observed.queueLimit, 7u);
		EXPECT_EQ(g_Observed.adapterLimit, 11u);
	}

	TEST_F(device_builder_config, ReconfiguringPreservesFieldsAndReplacesTheEntry)
	{
		rhi::device_builder builder;
		builder
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit	= 7;
					config.memoryBudget = 11;
				})
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 9;
				});
		observe(builder);
		EXPECT_EQ(g_Observed.deviceBlocks, 1u);
		EXPECT_EQ(g_Observed.queueLimit, 9u);
		EXPECT_EQ(g_Observed.memoryBudget, 11u);
	}

	TEST_F(device_builder_config, ACopyCanReconfigureWithoutChangingTheOriginal)
	{
		rhi::device_builder original;
		original
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 7;
				})
			.configure_instance<api>(
				[](auto & config)
				{
					config.adapterLimit = 11;
				});
		rhi::device_builder copy = original;
		copy.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 9;
				})
			.configure_instance<api>(
				[](auto & config)
				{
					config.adapterLimit = 13;
				});
		observe(original);
		EXPECT_EQ(g_Observed.queueLimit, 7u);
		EXPECT_EQ(g_Observed.adapterLimit, 11u);
		observe(copy);
		EXPECT_EQ(g_Observed.queueLimit, 9u);
		EXPECT_EQ(g_Observed.adapterLimit, 13u);
	}

	TEST_F(device_builder_config, ACopyKeepsBlocksAfterTheOriginalIsDestroyed)
	{
		rhi::device_builder surviving;
		{
			rhi::device_builder original;
			original.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 7;
				});
			original.configure_instance<api>(
				[](auto & config)
				{
					config.adapterLimit = 11;
				});
			surviving = original;
		}

		rhi::device_builder moved = std::move(surviving);
		observe(moved);
		EXPECT_EQ(g_Observed.queueLimit, 7u);
		EXPECT_EQ(g_Observed.adapterLimit, 11u);
		EXPECT_EQ(g_Observed.deviceBlocks, 1u);
		EXPECT_EQ(g_Observed.instanceBlocks, 1u);
	}

	TEST_F(device_builder_config, CarriesSeveralApisWithoutMixingTheirBlocks)
	{
		rhi::device_builder builder;
		builder
			.configure<api>(
				[](auto & config)
				{
					config.queueLimit = 7;
				})
			.configure<builder_config_test::other_api>(
				[](auto & config)
				{
					config.queueLimit = 31;
				});
		observe(builder);
		EXPECT_EQ(g_Observed.deviceBlocks, 2u);
		EXPECT_EQ(g_Observed.queueLimit, 7u);
	}
} // namespace

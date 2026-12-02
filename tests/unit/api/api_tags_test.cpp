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

#include "azoth/core/stl/hash.hpp"
#include "azoth/rhi/core/hash.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <type_traits>

namespace rhi = azo::rhi;

namespace
{

	TEST(GraphicsApiId, IsDerivedFromTheCanonicalName)
	{
		static_assert(rhi::make_graphics_api_id("azoth.rhi.vulkan") == rhi::vulkan_api::Id);
		static_assert(rhi::make_graphics_api_id("azoth.rhi.d3d12") == rhi::d3d12_api::Id);
		static_assert(rhi::make_graphics_api_id("azoth.rhi.metal") == rhi::metal_api::Id);
		static_assert(rhi::make_graphics_api_id("azoth.rhi.metal4") == rhi::metal4_api::Id);
		static_assert(rhi::make_graphics_api_id("azoth.rhi.null") == rhi::null_api::Id);

		static_assert(rhi::make_graphics_api_id(rhi::vulkan_api::CanonicalName) == rhi::vulkan_api::Id);
		static_assert(rhi::make_graphics_api_id(rhi::null_api::CanonicalName) == rhi::null_api::Id);

		SUCCEED();
	}

	TEST(GraphicsApiId, HoldsTheValuesThisReleasePublished)
	{
		static_assert(rhi::vulkan_api::Id.value == 0x299d772fb8075109ULL);
		static_assert(rhi::d3d12_api::Id.value == 0x7941a2f4ac8cf74eULL);
		static_assert(rhi::metal_api::Id.value == 0x3cfc979e01c9c8cdULL);
		static_assert(rhi::null_api::Id.value == 0x0a57d2b2badd572fULL);

		EXPECT_EQ(rhi::metal4_api::Id.value, rhi::hash::fnv1a64_hash("azoth.rhi.metal4"));

		EXPECT_EQ(rhi::vulkan_api::Id.value, rhi::hash::fnv1a64_hash("azoth.rhi.vulkan"));
		EXPECT_EQ(rhi::null_api::Id.value, rhi::hash::fnv1a64_hash("azoth.rhi.null"));
	}

	TEST(GraphicsApiId, IsDistinctForEveryBackend)
	{
		constexpr azo::array ids{ rhi::vulkan_api::Id, rhi::d3d12_api::Id, rhi::metal_api::Id, rhi::metal4_api::Id, rhi::null_api::Id };

		for (std::size_t lhs = 0; lhs < ids.size(); ++lhs)
		{
			for (std::size_t rhs = lhs + 1; rhs < ids.size(); ++rhs)
			{
				EXPECT_NE(ids.at(lhs), ids.at(rhs)) << "two backends share an id, so a registry lookup cannot tell them apart";
			}
		}
	}

	TEST(GraphicsApiId, IsATrivialComparableValue)
	{
		static_assert(std::is_trivially_copyable_v<rhi::graphics_api_id>);
		static_assert(sizeof(rhi::graphics_api_id) == sizeof(std::uint64_t));
		static_assert(rhi::graphics_api_id{ 5 } == rhi::graphics_api_id{ 5 });
		static_assert(rhi::graphics_api_id{ 5 } != rhi::graphics_api_id{ 6 });

		constexpr rhi::graphics_api_id unset{};
		static_assert(unset.value == 0);
		static_assert(unset != rhi::vulkan_api::Id);

		SUCCEED();
	}

	TEST(GraphicsApiTagConcept, AcceptsEveryShippedTag)
	{
		static_assert(rhi::graphics_api_tag<rhi::vulkan_api>);
		static_assert(rhi::graphics_api_tag<rhi::d3d12_api>);
		static_assert(rhi::graphics_api_tag<rhi::metal_api>);
		static_assert(rhi::graphics_api_tag<rhi::metal4_api>);
		static_assert(rhi::graphics_api_tag<rhi::null_api>);

		SUCCEED();
	}

	struct not_derived final
	{
		static constexpr std::string_view CanonicalName = "test.tag";
		static constexpr std::string_view DisplayName	= "Test Tag";
		static constexpr rhi::graphics_api_id id{ 1 };
	};

	struct not_empty final : rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "test.tag";
		static constexpr std::string_view DisplayName	= "Test Tag";
		static constexpr rhi::graphics_api_id id{ 1 };
		int state = 0;
	};

	struct not_final : rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "test.tag";
		static constexpr std::string_view DisplayName	= "Test Tag";
		static constexpr rhi::graphics_api_id id{ 1 };
	};

	struct no_names final : rhi::graphics_api_tag_root
	{
		static constexpr rhi::graphics_api_id id{ 1 };
	};

	TEST(GraphicsApiTagConcept, RejectsTypesThatOnlyLookLikeTags)
	{
		static_assert(!rhi::graphics_api_tag<not_derived>);
		static_assert(!rhi::graphics_api_tag<not_empty>);
		static_assert(!rhi::graphics_api_tag<not_final>);
		static_assert(!rhi::graphics_api_tag<no_names>);
		static_assert(!rhi::graphics_api_tag<int>);

		SUCCEED();
	}

	TEST(ShortApiName, DistinguishesTheTwoMetalBackends)
	{
		static_assert(rhi::short_api_name(rhi::metal_api::CanonicalName) == "metal");
		static_assert(rhi::short_api_name(rhi::metal4_api::CanonicalName) == "metal4");

		static_assert(rhi::is_metal_family(rhi::metal_api::Id));
		static_assert(rhi::is_metal_family(rhi::metal4_api::Id));
		static_assert(!rhi::is_metal_family(rhi::vulkan_api::Id));
		static_assert(!rhi::is_metal_family(rhi::null_api::Id));

		SUCCEED();
	}

	TEST(GraphicsApiTag, CarriesBothANameForCodeAndANameForPeople)
	{
		static_assert(rhi::vulkan_api::CanonicalName == "azoth.rhi.vulkan");
		static_assert(rhi::vulkan_api::DisplayName == "Vulkan");
		static_assert(rhi::d3d12_api::CanonicalName == "azoth.rhi.d3d12");
		static_assert(rhi::d3d12_api::DisplayName == "Direct3D 12");
		static_assert(rhi::metal_api::CanonicalName == "azoth.rhi.metal");
		static_assert(rhi::metal_api::DisplayName == "Metal 3");
		static_assert(rhi::metal4_api::CanonicalName == "azoth.rhi.metal4");
		static_assert(rhi::metal4_api::DisplayName == "Metal 4");
		static_assert(rhi::null_api::CanonicalName == "azoth.rhi.null");
		static_assert(rhi::null_api::DisplayName == "Null RHI");

		SUCCEED();
	}

	TEST(GraphicsApiTag, CostsNothingToPassAround)
	{
		static_assert(std::is_empty_v<rhi::vulkan_api>);
		static_assert(std::is_empty_v<rhi::d3d12_api>);
		static_assert(std::is_empty_v<rhi::metal_api>);
		static_assert(std::is_empty_v<rhi::metal4_api>);
		static_assert(std::is_empty_v<rhi::null_api>);

		SUCCEED();
	}

	TEST(GraphicsApiTag, IsNameableOnEveryPlatform)
	{
		constexpr azo::array names
		{
			rhi::vulkan_api::CanonicalName,
			rhi::d3d12_api::CanonicalName,
			rhi::metal_api::CanonicalName,
			rhi::metal4_api::CanonicalName,
			rhi::null_api::CanonicalName,
		};

		for (const std::string_view name : names)
		{
			EXPECT_TRUE(name.starts_with("azoth.rhi.")) << name << " is outside the reserved id namespace";
		}
	}

} // namespace

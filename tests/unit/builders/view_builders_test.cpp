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

#include "azoth/rhi/builders/texture_view_builders.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi = azo::rhi;

namespace
{

	TEST(TextureViewBuilder, DefaultsToTheFirstMipAndLayerOfATwoDimensionalColorTexture)
	{
		const rhi::texture_view_desc desc = rhi::texture_view_builder{}.build();

		EXPECT_EQ(desc.type, rhi::texture_view_type::eTex2D);
		EXPECT_EQ(desc.format, rhi::format::eUndefined) << "an unset view format has to inherit from the source texture";
		EXPECT_TRUE(desc.range.aspects.contains(rhi::texture_aspect::eColor));
		EXPECT_EQ(desc.range.baseMip, 0u);
		EXPECT_EQ(desc.range.mipCount, 1u);
		EXPECT_EQ(desc.range.baseLayer, 0u);
		EXPECT_EQ(desc.range.layerCount, 1u);
	}

	TEST(TextureViewBuilder, SlicesMipsAndLayersIndependently)
	{
		const rhi::texture_view_desc desc = rhi::texture_view_builder{}.type(rhi::texture_view_type::eTex2DArray).mips(2, 3).layers(4, 2).build();

		EXPECT_EQ(desc.range.baseMip, 2u);
		EXPECT_EQ(desc.range.mipCount, 3u);
		EXPECT_EQ(desc.range.baseLayer, 4u);
		EXPECT_EQ(desc.range.layerCount, 2u);
	}

	TEST(TextureViewBuilder, RangeReplacesEverythingTheSlicersWouldHaveSet)
	{
		const rhi::texture_view_desc desc = rhi::texture_view_builder{}
												.mips(5, 5)
												.range(rhi::texture_subresource_range{
													.aspects	= rhi::texture_aspect::eDepth,
													.baseMip	= 0,
													.mipCount	= 1,
													.baseLayer	= 0,
													.layerCount = 1,
												})
												.build();

		EXPECT_EQ(desc.range.baseMip, 0u);
		EXPECT_EQ(desc.range.mipCount, 1u);
		EXPECT_TRUE(desc.range.aspects.contains(rhi::texture_aspect::eDepth));
		EXPECT_FALSE(desc.range.aspects.contains(rhi::texture_aspect::eColor));
	}

	TEST(TextureViewBuilder, SelectsTheDepthAspectForADepthStencilView)
	{
		const rhi::texture_view_desc depth = rhi::texture_view_builder{}.format(rhi::format::eD32FloatS8UInt).aspects(rhi::texture_aspect::eDepth).build();

		EXPECT_TRUE(depth.range.aspects.contains(rhi::texture_aspect::eDepth));
		EXPECT_FALSE(depth.range.aspects.contains(rhi::texture_aspect::eStencil));

		const rhi::texture_view_desc stencil = rhi::texture_view_builder{}.format(rhi::format::eD32FloatS8UInt).aspects(rhi::texture_aspect::eStencil).build();
		EXPECT_TRUE(stencil.range.aspects.contains(rhi::texture_aspect::eStencil));
	}

	TEST(TextureViewBuilder, CarriesADebugNameIntoTheDesc)
	{
		rhi::texture_view_builder builder;
		builder.debug_name("azoth.rhi.test.view");

		const rhi::texture_view_desc desc = builder.build();
		ASSERT_NE(desc.debugName, nullptr);
		EXPECT_STREQ(desc.debugName, "azoth.rhi.test.view");

		EXPECT_EQ(rhi::texture_view_builder{}.build().debugName, nullptr);
	}

	TEST(SamplerBuilder, DefaultsToTrilinearRepeatWithNoComparison)
	{
		const rhi::sampler_desc desc = rhi::sampler_builder{}.build();

		EXPECT_EQ(desc.magFilter, rhi::filter::eLinear);
		EXPECT_EQ(desc.minFilter, rhi::filter::eLinear);
		EXPECT_EQ(desc.mipmapMode, rhi::mipmap_mode::eLinear);
		EXPECT_EQ(desc.addressU, rhi::address_mode::eRepeat);
		EXPECT_EQ(desc.addressV, rhi::address_mode::eRepeat);
		EXPECT_EQ(desc.addressW, rhi::address_mode::eRepeat);
		EXPECT_FLOAT_EQ(desc.mipLodBias, 0.0f);
		EXPECT_FALSE(desc.anisotropyEnable);
		EXPECT_FLOAT_EQ(desc.maxAnisotropy, 1.0f);
		EXPECT_FALSE(desc.compareEnable);
		EXPECT_FLOAT_EQ(desc.minLod, 0.0f);
		EXPECT_FLOAT_EQ(desc.maxLod, 1000.0f);
		EXPECT_EQ(desc.borderColor, rhi::border_color::eOpaqueBlackFloat);
	}

	TEST(SamplerBuilder, FilterShorthandsSetBothEndsOfTheFilterPair)
	{
		const rhi::sampler_desc nearest = rhi::sampler_builder{}.nearest().build();
		EXPECT_EQ(nearest.magFilter, rhi::filter::eNearest);
		EXPECT_EQ(nearest.minFilter, rhi::filter::eNearest);

		const rhi::sampler_desc linear = rhi::sampler_builder{}.nearest().linear().build();
		EXPECT_EQ(linear.magFilter, rhi::filter::eLinear);
		EXPECT_EQ(linear.minFilter, rhi::filter::eLinear);

		const rhi::sampler_desc mixed = rhi::sampler_builder{}.filter(rhi::filter::eNearest, rhi::filter::eLinear).build();
		EXPECT_EQ(mixed.magFilter, rhi::filter::eNearest);
		EXPECT_EQ(mixed.minFilter, rhi::filter::eLinear);
	}

	TEST(SamplerBuilder, AddressAllSetsEveryAxisAndAddressSetsThemSeparately)
	{
		const rhi::sampler_desc clamped = rhi::sampler_builder{}.address_all(rhi::address_mode::eClampToEdge).build();
		EXPECT_EQ(clamped.addressU, rhi::address_mode::eClampToEdge);
		EXPECT_EQ(clamped.addressV, rhi::address_mode::eClampToEdge);
		EXPECT_EQ(clamped.addressW, rhi::address_mode::eClampToEdge);

		const rhi::sampler_desc mixed =
			rhi::sampler_builder{}.address(rhi::address_mode::eRepeat, rhi::address_mode::eClampToBorder, rhi::address_mode::eMirroredRepeat).build();
		EXPECT_EQ(mixed.addressU, rhi::address_mode::eRepeat);
		EXPECT_EQ(mixed.addressV, rhi::address_mode::eClampToBorder);
		EXPECT_EQ(mixed.addressW, rhi::address_mode::eMirroredRepeat);
	}

	TEST(SamplerBuilder, TakesTheLodRangeAndBiasTogether)
	{
		const rhi::sampler_desc desc = rhi::sampler_builder{}.lod(1.0f, 8.0f, -0.5f).build();

		EXPECT_FLOAT_EQ(desc.minLod, 1.0f);
		EXPECT_FLOAT_EQ(desc.maxLod, 8.0f);
		EXPECT_FLOAT_EQ(desc.mipLodBias, -0.5f);
	}

	TEST(SamplerBuilder, EnablesAnisotropyAndComparisonAlongsideTheirValues)
	{
		const rhi::sampler_desc anisotropic = rhi::sampler_builder{}.anisotropy(16.0f).build();
		EXPECT_TRUE(anisotropic.anisotropyEnable);
		EXPECT_FLOAT_EQ(anisotropic.maxAnisotropy, 16.0f);

		const rhi::sampler_desc shadow = rhi::sampler_builder{}.compare(rhi::compare_op::eLessOrEqual).build();
		EXPECT_TRUE(shadow.compareEnable);
		EXPECT_EQ(shadow.compareOp, rhi::compare_op::eLessOrEqual);

		const rhi::sampler_desc disabled = rhi::sampler_builder{}.anisotropy(16.0f, false).build();
		EXPECT_FALSE(disabled.anisotropyEnable);
		EXPECT_FLOAT_EQ(disabled.maxAnisotropy, 16.0f);
	}

	TEST(SamplerBuilder, CarriesTheBorderColorUsedByClampToBorder)
	{
		const rhi::sampler_desc desc =
			rhi::sampler_builder{}.address_all(rhi::address_mode::eClampToBorder).border(rhi::border_color::eOpaqueWhiteFloat).build();

		EXPECT_EQ(desc.addressU, rhi::address_mode::eClampToBorder);
		EXPECT_EQ(desc.borderColor, rhi::border_color::eOpaqueWhiteFloat);
	}

} // namespace

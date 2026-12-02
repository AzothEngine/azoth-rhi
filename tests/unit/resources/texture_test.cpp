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

#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <string_view>
#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class texture_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(texture_test);

	TEST_P(texture_test, CreatesAndDestroysASampledTexture)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);

		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, CreatesTheAttachmentShapesARendererNeedsOnItsFirstFrame)
	{
		rhi::error error{};

		for (const rhi::texture_desc & desc : { test::samples::color_target_2d(), test::samples::depth_target_2d(), test::samples::mipped_texture_2d() })
		{
			const rhi::texture_handle texture = dev().create_texture(desc, error);
			EXPECT_TRUE(test::ok(texture.is_valid(), error)) << "a baseline texture shape was refused";
			if (texture.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
			}
		}
	}

	TEST_P(texture_test, ReportsWhatATextureWasCreatedWith)
	{
		rhi::error error{};
		const rhi::texture_desc desc	  = test::samples::mipped_texture_2d();
		const rhi::texture_handle texture = dev().create_texture(desc, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_info info{};
		ASSERT_TRUE(test::ok(dev().get_texture_info(texture, info, error), error));

		EXPECT_EQ(info.desc.format, desc.format);
		EXPECT_EQ(info.desc.width, desc.width);
		EXPECT_EQ(info.desc.height, desc.height);
		EXPECT_EQ(info.desc.mipLevels, desc.mipLevels);
		EXPECT_EQ(info.desc.arrayLayers, desc.arrayLayers);
		EXPECT_EQ(info.desc.type, desc.type);
		EXPECT_EQ(info.desc.usage, desc.usage);

		EXPECT_EQ(info.desc.debugName, nullptr) << "a backend kept the caller's debug name past the call that lent it";

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, ReportsWhatABufferWasCreatedWith)
	{
		rhi::error error{};
		const rhi::buffer_desc desc
		{
			.size	   = 4096,
			.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst,
			.debugName = "azoth.rhi.test.describedBuffer",
		};

		const rhi::buffer_handle buffer = dev().create_buffer(desc, error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::buffer_info info{};
		ASSERT_TRUE(test::ok(dev().get_buffer_info(buffer, info, error), error));

		EXPECT_EQ(info.desc.size, desc.size);
		EXPECT_EQ(info.desc.usage, desc.usage);

		EXPECT_TRUE(info.allocationSize == 0 || info.allocationSize >= desc.size)
			<< "a buffer that owns an allocation reported one smaller than the size it was created with: " << info.allocationSize;

		EXPECT_EQ(info.desc.debugName, nullptr) << "a backend kept the caller's debug name past the call that lent it";

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(texture_test, RefusesToDescribeABufferThisDeviceNeverCreated)
	{
		rhi::error error{};
		rhi::buffer_info info{};

		EXPECT_TRUE(test::failed(dev().get_buffer_info(rhi::buffer_handle{}, info, error), error, rhi::error_code::eInvalidHandle));
		EXPECT_EQ(info.desc.size, 0u);
		EXPECT_EQ(info.allocationSize, 0u);
	}

	TEST_P(texture_test, RefusesToDescribeATextureThisDeviceNeverCreated)
	{
		rhi::error error{};
		rhi::texture_info info{};

		EXPECT_TRUE(test::failed(dev().get_texture_info(rhi::texture_handle{}, info, error), error, rhi::error_code::eInvalidHandle));

		EXPECT_EQ(info.desc.format, rhi::format::eUndefined);
		EXPECT_EQ(info.allocationSize, 0u);
	}

	TEST_P(texture_test, CreatesTheTextureTypesTheEnumDeclares)
	{
		rhi::error error{};

		rhi::texture_desc oneDimensional = test::samples::sampled_texture_2d();
		oneDimensional.type				 = rhi::texture_type::eTex1D;
		oneDimensional.height			 = 1;

		rhi::texture_desc volume = test::samples::sampled_texture_2d(16);
		volume.type				 = rhi::texture_type::eTex3D;
		volume.depth			 = 16;

		rhi::texture_desc cube = test::samples::sampled_texture_2d(32);
		cube.type			   = rhi::texture_type::eTexCube;
		cube.arrayLayers	   = 6;

		for (const rhi::texture_desc & desc : { oneDimensional, volume, cube })
		{
			const rhi::texture_handle texture = dev().create_texture(desc, error);
			EXPECT_TRUE(test::ok(texture.is_valid(), error)) << "texture type " << static_cast<int>(std::to_underlying(desc.type)) << " was refused";
			if (texture.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
			}
		}
	}

	TEST_P(texture_test, CreatesAViewOverAnExistingTexture)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, CreatesSeveralViewsOverOneTexture)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc wholeDesc	 = test::samples::full_texture_view();
		wholeDesc.range.mipCount			 = 4;
		const rhi::texture_view_handle whole = dev().create_texture_view(texture, wholeDesc, error);
		ASSERT_TRUE(test::ok(whole.is_valid(), error));

		rhi::texture_view_desc singleMip	  = test::samples::full_texture_view();
		singleMip.range.baseMip				  = 2;
		singleMip.range.mipCount			  = 1;
		const rhi::texture_view_handle sliced = dev().create_texture_view(texture, singleMip, error);
		ASSERT_TRUE(test::ok(sliced.is_valid(), error));

		EXPECT_NE(whole, sliced) << "two views of the same texture share a handle";

		EXPECT_TRUE(test::ok(dev().destroy(sliced, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(whole, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, ACubeViewTakesSixLayersAndACubeArrayViewAMultipleOfSix)
	{
		rhi::texture_desc cubes = test::samples::sampled_texture_2d(32);
		cubes.type				= rhi::texture_type::eTexCube;
		cubes.arrayLayers		= 18;

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(cubes, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		struct view_case final
		{
			rhi::texture_view_type type;
			std::uint32_t baseLayer;
			std::uint32_t layerCount;
			bool fits;
		};

		const bool cubeArrays = caps().supportsCubeArrays;
		for (const view_case & shape : azo::to_array<view_case>({
				 { rhi::texture_view_type::eTexCube, 0, 6, true },
				 { rhi::texture_view_type::eTexCube, 6, 6, true },
				 { rhi::texture_view_type::eTexCube, 0, 1, false },
				 { rhi::texture_view_type::eTexCube, 0, 5, false },
				 { rhi::texture_view_type::eTexCube, 0, 12, false },
				 { rhi::texture_view_type::eTexCubeArray, 0, 6, true },
				 { rhi::texture_view_type::eTexCubeArray, 6, 12, true },
				 { rhi::texture_view_type::eTexCubeArray, 0, 1, false },
				 { rhi::texture_view_type::eTexCubeArray, 0, 7, false },
				 { rhi::texture_view_type::eTexCubeArray, 0, 11, false },
			 }))
		{
			if (shape.type == rhi::texture_view_type::eTexCubeArray && !cubeArrays)
			{
				continue;
			}

			rhi::texture_view_desc desc = test::samples::full_texture_view(shape.type);
			desc.range.baseLayer		= shape.baseLayer;
			desc.range.layerCount		= shape.layerCount;

			rhi::error viewError{};
			const rhi::texture_view_handle view = dev().create_texture_view(texture, desc, viewError);
			if (shape.fits)
			{
				EXPECT_TRUE(test::ok(view.is_valid(), viewError))
					<< "view type " << static_cast<int>(std::to_underlying(shape.type)) << " over layers " << shape.baseLayer << "+" << shape.layerCount;
			}
			else
			{
				EXPECT_TRUE(test::failed(view.is_valid(), viewError, rhi::error_code::eInvalidArgument))
					<< "view type " << static_cast<int>(std::to_underlying(shape.type)) << " over layers " << shape.baseLayer << "+" << shape.layerCount;
			}

			if (view.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(view, {}, &viewError), viewError));
			}
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, ViewsALinearTextureAsSrgbWhenItAllowedFormatViews)
	{
		rhi::error error{};
		rhi::texture_desc desc			  = test::samples::sampled_texture_2d();
		desc.allowFormatViews			  = true;
		const rhi::texture_handle texture = dev().create_texture(desc, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc viewDesc = test::samples::full_texture_view();
		viewDesc.format					= rhi::format::eRGBA8Srgb;

		const rhi::texture_view_handle view = dev().create_texture_view(texture, viewDesc, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "a texture that allows format views refused one";
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "an sRGB view of a linear texture tripped native validation");

		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesAFormatViewOfATextureThatDidNotAllowOne)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "texture formats (the null backend models no resource state)");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc viewDesc = test::samples::full_texture_view();
		viewDesc.format					= rhi::format::eRGBA8Srgb;

		rhi::error viewError{};
		const rhi::texture_view_handle view = dev().create_texture_view(texture, viewDesc, viewError);
		EXPECT_FALSE(view.is_valid()) << "a view reinterpreted a texture that never allowed format views";
		EXPECT_EQ(viewError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, ViewsATextureAtItsOwnFormatWithoutAllowingFormatViews)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc sameFormat = test::samples::full_texture_view();
		sameFormat.format				  = rhi::format::eRGBA8UNorm;

		const rhi::texture_view_handle view = dev().create_texture_view(texture, sameFormat, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "naming the texture's own format was treated as a reinterpretation";

		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, SwizzlesASampledViewWhenTheDeviceReportsIt)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTextureViewSwizzle, "texture view swizzle");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(1024, rhi::format::eR8UNorm), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc viewDesc = test::samples::full_texture_view();
		viewDesc.swizzle				= rhi::component_mapping{
			.r = rhi::component_swizzle::eR,
			.g = rhi::component_swizzle::eR,
			.b = rhi::component_swizzle::eR,
			.a = rhi::component_swizzle::eOne,
		};

		const rhi::texture_view_handle view = dev().create_texture_view(texture, viewDesc, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "a sampled texture refused a swizzled view";
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a swizzled sampled view tripped native validation");

		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, TreatsAnExplicitSelfMappingAsTheIdentitySwizzle)
	{
		static_assert(rhi::component_mapping{}.is_identity());
		static_assert(rhi::component_mapping{
			.r = rhi::component_swizzle::eR,
			.g = rhi::component_swizzle::eG,
			.b = rhi::component_swizzle::eB,
			.a = rhi::component_swizzle::eA,
		}
				.is_identity());
		static_assert(!rhi::component_mapping{ .r = rhi::component_swizzle::eG }.is_identity());
		static_assert(!rhi::component_mapping{ .a = rhi::component_swizzle::eOne }.is_identity());

		rhi::error error{};
		rhi::texture_desc storage = test::samples::sampled_texture_2d();
		storage.usage			  = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eStorage;

		const rhi::texture_handle texture = dev().create_texture(storage, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc viewDesc = test::samples::full_texture_view();
		viewDesc.swizzle				= rhi::component_mapping{
			.r = rhi::component_swizzle::eR,
			.g = rhi::component_swizzle::eG,
			.b = rhi::component_swizzle::eB,
			.a = rhi::component_swizzle::eA,
		};

		const rhi::texture_view_handle view = dev().create_texture_view(texture, viewDesc, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "an explicit self-mapping was refused as a swizzle";

		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesASwizzledViewThatCouldBeBoundAsStorageOrAnAttachment)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTextureViewSwizzle, "texture view swizzle");
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "texture usage (the null backend models no resource state)");

		rhi::error error{};
		rhi::texture_desc storage = test::samples::sampled_texture_2d();
		storage.usage			  = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eStorage;

		const rhi::texture_handle texture = dev().create_texture(storage, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc wide = test::samples::full_texture_view();
		wide.swizzle				= rhi::component_mapping{ .a = rhi::component_swizzle::eOne };

		rhi::error wideError{};
		const rhi::texture_view_handle refused = dev().create_texture_view(texture, wide, wideError);
		EXPECT_FALSE(refused.is_valid()) << "a swizzled view was allowed to inherit storage usage";
		EXPECT_EQ(wideError.code, rhi::error_code::eInvalidArgument);

		rhi::texture_view_desc narrowed = wide;
		narrowed.usage					= rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled);

		const rhi::texture_view_handle allowed = dev().create_texture_view(texture, narrowed, error);
		EXPECT_TRUE(test::ok(allowed.is_valid(), error)) << "narrowing the view usage to sampled did not permit the swizzle";

		if (allowed.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(allowed, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, DescribesMultiPlanarFormatsIndependentlyOfAnyDevice)
	{
		static_assert(rhi::plane_count_of(rhi::format::eRGBA8UNorm) == 1);
		static_assert(!rhi::is_multi_planar_format(rhi::format::eRGBA8UNorm));

		static_assert(rhi::plane_count_of(rhi::format::eG8B8R8Biplanar420UNorm) == 2);
		static_assert(rhi::is_multi_planar_format(rhi::format::eG8B8R8Biplanar420UNorm));
		static_assert(rhi::plane_format_of(rhi::format::eG8B8R8Biplanar420UNorm, 0) == rhi::format::eR8UNorm);
		static_assert(rhi::plane_format_of(rhi::format::eG8B8R8Biplanar420UNorm, 1) == rhi::format::eRG8UNorm);
		static_assert(rhi::plane_format_of(rhi::format::eG8B8R8Biplanar420UNorm, 2) == rhi::format::eUndefined);

		static_assert(rhi::plane_extent_divisor_of(rhi::format::eG8B8R8Biplanar420UNorm, 0) == 1);
		static_assert(rhi::plane_extent_divisor_of(rhi::format::eG8B8R8Biplanar420UNorm, 1) == 2);

		static_assert(rhi::plane_count_of(rhi::format::eG8B8R8Triplanar420UNorm) == 3);
		static_assert(rhi::plane_format_of(rhi::format::eG8B8R8Triplanar420UNorm, 2) == rhi::format::eR8UNorm);

		static_assert(rhi::plane_index_of(rhi::flags<rhi::texture_aspect>(rhi::texture_aspect::eColor)) == rhi::NoPlane);
		static_assert(rhi::plane_index_of(rhi::flags<rhi::texture_aspect>(rhi::texture_aspect::ePlane1)) == 1);
	}

	TEST_P(texture_test, ViewsOnePlaneOfAMultiPlanarTextureAsItsOwnSinglePlaneFormat)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsMultiPlanarFormats, "multi-planar formats");

		rhi::error error{};
		rhi::texture_desc video = test::samples::sampled_texture_2d();
		video.format			= rhi::format::eG8B8R8Biplanar420UNorm;

		const rhi::texture_handle texture = dev().create_texture(video, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		for (const rhi::texture_aspect aspect : { rhi::texture_aspect::ePlane0, rhi::texture_aspect::ePlane1 })
		{
			rhi::texture_view_desc planeView = test::samples::full_texture_view();
			planeView.range.aspects			 = rhi::flags<rhi::texture_aspect>(aspect);

			const rhi::texture_view_handle view = dev().create_texture_view(texture, planeView, error);
			EXPECT_TRUE(test::ok(view.is_valid(), error)) << "a plane view of a biplanar texture was refused";
			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a plane view tripped native validation");

			if (view.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
			}
		}

		rhi::texture_view_desc missingPlane = test::samples::full_texture_view();
		missingPlane.range.aspects			= rhi::flags<rhi::texture_aspect>(rhi::texture_aspect::ePlane2);

		rhi::error planeError{};
		const rhi::texture_view_handle refused = dev().create_texture_view(texture, missingPlane, planeError);
		if (!is_null_backend())
		{
			EXPECT_FALSE(refused.is_valid()) << "a view named a plane the format does not have";
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesAMultiPlanarTextureWhereTheBackendCannotCreateOne)
	{
		AZO_RHI_REQUIRE_CAP(!caps().supportsMultiPlanarFormats, "a backend without multi-planar creation");

		rhi::error error{};
		rhi::texture_desc video = test::samples::sampled_texture_2d();
		video.format			= rhi::format::eG8B8R8Biplanar420UNorm;

		const rhi::texture_handle texture = dev().create_texture(video, error);
		EXPECT_FALSE(texture.is_valid()) << "a backend reporting no multi-planar support created one anyway";
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFormat);
	}

	TEST_P(texture_test, SamplesAMultiPlanarTextureThroughAYcbcrConversionWhereTheDeviceHasOne)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsSamplerYcbcrConversion, "sampler Y'CbCr conversion");

		rhi::error error{};
		rhi::texture_desc video = test::samples::sampled_texture_2d();
		video.format			= rhi::format::eG8B8R8Biplanar420UNorm;

		const rhi::texture_handle texture = dev().create_texture(video, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		const rhi::sampler_ycbcr_conversion_desc conversion
		{
			.format = rhi::format::eG8B8R8Biplanar420UNorm,
			.model	= rhi::ycbcr_model::eYcbcr709,
			.range	= rhi::ycbcr_range::eNarrow,
		};

		rhi::texture_view_desc viewDesc = test::samples::full_texture_view();
		viewDesc.ycbcrConversion		= &conversion;

		const rhi::texture_view_handle view = dev().create_texture_view(texture, viewDesc, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "a view carrying a Y'CbCr conversion was refused";

		rhi::sampler_desc samplerDesc = test::samples::linear_sampler();
		samplerDesc.addressU		  = rhi::address_mode::eClampToEdge;
		samplerDesc.addressV		  = rhi::address_mode::eClampToEdge;
		samplerDesc.addressW		  = rhi::address_mode::eClampToEdge;
		samplerDesc.ycbcrConversion	  = &conversion;

		const rhi::sampler_handle sampler = dev().create_sampler(samplerDesc, error);
		EXPECT_TRUE(test::ok(sampler.is_valid(), error)) << "a sampler carrying a Y'CbCr conversion was refused";
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a Y'CbCr conversion tripped native validation");

		if (sampler.is_valid())
		{
			const azo::array immutable{ sampler };
			const azo::array bindings
			{
				rhi::descriptor_binding{
					.binding		   = 0,
					.type			   = rhi::descriptor_type::eCombinedImageSampler,
					.count			   = 1,
					.stages			   = rhi::shader_stage::eFragment,
					.immutableSamplers = immutable,
				},
			};

			const rhi::descriptor_set_layout_handle layout = dev().create_descriptor_set_layout(rhi::descriptor_set_layout_desc{ .bindings = bindings }, error);
			EXPECT_TRUE(test::ok(layout.is_valid(), error)) << "a layout baking in a Y'CbCr sampler was refused";
			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "an immutable Y'CbCr sampler tripped native validation");

			if (layout.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
			}

			EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
		}

		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesAWholeTextureViewOfAMultiPlanarFormatWithNoConversion)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsMultiPlanarFormats, "multi-planar formats");
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "texture formats (the null backend models no resource state)");

		rhi::error error{};
		rhi::texture_desc video = test::samples::sampled_texture_2d();
		video.format			= rhi::format::eG8B8R8Biplanar420UNorm;

		const rhi::texture_handle texture = dev().create_texture(video, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::error viewError{};
		const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), viewError);
		EXPECT_FALSE(view.is_valid()) << "a whole-texture view of a multi-planar format was allowed with no conversion";
		EXPECT_EQ(viewError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesAYcbcrConversionWhereTheBackendHasNoSuchObject)
	{
		AZO_RHI_REQUIRE_CAP(!caps().supportsSamplerYcbcrConversion, "a backend without sampler Y'CbCr conversion");
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "sampler state (the null backend models none)");

		const rhi::sampler_ycbcr_conversion_desc conversion{ .format = rhi::format::eG8B8R8Biplanar420UNorm };

		rhi::sampler_desc samplerDesc = test::samples::linear_sampler();
		samplerDesc.ycbcrConversion	  = &conversion;

		rhi::error error{};
		const rhi::sampler_handle sampler = dev().create_sampler(samplerDesc, error);
		EXPECT_FALSE(sampler.is_valid()) << "a backend with no conversion object accepted one";
		EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature);
	}

	TEST_P(texture_test, RefusesATextureWithAZeroDimension)
	{
		for (const char * axis : { "width", "height", "depth" })
		{
			rhi::texture_desc desc = test::samples::sampled_texture_2d();
			if (std::string_view(axis) == "width")
			{
				desc.width = 0;
			}
			else if (std::string_view(axis) == "height")
			{
				desc.height = 0;
			}
			else
			{
				desc.depth = 0;
			}

			rhi::error error{};
			const rhi::texture_handle texture = dev().create_texture(desc, error);
			EXPECT_FALSE(texture.is_valid()) << "a texture with a zero " << axis << " was accepted";
			EXPECT_EQ(error.code, rhi::error_code::eInvalidArgument) << "zero " << axis;
		}
	}

	TEST_P(texture_test, RefusesMoreMipLevelsThanTheExtentCanHold)
	{
		rhi::texture_desc desc = test::samples::sampled_texture_2d(16);

		desc.mipLevels = 6;

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(desc, error);
		EXPECT_FALSE(texture.is_valid()) << "a 16x16 texture was given a sixth mip level";
		EXPECT_EQ(error.code, rhi::error_code::eInvalidArgument);
	}

	TEST_P(texture_test, RefusesToViewATextureThatWasNeverCreated)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::texture_view_handle view = dev().create_texture_view(
			rhi::texture_handle{
				.index		= 9999,
				.generation = 3,
			},
			test::samples::full_texture_view(),
			error);

		EXPECT_FALSE(view.is_valid()) << "a view was created over a texture handle the device never issued";
	}

	TEST_P(texture_test, RefusesToViewADestroyedTexture)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		ASSERT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));

		rhi::error viewError{};
		const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), viewError);
		EXPECT_FALSE(view.is_valid()) << "a view was created over a destroyed texture";
	}

	TEST_P(texture_test, RefusesAViewRangePastTheEndOfTheTexture)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc pastLastMip = test::samples::full_texture_view();
		pastLastMip.range.baseMip		   = 4;

		rhi::error mipError{};
		EXPECT_FALSE(dev().create_texture_view(texture, pastLastMip, mipError).is_valid()) << "a view based past the last mip was accepted";
		EXPECT_EQ(mipError.code, rhi::error_code::eInvalidArgument);

		rhi::texture_view_desc pastLastLayer = test::samples::full_texture_view();
		pastLastLayer.range.baseLayer		 = 1;

		rhi::error layerError{};
		EXPECT_FALSE(dev().create_texture_view(texture, pastLastLayer, layerError).is_valid()) << "a view based past the last layer was accepted";
		EXPECT_EQ(layerError.code, rhi::error_code::eInvalidArgument);

		rhi::texture_view_desc pastTheCount = test::samples::full_texture_view();
		pastTheCount.range.baseMip			= 3;
		pastTheCount.range.mipCount			= 2;

		rhi::error countError{};
		EXPECT_FALSE(dev().create_texture_view(texture, pastTheCount, countError).is_valid()) << "a view taking more mips than remain was accepted";
		EXPECT_EQ(countError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesTheWholeRangeSentinelsInAView)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc everyMip = test::samples::full_texture_view();
		everyMip.range.mipCount			= rhi::AllMips;

		rhi::error mipError{};
		EXPECT_FALSE(dev().create_texture_view(texture, everyMip, mipError).is_valid()) << "AllMips was accepted in a texture view";
		EXPECT_EQ(mipError.code, rhi::error_code::eInvalidArgument);

		rhi::texture_view_desc everyLayer = test::samples::full_texture_view();
		everyLayer.range.layerCount		  = rhi::AllLayers;

		rhi::error layerError{};
		EXPECT_FALSE(dev().create_texture_view(texture, everyLayer, layerError).is_valid()) << "AllLayers was accepted in a texture view";
		EXPECT_EQ(layerError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, RefusesAViewOfNoMipsOrNoLayers)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::mipped_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc noMips	= test::samples::full_texture_view();
		noMips.range.mipCount			= 0;
		rhi::texture_view_desc noLayers = test::samples::full_texture_view();
		noLayers.range.layerCount		= 0;
		rhi::texture_view_desc noAspect = test::samples::full_texture_view();
		noAspect.range.aspects			= {};

		for (const rhi::texture_view_desc & empty : { noMips, noLayers, noAspect })
		{
			rhi::error viewError{};
			const rhi::texture_view_handle view = dev().create_texture_view(texture, empty, viewError);
			EXPECT_FALSE(view.is_valid()) << "a view of " << empty.range.mipCount << " mips and " << empty.range.layerCount << " layers with aspects "
										  << empty.range.aspects.bits() << " was accepted";
			EXPECT_EQ(viewError.code, rhi::error_code::eInvalidArgument);

			if (view.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
			}
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(texture_test, CreatesAndDestroysASampler)
	{
		rhi::error error{};
		const rhi::sampler_handle sampler = dev().create_sampler(test::samples::linear_sampler(), error);

		ASSERT_TRUE(test::ok(sampler.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
	}

	TEST_P(texture_test, CreatesAComparisonSamplerForShadowLookups)
	{
		rhi::error error{};

		rhi::sampler_desc shadow = test::samples::linear_sampler();
		shadow.compareEnable	 = true;
		shadow.compareOp		 = rhi::compare_op::eLessOrEqual;
		shadow.addressU			 = rhi::address_mode::eClampToEdge;
		shadow.addressV			 = rhi::address_mode::eClampToEdge;

		const rhi::sampler_handle sampler = dev().create_sampler(shadow, error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
	}

	TEST_P(texture_test, HonoursAnisotropyOnlyWhenTheDeviceReportsIt)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsAnisotropy, "anisotropic filtering");

		rhi::error error{};
		rhi::sampler_desc desc = test::samples::linear_sampler();
		desc.anisotropyEnable  = true;
		desc.maxAnisotropy	   = 4.0f;

		const rhi::sampler_handle sampler = dev().create_sampler(desc, error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
	}

	TEST_P(texture_test, ReportsAMemoryFootprintForATextureDesc)
	{
		rhi::error error{};
		rhi::memory_info info{};

		if (!dev().get_texture_memory_info(test::samples::sampled_texture_2d(), info, error))
		{
			GTEST_SKIP() << "this backend does not report texture memory info: " << test::describe(error);
		}

		EXPECT_TRUE(test::ok(true, error));
	}

	TEST_P(texture_test, KeepsTextureViewAndSamplerHandleDomainsApart)
	{
		static_assert(!std::is_convertible_v<rhi::texture_handle, rhi::texture_view_handle>);
		static_assert(!std::is_convertible_v<rhi::texture_view_handle, rhi::sampler_handle>);

		SUCCEED();
	}

} // namespace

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

#include "__backends/metal_common/conversions.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/string.hpp"

#include <dispatch/dispatch.h>

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTLArgument.hpp>
#include <Metal/MTLDepthStencil.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLLibrary.hpp>
#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>
#include <Metal/MTLRenderPass.hpp>
#include <Metal/MTLRenderPipeline.hpp>
#include <Metal/MTLResource.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>
#include <Metal/MTLVertexDescriptor.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

namespace azo::rhi::metal_common
{

	bool succeed(rhi::error * error) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = {};
		}

		return true;
	}

	bool fail(rhi::error * error, const error_code code, const char * message) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = rhi::error{
				.code	 = code,
				.message = message,
			};
		}

		return false;
	}

	bool metal_wait_for_event(MTL::SharedEvent * event, const std::uint64_t value, const std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		constexpr auto infinite = std::numeric_limits<std::uint64_t>::max();
		const auto timeoutMilliseconds =
			timeoutNanoseconds == infinite ? infinite : (timeoutNanoseconds / 1'000'000) + static_cast<std::uint64_t>(timeoutNanoseconds % 1'000'000 != 0);
		if (!event->waitUntilSignaledValue(value, timeoutMilliseconds))
		{
			return fail(error, error_code::eTimeout, "timeline wait timed out");
		}

		return succeed(error);
	}

	void set_metal_label(MTL::Resource * resource, const c_string debugName) AZO_NOEXCEPT
	{
		if (resource == nullptr || debugName == nullptr)
		{
			return;
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		resource->setLabel(NS::String::string(debugName, NS::UTF8StringEncoding));
	}

	MTL::PixelFormat metal_pixel_format(const rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR8UNorm:					 return MTL::PixelFormatR8Unorm;
		case format::eR8UInt:					 return MTL::PixelFormatR8Uint;
		case format::eR8SInt:					 return MTL::PixelFormatR8Sint;
		case format::eRG8UNorm:					 return MTL::PixelFormatRG8Unorm;
		case format::eRGBA8UNorm:				 return MTL::PixelFormatRGBA8Unorm;
		case format::eRGBA8Srgb:				 return MTL::PixelFormatRGBA8Unorm_sRGB;
		case format::eBGRA8UNorm:				 return MTL::PixelFormatBGRA8Unorm;
		case format::eBGRA8Srgb:				 return MTL::PixelFormatBGRA8Unorm_sRGB;
		case format::eR16UInt:					 return MTL::PixelFormatR16Uint;
		case format::eR16SInt:					 return MTL::PixelFormatR16Sint;
		case format::eR16Float:					 return MTL::PixelFormatR16Float;
		case format::eRG16Float:				 return MTL::PixelFormatRG16Float;
		case format::eRGBA16Float:				 return MTL::PixelFormatRGBA16Float;
		case format::eR11G11B10Float:			 return MTL::PixelFormatRG11B10Float;
		case format::eRGB10A2UNorm:				 return MTL::PixelFormatRGB10A2Unorm;
		case format::eRGB9E5Float:				 return MTL::PixelFormatRGB9E5Float;
		case format::eR32UInt:					 return MTL::PixelFormatR32Uint;
		case format::eR32SInt:					 return MTL::PixelFormatR32Sint;
		case format::eR32Float:					 return MTL::PixelFormatR32Float;
		case format::eRG32Float:				 return MTL::PixelFormatRG32Float;
		case format::eRGBA32Float:				 return MTL::PixelFormatRGBA32Float;
		case format::eD16UNorm:					 return MTL::PixelFormatDepth16Unorm;
		case format::eD24UNormS8UInt:			 return MTL::PixelFormatDepth24Unorm_Stencil8;
		case format::eD32Float:					 return MTL::PixelFormatDepth32Float;
		case format::eD32FloatS8UInt:			 return MTL::PixelFormatDepth32Float_Stencil8;
		case format::eBC1RGBAUNorm:				 return MTL::PixelFormatBC1_RGBA;
		case format::eBC1RGBASrgb:				 return MTL::PixelFormatBC1_RGBA_sRGB;
		case format::eBC3UNorm:					 return MTL::PixelFormatBC3_RGBA;
		case format::eBC3Srgb:					 return MTL::PixelFormatBC3_RGBA_sRGB;
		case format::eBC5UNorm:					 return MTL::PixelFormatBC5_RGUnorm;
		case format::eBC5SNorm:					 return MTL::PixelFormatBC5_RGSnorm;
		case format::eBC7UNorm:					 return MTL::PixelFormatBC7_RGBAUnorm;
		case format::eBC7Srgb:					 return MTL::PixelFormatBC7_RGBAUnorm_sRGB;
		case format::eBC6HUFloat:				 return MTL::PixelFormatBC6H_RGBUfloat;
		case format::eBC6HSFloat:				 return MTL::PixelFormatBC6H_RGBFloat;
		case format::eUndefined:
		case format::eRGB32Float:
		case format::eX8D24UNorm:
		case format::eG8B8R8Biplanar420UNorm:
		case format::eG8B8R8Triplanar420UNorm:
		case format::eG10B10R10Biplanar420UNorm: return MTL::PixelFormatInvalid;
		}

		return MTL::PixelFormatInvalid;
	}

	format_support metal_format_support(MTL::Device * device, const rhi::format format) AZO_NOEXCEPT
	{
		format_support support{ .format = format };
		if (metal_pixel_format(format) == MTL::PixelFormatInvalid)
		{
			return support;
		}

		if (format == format::eD24UNormS8UInt && !device->isDepth24Stencil8PixelFormatSupported())
		{
			return support;
		}

		const bool depth	  = is_depth_format(format);
		const bool compressed = is_compressed_format(format);
		const bool integer	  = is_integer_format(format);

		support.sampled				   = true;
		support.copySrc				   = true;
		support.copyDst				   = true;
		support.linearFiltering		   = !depth && !integer;
		support.storage				   = !depth && !compressed;
		support.colorAttachment		   = !depth && !compressed;
		support.blendable			   = is_blendable_format(format);
		support.depthStencilAttachment = depth;

		return support;
	}

	MTL::VertexFormat metal_vertex_format(const rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR32Float:		return MTL::VertexFormatFloat;
		case format::eRG32Float:	return MTL::VertexFormatFloat2;
		case format::eRGB32Float:	return MTL::VertexFormatFloat3;
		case format::eRGBA32Float:	return MTL::VertexFormatFloat4;
		case format::eRG16Float:	return MTL::VertexFormatHalf2;
		case format::eRGBA16Float:	return MTL::VertexFormatHalf4;
		case format::eRGBA8UNorm:	return MTL::VertexFormatUChar4Normalized;
		case format::eRG8UNorm:		return MTL::VertexFormatUChar2Normalized;
		case format::eR32UInt:		return MTL::VertexFormatUInt;
		case format::eR32SInt:		return MTL::VertexFormatInt;
		case format::eR16Float:		return MTL::VertexFormatHalf;
		case format::eR16UInt:		return MTL::VertexFormatUShort;
		case format::eR16SInt:		return MTL::VertexFormatShort;
		case format::eR8UNorm:		return MTL::VertexFormatUCharNormalized;
		case format::eR8UInt:		return MTL::VertexFormatUChar;
		case format::eR8SInt:		return MTL::VertexFormatChar;
		case format::eBGRA8UNorm:	return MTL::VertexFormatUChar4Normalized_BGRA;
		case format::eRGB10A2UNorm: return MTL::VertexFormatUInt1010102Normalized;
		default:					return MTL::VertexFormatInvalid;
		}
	}

	MTL::ResourceOptions metal_buffer_storage(const memory_usage usage) AZO_NOEXCEPT
	{
		switch (usage)
		{
		case memory_usage::eGpuOnly:
		case memory_usage::eTransient:
		case memory_usage::eReserved:	 return MTL::ResourceStorageModePrivate;
		case memory_usage::eCpuUpload:
		case memory_usage::eCpuReadback:
		case memory_usage::eCpuToGpu:
		case memory_usage::eGpuToCpu:	 return MTL::ResourceStorageModeShared;
		}

		return MTL::ResourceStorageModeShared;
	}

	MTL::StorageMode metal_heap_storage(const heap_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case heap_type::eGpuLocal:
		case heap_type::eTransient:	  return MTL::StorageModePrivate;
		case heap_type::eCpuUpload:
		case heap_type::eCpuReadback: return MTL::StorageModeShared;
		}

		return MTL::StorageModePrivate;
	}

	MTL::ResourceOptions metal_resource_options(const MTL::StorageMode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case MTL::StorageModeShared:	 return MTL::ResourceStorageModeShared;
		case MTL::StorageModeManaged:	 return MTL::ResourceStorageModeManaged;
		case MTL::StorageModePrivate:	 return MTL::ResourceStorageModePrivate;
		case MTL::StorageModeMemoryless: return MTL::ResourceStorageModeMemoryless;
		}

		return MTL::ResourceStorageModeShared;
	}

	MTL::TextureType metal_view_type(const texture_view_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_view_type::eTex1D:		   return MTL::TextureType1D;
		case texture_view_type::eTex1DArray:   return MTL::TextureType1DArray;
		case texture_view_type::eTex2D:		   return MTL::TextureType2D;
		case texture_view_type::eTex2DArray:   return MTL::TextureType2DArray;
		case texture_view_type::eTex3D:		   return MTL::TextureType3D;
		case texture_view_type::eTexCube:	   return MTL::TextureTypeCube;
		case texture_view_type::eTexCubeArray: return MTL::TextureTypeCubeArray;
		}

		return MTL::TextureType2D;
	}

	namespace
	{
		[[nodiscard]] MTL::TextureSwizzle metal_swizzle(const component_swizzle swizzle, const MTL::TextureSwizzle self) AZO_NOEXCEPT
		{
			switch (swizzle)
			{
			case component_swizzle::eIdentity: return self;
			case component_swizzle::eZero:	   return MTL::TextureSwizzleZero;
			case component_swizzle::eOne:	   return MTL::TextureSwizzleOne;
			case component_swizzle::eR:		   return MTL::TextureSwizzleRed;
			case component_swizzle::eG:		   return MTL::TextureSwizzleGreen;
			case component_swizzle::eB:		   return MTL::TextureSwizzleBlue;
			case component_swizzle::eA:		   return MTL::TextureSwizzleAlpha;
			}

			return self;
		}
	} // namespace

	MTL::TextureSwizzleChannels metal_swizzle_channels(const component_mapping mapping) AZO_NOEXCEPT
	{
		return MTL::TextureSwizzleChannels{ metal_swizzle(mapping.r, MTL::TextureSwizzleRed),
			metal_swizzle(mapping.g, MTL::TextureSwizzleGreen),
			metal_swizzle(mapping.b, MTL::TextureSwizzleBlue),
			metal_swizzle(mapping.a, MTL::TextureSwizzleAlpha) };
	}

	MTL::SamplerMinMagFilter metal_min_mag_filter(const filter filter) AZO_NOEXCEPT
	{
		return filter == filter::eLinear ? MTL::SamplerMinMagFilterLinear : MTL::SamplerMinMagFilterNearest;
	}

	MTL::SamplerMipFilter metal_mip_filter(const mipmap_mode mode) AZO_NOEXCEPT
	{
		return mode == mipmap_mode::eLinear ? MTL::SamplerMipFilterLinear : MTL::SamplerMipFilterNearest;
	}

	MTL::SamplerAddressMode metal_address_mode(const address_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case address_mode::eRepeat:			   return MTL::SamplerAddressModeRepeat;
		case address_mode::eMirroredRepeat:	   return MTL::SamplerAddressModeMirrorRepeat;
		case address_mode::eClampToEdge:	   return MTL::SamplerAddressModeClampToEdge;
		case address_mode::eClampToBorder:	   return MTL::SamplerAddressModeClampToBorderColor;
		case address_mode::eMirrorClampToEdge: return MTL::SamplerAddressModeMirrorClampToEdge;
		}

		return MTL::SamplerAddressModeRepeat;
	}

	MTL::CompareFunction metal_compare_function(const compare_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case compare_op::eNever:		  return MTL::CompareFunctionNever;
		case compare_op::eLess:			  return MTL::CompareFunctionLess;
		case compare_op::eEqual:		  return MTL::CompareFunctionEqual;
		case compare_op::eLessOrEqual:	  return MTL::CompareFunctionLessEqual;
		case compare_op::eGreater:		  return MTL::CompareFunctionGreater;
		case compare_op::eNotEqual:		  return MTL::CompareFunctionNotEqual;
		case compare_op::eGreaterOrEqual: return MTL::CompareFunctionGreaterEqual;
		case compare_op::eAlways:		  return MTL::CompareFunctionAlways;
		}

		return MTL::CompareFunctionAlways;
	}

	MTL::SamplerBorderColor metal_border_color(const border_color color) AZO_NOEXCEPT
	{
		switch (color)
		{
		case border_color::eTransparentBlackFloat:
		case border_color::eTransparentBlackInt:   return MTL::SamplerBorderColorTransparentBlack;
		case border_color::eOpaqueBlackFloat:
		case border_color::eOpaqueBlackInt:		   return MTL::SamplerBorderColorOpaqueBlack;
		case border_color::eOpaqueWhiteFloat:
		case border_color::eOpaqueWhiteInt:		   return MTL::SamplerBorderColorOpaqueWhite;
		}

		return MTL::SamplerBorderColorOpaqueBlack;
	}

	NS::SharedPtr<MTL::TextureDescriptor> build_texture_descriptor(const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		const MTL::PixelFormat pixelFormat = metal_pixel_format(desc.format);
		if (pixelFormat == MTL::PixelFormatInvalid)
		{
			fail(error, error_code::eUnsupportedFormat, "texture format is not supported by Metal");
			return {};
		}

		if (desc.width == 0 || desc.height == 0 || desc.depth == 0)
		{
			fail(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
			return {};
		}

		const std::uint32_t volumeDepth = desc.type == texture_type::eTex3D ? desc.depth : 1;
		if (desc.mipLevels > detail_rhi::max_mip_levels(desc.width, desc.height, volumeDepth))
		{
			fail(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
			return {};
		}

		NS::SharedPtr<MTL::TextureDescriptor> descriptor = NS::TransferPtr(MTL::TextureDescriptor::alloc()->init());
		descriptor->setPixelFormat(pixelFormat);
		descriptor->setWidth(desc.width);
		descriptor->setHeight(desc.height);
		descriptor->setDepth(desc.type == texture_type::eTex3D ? desc.depth : 1);
		descriptor->setMipmapLevelCount(desc.mipLevels);
		descriptor->setSampleCount(static_cast<NS::UInteger>(std::to_underlying(desc.samples)));

		const bool array = desc.arrayLayers > 1;
		switch (desc.type)
		{
		case texture_type::eTex1D:
			descriptor->setTextureType(array ? MTL::TextureType1DArray : MTL::TextureType1D);
			descriptor->setArrayLength(desc.arrayLayers);
			break;
		case texture_type::eTex2D:
			if (desc.samples != sample_count::e1)
			{
				descriptor->setTextureType(array ? MTL::TextureType2DMultisampleArray : MTL::TextureType2DMultisample);
			}
			else
			{
				descriptor->setTextureType(array ? MTL::TextureType2DArray : MTL::TextureType2D);
			}

			descriptor->setArrayLength(desc.arrayLayers);
			break;
		case texture_type::eTex3D:
			descriptor->setTextureType(MTL::TextureType3D);
			descriptor->setArrayLength(1);
			break;
		case texture_type::eTexCube:
			descriptor->setTextureType(desc.arrayLayers > 6 ? MTL::TextureTypeCubeArray : MTL::TextureTypeCube);
			descriptor->setArrayLength(desc.arrayLayers > 6 ? desc.arrayLayers / 6 : 1);
			break;
		}

		MTL::TextureUsage usage = MTL::TextureUsageUnknown;
		if (desc.usage.contains(texture_usage::eSampled))
		{
			usage |= MTL::TextureUsageShaderRead;
		}

		if (desc.usage.contains(texture_usage::eStorage))
		{
			usage |= MTL::TextureUsageShaderRead | MTL::TextureUsageShaderWrite;
		}

		if (desc.usage.contains(texture_usage::eColorAttachment) || desc.usage.contains(texture_usage::eDepthStencilAttachment) ||
			desc.usage.contains(texture_usage::eTransientAttachment) || desc.usage.contains(texture_usage::ePresent))
		{
			usage |= MTL::TextureUsageRenderTarget;
		}

		if (desc.allowFormatViews)
		{
			usage |= MTL::TextureUsagePixelFormatView;
		}

		descriptor->setUsage(usage);

		if (desc.usage.contains(texture_usage::eTransientAttachment))
		{
			descriptor->setStorageMode(MTL::StorageModeMemoryless);
		}
		else if (desc.memory == memory_usage::eGpuOnly || desc.memory == memory_usage::eReserved || desc.memory == memory_usage::eTransient)
		{
			descriptor->setStorageMode(MTL::StorageModePrivate);
		}
		else
		{
			descriptor->setStorageMode(MTL::StorageModeShared);
		}

		return descriptor;
	}

	bool view_range_fits_texture(const MTL::Texture * texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		const auto mips = static_cast<std::uint32_t>(texture->mipmapLevelCount());
		if (const char * rule = detail_rhi::view_range_refusal(desc.type, desc.range, mips, texture_slices(texture)); rule != nullptr)
		{
			return fail(error, error_code::eInvalidArgument, rule);
		}

		return true;
	}

	std::uint32_t texture_slices(const MTL::Texture * texture) AZO_NOEXCEPT
	{
		const MTL::TextureType type = texture->textureType();
		const bool cube				= type == MTL::TextureTypeCube || type == MTL::TextureTypeCubeArray;

		return static_cast<std::uint32_t>(texture->arrayLength()) * (cube ? 6u : 1u);
	}

	NS::SharedPtr<MTL::SamplerDescriptor> build_sampler_descriptor(const sampler_desc & desc) AZO_NOEXCEPT
	{
		NS::SharedPtr<MTL::SamplerDescriptor> descriptor = NS::TransferPtr(MTL::SamplerDescriptor::alloc()->init());

		descriptor->setSupportArgumentBuffers(true);
		descriptor->setMinFilter(metal_min_mag_filter(desc.minFilter));
		descriptor->setMagFilter(metal_min_mag_filter(desc.magFilter));
		descriptor->setMipFilter(metal_mip_filter(desc.mipmapMode));
		descriptor->setSAddressMode(metal_address_mode(desc.addressU));
		descriptor->setTAddressMode(metal_address_mode(desc.addressV));
		descriptor->setRAddressMode(metal_address_mode(desc.addressW));
		descriptor->setLodMinClamp(desc.minLod);
		descriptor->setLodMaxClamp(desc.maxLod);
		descriptor->setLodBias(desc.mipLodBias);
		descriptor->setMaxAnisotropy(desc.anisotropyEnable ? static_cast<NS::UInteger>(std::max(1.0f, desc.maxAnisotropy)) : 1);
		if (desc.compareEnable)
		{
			descriptor->setCompareFunction(metal_compare_function(desc.compareOp));
		}

		descriptor->setNormalizedCoordinates(true);
		if (desc.addressU == address_mode::eClampToBorder || desc.addressV == address_mode::eClampToBorder || desc.addressW == address_mode::eClampToBorder)
		{
			descriptor->setBorderColor(metal_border_color(desc.borderColor));
		}

		return descriptor;
	}

	MTL::PrimitiveType metal_primitive_type(const primitive_topology topology) AZO_NOEXCEPT
	{
		switch (topology)
		{
		case primitive_topology::ePointList:	 return MTL::PrimitiveTypePoint;
		case primitive_topology::eLineList:		 return MTL::PrimitiveTypeLine;
		case primitive_topology::eLineStrip:	 return MTL::PrimitiveTypeLineStrip;
		case primitive_topology::eTriangleList:	 return MTL::PrimitiveTypeTriangle;
		case primitive_topology::eTriangleStrip: return MTL::PrimitiveTypeTriangleStrip;
		case primitive_topology::ePatchList:	 return MTL::PrimitiveTypeTriangle;
		}

		return MTL::PrimitiveTypeTriangle;
	}

	MTL::CullMode metal_cull_mode(const cull_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case cull_mode::eNone:	return MTL::CullModeNone;
		case cull_mode::eFront: return MTL::CullModeFront;
		case cull_mode::eBack:	return MTL::CullModeBack;
		}

		return MTL::CullModeBack;
	}

	MTL::Winding metal_winding(const front_face face) AZO_NOEXCEPT
	{
		return face == front_face::eClockwise ? MTL::WindingClockwise : MTL::WindingCounterClockwise;
	}

	MTL::TriangleFillMode metal_fill_mode(const fill_mode mode) AZO_NOEXCEPT
	{
		return mode == fill_mode::eWireframe ? MTL::TriangleFillModeLines : MTL::TriangleFillModeFill;
	}

	MTL::BlendFactor metal_blend_factor(const blend_factor factor) AZO_NOEXCEPT
	{
		switch (factor)
		{
		case blend_factor::eZero:				   return MTL::BlendFactorZero;
		case blend_factor::eOne:				   return MTL::BlendFactorOne;
		case blend_factor::eSrcColor:			   return MTL::BlendFactorSourceColor;
		case blend_factor::eOneMinusSrcColor:	   return MTL::BlendFactorOneMinusSourceColor;
		case blend_factor::eDstColor:			   return MTL::BlendFactorDestinationColor;
		case blend_factor::eOneMinusDstColor:	   return MTL::BlendFactorOneMinusDestinationColor;
		case blend_factor::eSrcAlpha:			   return MTL::BlendFactorSourceAlpha;
		case blend_factor::eOneMinusSrcAlpha:	   return MTL::BlendFactorOneMinusSourceAlpha;
		case blend_factor::eDstAlpha:			   return MTL::BlendFactorDestinationAlpha;
		case blend_factor::eOneMinusDstAlpha:	   return MTL::BlendFactorOneMinusDestinationAlpha;
		case blend_factor::eConstantColor:		   return MTL::BlendFactorBlendColor;
		case blend_factor::eOneMinusConstantColor: return MTL::BlendFactorOneMinusBlendColor;
		case blend_factor::eConstantAlpha:		   return MTL::BlendFactorBlendAlpha;
		case blend_factor::eOneMinusConstantAlpha: return MTL::BlendFactorOneMinusBlendAlpha;
		}

		return MTL::BlendFactorOne;
	}

	MTL::BlendOperation metal_blend_op(const blend_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case blend_op::eAdd:			 return MTL::BlendOperationAdd;
		case blend_op::eSubtract:		 return MTL::BlendOperationSubtract;
		case blend_op::eReverseSubtract: return MTL::BlendOperationReverseSubtract;
		case blend_op::eMin:			 return MTL::BlendOperationMin;
		case blend_op::eMax:			 return MTL::BlendOperationMax;
		}

		return MTL::BlendOperationAdd;
	}

	MTL::ColorWriteMask metal_color_write_mask(const flags<color_write> mask) AZO_NOEXCEPT
	{
		MTL::ColorWriteMask out = MTL::ColorWriteMaskNone;
		if (mask.contains(color_write::eR))
		{
			out |= MTL::ColorWriteMaskRed;
		}

		if (mask.contains(color_write::eG))
		{
			out |= MTL::ColorWriteMaskGreen;
		}

		if (mask.contains(color_write::eB))
		{
			out |= MTL::ColorWriteMaskBlue;
		}

		if (mask.contains(color_write::eA))
		{
			out |= MTL::ColorWriteMaskAlpha;
		}

		return out;
	}

	MTL::LoadAction metal_load_action(const load_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case load_op::eLoad:	 return MTL::LoadActionLoad;
		case load_op::eClear:	 return MTL::LoadActionClear;
		case load_op::eDontCare: return MTL::LoadActionDontCare;
		}

		return MTL::LoadActionLoad;
	}

	MTL::StoreAction metal_store_action(const store_op op) AZO_NOEXCEPT
	{
		return op == store_op::eStore ? MTL::StoreActionStore : MTL::StoreActionDontCare;
	}

	MTL::FunctionType metal_function_type(const shader_stage stage) AZO_NOEXCEPT
	{
		switch (stage)
		{
		case shader_stage::eVertex:	  return MTL::FunctionTypeVertex;
		case shader_stage::eFragment: return MTL::FunctionTypeFragment;
		case shader_stage::eCompute:  return MTL::FunctionTypeKernel;
		default:					  return MTL::FunctionTypeVertex;
		}
	}

	MTL::IndexType metal_index_type(const bool index32) AZO_NOEXCEPT
	{
		return index32 ? MTL::IndexTypeUInt32 : MTL::IndexTypeUInt16;
	}

	namespace
	{
		[[nodiscard]] NS::SharedPtr<MTL::Library> load_library(MTL::Device * device, const shader_binary & shader, rhi::error * error)
		{
AZO_RHI_PROFILE_ZONE("rhi.metalCommon.loadLibrary");
			dispatch_data_t blob = dispatch_data_create(shader.data, shader.size, nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
			if (blob == nullptr)
			{
				fail(error, error_code::eOutOfHostMemory, "could not wrap the shader bytes for Metal");
				return {};
			}

			NS::Error * loadError	  = nullptr;
			MTL::Library * rawLibrary = device->newLibrary(blob, &loadError);
			dispatch_release(blob);

			if (rawLibrary == nullptr)
			{
				fail(error, error_code::eUnsupportedFormat, "the shader bytes are not a Metal library; eBackendNative is a compiled metallib here");
				return {};
			}

			return NS::TransferPtr(rawLibrary);
		}

		[[nodiscard]] NS::SharedPtr<MTL::Library> compile_source(MTL::Device * device, const shader_binary & shader, rhi::error * error)
		{
AZO_RHI_PROFILE_ZONE("rhi.metalCommon.compileSource");
			const azo::string sourceText(static_cast<const char *>(shader.data), shader.size);
			NS::SharedPtr<NS::String> source = NS::TransferPtr(NS::String::alloc()->init(sourceText.c_str(), NS::UTF8StringEncoding));

			NS::Error * compileError  = nullptr;
			MTL::Library * rawLibrary = device->newLibrary(source.get(), nullptr, &compileError);
			if (rawLibrary == nullptr)
			{
				fail(error, error_code::eNativeApiError, "Metal shader compilation failed");
				return {};
			}

			return NS::TransferPtr(rawLibrary);
		}
	} // namespace

	NS::SharedPtr<MTL::Library> metal_compile_library(MTL::Device * device, const shader_binary & shader, rhi::error * error)
	{
AZO_RHI_PROFILE_ZONE("rhi.metalCommon.compileLibrary");
		if (shader.data == nullptr || shader.size == 0)
		{
			fail(error, error_code::eInvalidArgument, "shader binary has no bytes");
			return {};
		}

		if (shader.entryPoint == nullptr || *shader.entryPoint == '\0')
		{
			fail(error, error_code::eInvalidArgument, "Metal selects a shader function by name, so entryPoint cannot be empty");
			return {};
		}

		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		if (shader.format == shader_binary_format::eBackendNative)
		{
			return shader.isSource ? compile_source(device, shader, error) : load_library(device, shader, error);
		}

		fail(error, error_code::eUnsupportedFormat, "the Metal backend takes eBackendNative, which is a compiled metallib or, with isSource, MSL source");

		return {};
	}

	bool metal_refuse_unblendable_attachment(const rhi::format format, rhi::error * error)
	{
		if (is_blendable_format(format))
		{
			return true;
		}

		fail(error, error_code::eInvalidArgument, "a color attachment enables blending on a format Metal cannot blend");

		return false;
	}

	bool metal_refuse_unrenderable_attachment(const rhi::format format, rhi::error * error)
	{
		if (is_color_renderable_format(format))
		{
			return true;
		}

		fail(error, error_code::eInvalidArgument, "a graphics pipeline writes a color attachment in a format Metal cannot render to");

		return false;
	}

	bool metal_refuse_unbuildable_graphics_stage(const shader_stage stage, rhi::error * error)
	{
		if (stage == shader_stage::eVertex || stage == shader_stage::eFragment)
		{
			return true;
		}

		if (stage == shader_stage::eTessellationControl || stage == shader_stage::eTessellationEvaluation)
		{
			fail(error, error_code::eUnsupportedFeature, "Metal tessellates through a compute pre-pass, which this backend does not build");
			return false;
		}

		if (stage == shader_stage::eGeometry)
		{
			fail(error, error_code::eUnsupportedFeature, "Metal has no geometry shader stage");
			return false;
		}

		fail(error, error_code::eInvalidArgument, "a graphics pipeline names a shader stage that is not part of one");

		return false;
	}

	NS::SharedPtr<MTL::Function> compile_function(MTL::Device * device, const shader_binary & shader, rhi::error * error)
	{
AZO_RHI_PROFILE_ZONE("rhi.metalCommon.compileFunction");
		const NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

		NS::SharedPtr<MTL::Library> library = metal_compile_library(device, shader, error);
		if (library.get() == nullptr)
		{
			return {};
		}

		if (shader.stage != shader_stage::eVertex && shader.stage != shader_stage::eFragment && shader.stage != shader_stage::eCompute)
		{
			fail(error, error_code::eUnsupportedFeature, "the shader binary declares a stage this backend has no Metal function type for");
			return {};
		}

		NS::SharedPtr<NS::String> name = NS::TransferPtr(NS::String::alloc()->init(shader.entryPoint, NS::UTF8StringEncoding));

		NS::SharedPtr<MTL::Function> function = NS::TransferPtr(library->newFunction(name.get()));
		if (function.get() == nullptr)
		{
			fail(error, error_code::eInvalidArgument, "the shader library has no function with the name entryPoint gave");
			return {};
		}

		if (function->functionType() != metal_function_type(shader.stage))
		{
			fail(error, error_code::eInvalidArgument, "the named Metal function is not of the stage the shader binary declared");
			return {};
		}

		succeed(error);

		return function;
	}

	MTL::StencilOperation metal_stencil_op(const stencil_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case stencil_op::eKeep:			  return MTL::StencilOperationKeep;
		case stencil_op::eZero:			  return MTL::StencilOperationZero;
		case stencil_op::eReplace:		  return MTL::StencilOperationReplace;
		case stencil_op::eIncrementClamp: return MTL::StencilOperationIncrementClamp;
		case stencil_op::eDecrementClamp: return MTL::StencilOperationDecrementClamp;
		case stencil_op::eInvert:		  return MTL::StencilOperationInvert;
		case stencil_op::eIncrementWrap:  return MTL::StencilOperationIncrementWrap;
		case stencil_op::eDecrementWrap:  return MTL::StencilOperationDecrementWrap;
		}

		return MTL::StencilOperationKeep;
	}

	namespace
	{
		NS::SharedPtr<MTL::StencilDescriptor> build_stencil_face(const stencil_face_desc & face)
		{
			NS::SharedPtr<MTL::StencilDescriptor> stencil = NS::TransferPtr(MTL::StencilDescriptor::alloc()->init());
			stencil->setStencilCompareFunction(metal_compare_function(face.compareOp));
			stencil->setStencilFailureOperation(metal_stencil_op(face.failOp));
			stencil->setDepthFailureOperation(metal_stencil_op(face.depthFailOp));
			stencil->setDepthStencilPassOperation(metal_stencil_op(face.passOp));
			stencil->setReadMask(face.compareMask);
			stencil->setWriteMask(face.writeMask);

			return stencil;
		}
	} // namespace

	NS::SharedPtr<MTL::DepthStencilState> build_depth_stencil_state(MTL::Device * device, const depth_stencil_state_desc & desc)
	{
		if (!desc.depthTestEnable && !desc.stencilTestEnable)
		{
			return {};
		}

		NS::SharedPtr<MTL::DepthStencilDescriptor> descriptor = NS::TransferPtr(MTL::DepthStencilDescriptor::alloc()->init());
		descriptor->setDepthCompareFunction(desc.depthTestEnable ? metal_compare_function(desc.depthCompareOp) : MTL::CompareFunctionAlways);
		descriptor->setDepthWriteEnabled(desc.depthWriteEnable);

		if (desc.stencilTestEnable)
		{
			const NS::SharedPtr<MTL::StencilDescriptor> front = build_stencil_face(desc.front);
			const NS::SharedPtr<MTL::StencilDescriptor> back  = build_stencil_face(desc.back);
			descriptor->setFrontFaceStencil(front.get());
			descriptor->setBackFaceStencil(back.get());
		}

		return NS::TransferPtr(device->newDepthStencilState(descriptor.get()));
	}

} // namespace azo::rhi::metal_common

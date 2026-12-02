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
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/swapchain_bundle.hpp"

#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace azo::rhi::vulkan
{
	[[nodiscard]] vk::BufferUsageFlags map_buffer_usage(flags<buffer_usage> usage) AZO_NOEXCEPT
	{
		vk::BufferUsageFlags out{};
		if (usage.contains(buffer_usage::eCopySrc))
		{
			out |= vk::BufferUsageFlagBits::eTransferSrc;
		}

		if (usage.contains(buffer_usage::eCopyDst))
		{
			out |= vk::BufferUsageFlagBits::eTransferDst;
		}

		if (usage.contains(buffer_usage::eVertex))
		{
			out |= vk::BufferUsageFlagBits::eVertexBuffer;
		}

		if (usage.contains(buffer_usage::eIndex))
		{
			out |= vk::BufferUsageFlagBits::eIndexBuffer;
		}

		if (usage.contains(buffer_usage::eUniform))
		{
			out |= vk::BufferUsageFlagBits::eUniformBuffer;
		}

		if (usage.contains(buffer_usage::eStorage))
		{
			out |= vk::BufferUsageFlagBits::eStorageBuffer;
		}

		if (usage.contains(buffer_usage::eIndirect))
		{
			out |= vk::BufferUsageFlagBits::eIndirectBuffer;
		}

		return out;
	}

	bool vulkan_refuse_ray_tracing_usage(const flags<buffer_usage> usage, const bool supportsRayTracing, rhi::error * error) AZO_NOEXCEPT
	{
		if (supportsRayTracing)
		{
			return true;
		}

		if (usage.contains(buffer_usage::eShaderBindingTable) || usage.contains(buffer_usage::eAccelerationStructureInput) ||
			usage.contains(buffer_usage::eAccelerationStructureStorage))
		{
			return fail(error,
				error_code::eUnsupportedFeature,
				"a shader binding table or acceleration structure buffer needs ray tracing, which this device declines");
		}

		return true;
	}

	[[nodiscard]] VmaMemoryUsage map_memory_usage(memory_usage memory, VmaAllocationCreateFlags & outFlags) AZO_NOEXCEPT
	{
		outFlags = 0;
		switch (memory)
		{
		case memory_usage::eCpuUpload:
		case memory_usage::eCpuToGpu:	 outFlags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT; break;
		case memory_usage::eCpuReadback:
		case memory_usage::eGpuToCpu:	 outFlags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT; break;
		case memory_usage::eGpuOnly:
		case memory_usage::eTransient:
		case memory_usage::eReserved:	 break;
		}

		return VMA_MEMORY_USAGE_AUTO;
	}

	[[nodiscard]] VmaMemoryUsage map_buffer_memory_usage(memory_usage memory, VmaAllocationCreateFlags & outFlags) AZO_NOEXCEPT
	{
		const VmaMemoryUsage usage = map_memory_usage(memory, outFlags);

		// Nested RHI maps reuse the same VMA mapping.
		if (outFlags != 0)
		{
			outFlags |= VMA_ALLOCATION_CREATE_MAPPED_BIT;
		}

		return usage;
	}

	[[nodiscard]] vk::Format map_format(rhi::format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case format::eR8UNorm:					 return vk::Format::eR8Unorm;
		case format::eR8UInt:					 return vk::Format::eR8Uint;
		case format::eR8SInt:					 return vk::Format::eR8Sint;
		case format::eRG8UNorm:					 return vk::Format::eR8G8Unorm;
		case format::eRGBA8UNorm:				 return vk::Format::eR8G8B8A8Unorm;
		case format::eRGBA8Srgb:				 return vk::Format::eR8G8B8A8Srgb;
		case format::eBGRA8UNorm:				 return vk::Format::eB8G8R8A8Unorm;
		case format::eBGRA8Srgb:				 return vk::Format::eB8G8R8A8Srgb;
		case format::eR16UInt:					 return vk::Format::eR16Uint;
		case format::eR16SInt:					 return vk::Format::eR16Sint;
		case format::eR16Float:					 return vk::Format::eR16Sfloat;
		case format::eRG16Float:				 return vk::Format::eR16G16Sfloat;
		case format::eRGBA16Float:				 return vk::Format::eR16G16B16A16Sfloat;
		case format::eR11G11B10Float:			 return vk::Format::eB10G11R11UfloatPack32;
		case format::eRGB10A2UNorm:				 return vk::Format::eA2B10G10R10UnormPack32;
		case format::eRGB9E5Float:				 return vk::Format::eE5B9G9R9UfloatPack32;
		case format::eR32UInt:					 return vk::Format::eR32Uint;
		case format::eR32SInt:					 return vk::Format::eR32Sint;
		case format::eR32Float:					 return vk::Format::eR32Sfloat;
		case format::eRG32Float:				 return vk::Format::eR32G32Sfloat;
		case format::eRGB32Float:				 return vk::Format::eR32G32B32Sfloat;
		case format::eRGBA32Float:				 return vk::Format::eR32G32B32A32Sfloat;
		case format::eD16UNorm:					 return vk::Format::eD16Unorm;
		case format::eD24UNormS8UInt:			 return vk::Format::eD24UnormS8Uint;
		case format::eD32Float:					 return vk::Format::eD32Sfloat;
		case format::eD32FloatS8UInt:			 return vk::Format::eD32SfloatS8Uint;
		case format::eX8D24UNorm:				 return vk::Format::eX8D24UnormPack32;
		case format::eBC1RGBAUNorm:				 return vk::Format::eBc1RgbaUnormBlock;
		case format::eBC1RGBASrgb:				 return vk::Format::eBc1RgbaSrgbBlock;
		case format::eBC3UNorm:					 return vk::Format::eBc3UnormBlock;
		case format::eBC3Srgb:					 return vk::Format::eBc3SrgbBlock;
		case format::eBC5UNorm:					 return vk::Format::eBc5UnormBlock;
		case format::eBC5SNorm:					 return vk::Format::eBc5SnormBlock;
		case format::eBC7UNorm:					 return vk::Format::eBc7UnormBlock;
		case format::eBC7Srgb:					 return vk::Format::eBc7SrgbBlock;
		case format::eBC6HUFloat:				 return vk::Format::eBc6HUfloatBlock;
		case format::eBC6HSFloat:				 return vk::Format::eBc6HSfloatBlock;
		case format::eG8B8R8Biplanar420UNorm:	 return vk::Format::eG8B8R82Plane420Unorm;
		case format::eG8B8R8Triplanar420UNorm:	 return vk::Format::eG8B8R83Plane420Unorm;
		case format::eG10B10R10Biplanar420UNorm: return vk::Format::eG10X6B10X6R10X62Plane420Unorm3Pack16;
		case format::eUndefined:				 return vk::Format::eUndefined;
		}

		return vk::Format::eUndefined;
	}

	[[nodiscard]] vk::ImageUsageFlags map_texture_usage(flags<texture_usage> usage) AZO_NOEXCEPT
	{
		vk::ImageUsageFlags out{};
		if (usage.contains(texture_usage::eCopySrc))
		{
			out |= vk::ImageUsageFlagBits::eTransferSrc;
		}

		if (usage.contains(texture_usage::eCopyDst))
		{
			out |= vk::ImageUsageFlagBits::eTransferDst;
		}

		if (usage.contains(texture_usage::eSampled))
		{
			out |= vk::ImageUsageFlagBits::eSampled;
		}

		if (usage.contains(texture_usage::eStorage))
		{
			out |= vk::ImageUsageFlagBits::eStorage;
		}

		if (usage.contains(texture_usage::eColorAttachment))
		{
			out |= vk::ImageUsageFlagBits::eColorAttachment;
		}

		if (usage.contains(texture_usage::eDepthStencilAttachment))
		{
			out |= vk::ImageUsageFlagBits::eDepthStencilAttachment;
		}

		if (usage.contains(texture_usage::eTransientAttachment))
		{
			out |= vk::ImageUsageFlagBits::eTransientAttachment;
		}

		return out;
	}

	[[nodiscard]] vk::ImageType map_image_type(texture_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_type::eTex1D:	 return vk::ImageType::e1D;
		case texture_type::eTex3D:	 return vk::ImageType::e3D;
		case texture_type::eTex2D:
		case texture_type::eTexCube: return vk::ImageType::e2D;
		}

		return vk::ImageType::e2D;
	}

	[[nodiscard]] vk::SampleCountFlagBits map_sample_count(sample_count samples) AZO_NOEXCEPT
	{
		switch (samples)
		{
		case sample_count::e2:	return vk::SampleCountFlagBits::e2;
		case sample_count::e4:	return vk::SampleCountFlagBits::e4;
		case sample_count::e8:	return vk::SampleCountFlagBits::e8;
		case sample_count::e16: return vk::SampleCountFlagBits::e16;
		case sample_count::e1:	return vk::SampleCountFlagBits::e1;
		}

		return vk::SampleCountFlagBits::e1;
	}

	[[nodiscard]] vk::PresentModeKHR map_present_mode(present_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case present_mode::eMailbox:	 return vk::PresentModeKHR::eMailbox;
		case present_mode::eImmediate:	 return vk::PresentModeKHR::eImmediate;
		case present_mode::eFifo:		 return vk::PresentModeKHR::eFifo;
		case present_mode::eFifoRelaxed: return vk::PresentModeKHR::eFifoRelaxed;
		}

		return vk::PresentModeKHR::eFifo;
	}

	[[nodiscard]] present_mode map_vk_present_mode(vk::PresentModeKHR mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case vk::PresentModeKHR::eMailbox:	   return present_mode::eMailbox;
		case vk::PresentModeKHR::eImmediate:   return present_mode::eImmediate;
		case vk::PresentModeKHR::eFifoRelaxed: return present_mode::eFifoRelaxed;
		default:							   return present_mode::eFifo;
		}
	}

	[[nodiscard]] rhi::format map_vk_format(vk::Format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case vk::Format::eB8G8R8A8Unorm:		  return format::eBGRA8UNorm;
		case vk::Format::eB8G8R8A8Srgb:			  return format::eBGRA8Srgb;
		case vk::Format::eR8G8B8A8Unorm:		  return format::eRGBA8UNorm;
		case vk::Format::eR8G8B8A8Srgb:			  return format::eRGBA8Srgb;
		case vk::Format::eA2B10G10R10UnormPack32: return format::eRGB10A2UNorm;
		case vk::Format::eR16G16B16A16Sfloat:	  return format::eRGBA16Float;
		case vk::Format::eB10G11R11UfloatPack32:  return format::eR11G11B10Float;
		case vk::Format::eE5B9G9R9UfloatPack32:	  return format::eRGB9E5Float;
		case vk::Format::eX8D24UnormPack32:		  return format::eX8D24UNorm;
		case vk::Format::eBc6HUfloatBlock:		  return format::eBC6HUFloat;
		case vk::Format::eBc6HSfloatBlock:		  return format::eBC6HSFloat;
		default:								  return format::eUndefined;
		}
	}

	namespace
	{
		[[nodiscard]] vk::ComponentSwizzle map_component_swizzle(component_swizzle swizzle) AZO_NOEXCEPT
		{
			switch (swizzle)
			{
			case component_swizzle::eIdentity: return vk::ComponentSwizzle::eIdentity;
			case component_swizzle::eZero:	   return vk::ComponentSwizzle::eZero;
			case component_swizzle::eOne:	   return vk::ComponentSwizzle::eOne;
			case component_swizzle::eR:		   return vk::ComponentSwizzle::eR;
			case component_swizzle::eG:		   return vk::ComponentSwizzle::eG;
			case component_swizzle::eB:		   return vk::ComponentSwizzle::eB;
			case component_swizzle::eA:		   return vk::ComponentSwizzle::eA;
			}

			return vk::ComponentSwizzle::eIdentity;
		}
	} // namespace

	vk::ComponentMapping map_component_mapping(const component_mapping mapping) AZO_NOEXCEPT
	{
		return vk::ComponentMapping{
			map_component_swizzle(mapping.r), map_component_swizzle(mapping.g), map_component_swizzle(mapping.b), map_component_swizzle(mapping.a)
		};
	}

	bool query_portability_subset_features(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, portability_subset_features & out) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.vulkan.queryPortabilitySubsetFeatures");
		auto * const physical = static_cast<VkPhysicalDevice>(phys);
		const auto exts		  = enumerate<vk::ExtensionProperties>(
			[&](std::uint32_t * count, vk::ExtensionProperties * values)
			{
				return phys.enumerateDeviceExtensionProperties(nullptr, count, values, dispatch);
			});
		if (exts.result != vk::Result::eSuccess)
		{
			return false;
		}

		const bool portability = std::ranges::any_of(exts.value,
			[](const vk::ExtensionProperties & ep) AZO_NOEXCEPT
			{
				return std::strcmp(std::data(ep.extensionName), "VK_KHR_portability_subset") == 0;
			});
		if (!portability)
		{
			return false;
		}

		out = portability_subset_features{};

		VkPhysicalDeviceFeatures2 features2{};
		features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
		features2.pNext = &out;
		dispatch.vkGetPhysicalDeviceFeatures2(physical, &features2);

		return true;
	}

	[[nodiscard]] bool adapter_supports_view_swizzle(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT
	{
		portability_subset_features portabilityFeatures{};
		if (!query_portability_subset_features(phys, dispatch, portabilityFeatures))
		{
			return true;
		}

		return portabilityFeatures.imageViewFormatSwizzle == VK_TRUE;
	}

	[[nodiscard]] bool adapter_supports_sampler_lod_bias(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT
	{
		portability_subset_features portabilityFeatures{};
		if (!query_portability_subset_features(phys, dispatch, portabilityFeatures))
		{
			return true;
		}

		return portabilityFeatures.samplerMipLodBias == VK_TRUE;
	}

	namespace
	{
		[[nodiscard]] vk::SamplerYcbcrModelConversion map_ycbcr_model(ycbcr_model model) AZO_NOEXCEPT
		{
			switch (model)
			{
			case ycbcr_model::eRgbIdentity:	  return vk::SamplerYcbcrModelConversion::eRgbIdentity;
			case ycbcr_model::eYcbcrIdentity: return vk::SamplerYcbcrModelConversion::eYcbcrIdentity;
			case ycbcr_model::eYcbcr709:	  return vk::SamplerYcbcrModelConversion::eYcbcr709;
			case ycbcr_model::eYcbcr601:	  return vk::SamplerYcbcrModelConversion::eYcbcr601;
			case ycbcr_model::eYcbcr2020:	  return vk::SamplerYcbcrModelConversion::eYcbcr2020;
			}

			return vk::SamplerYcbcrModelConversion::eYcbcr601;
		}

		[[nodiscard]] vk::SamplerYcbcrRange map_ycbcr_range(ycbcr_range range) AZO_NOEXCEPT
		{
			return range == ycbcr_range::eFull ? vk::SamplerYcbcrRange::eItuFull : vk::SamplerYcbcrRange::eItuNarrow;
		}

		[[nodiscard]] vk::ChromaLocation map_chroma_location(chroma_location location) AZO_NOEXCEPT
		{
			return location == chroma_location::eCositedEven ? vk::ChromaLocation::eCositedEven : vk::ChromaLocation::eMidpoint;
		}
	} // namespace

	vk::SamplerYcbcrConversion acquire_ycbcr_conversion(vulkan_device * device, const sampler_ycbcr_conversion_desc & desc, vk::Result & outResult) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.vulkan.acquireYcbcrConversion");
		outResult = vk::Result::eSuccess;

		for (const auto & [cached, conversion] : device->ycbcrConversions)
		{
			if (cached == desc)
			{
				return conversion;
			}
		}

		vk::SamplerYcbcrConversionCreateInfo info{};
		info.format						 = map_format(desc.format);
		info.ycbcrModel					 = map_ycbcr_model(desc.model);
		info.ycbcrRange					 = map_ycbcr_range(desc.range);
		info.components					 = map_component_mapping(desc.components);
		info.xChromaOffset				 = map_chroma_location(desc.xChromaOffset);
		info.yChromaOffset				 = map_chroma_location(desc.yChromaOffset);
		info.chromaFilter				 = map_filter(desc.chromaFilter);
		info.forceExplicitReconstruction = VK_FALSE;

		const auto created = device->device.createSamplerYcbcrConversion(info, nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			outResult = created.result;
			return {};
		}

		if (!detail_rhi::try_push_back(device->ycbcrConversions, std::pair{ desc, created.value }))
		{
			device->device.destroySamplerYcbcrConversion(created.value, nullptr, device->dispatch);
			return {};
		}

		return created.value;
	}

	[[nodiscard]] bool adapter_supports_multi_planar_formats(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT
	{
		VkFormatProperties props{};
		dispatch.vkGetPhysicalDeviceFormatProperties(static_cast<VkPhysicalDevice>(phys), static_cast<VkFormat>(vk::Format::eG8B8R82Plane420Unorm), &props);

		if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) == 0)
		{
			return false;
		}

		portability_subset_features portabilityFeatures{};
		if (!query_portability_subset_features(phys, dispatch, portabilityFeatures))
		{
			return true;
		}

		return portabilityFeatures.imageViewFormatReinterpretation == VK_TRUE;
	}

	[[nodiscard]] bool adapter_supports_feature(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, device_feature feature) AZO_NOEXCEPT
	{
		const vk::PhysicalDeviceFeatures feats = phys.getFeatures(dispatch);
		switch (feature)
		{
		case device_feature::eTimestampQueries:			 return static_cast<bool>(phys.getProperties(dispatch).limits.timestampComputeAndGraphics);
		case device_feature::eSamplerAnisotropy:		 return static_cast<bool>(feats.samplerAnisotropy);
		case device_feature::eIndependentBlend:			 return static_cast<bool>(feats.independentBlend);
		case device_feature::eDepthBounds:				 return static_cast<bool>(feats.depthBounds);
		case device_feature::ePipelineStatisticsQueries: return static_cast<bool>(feats.pipelineStatisticsQuery);
		case device_feature::eMultiDrawIndirect:		 return static_cast<bool>(feats.multiDrawIndirect);
		case device_feature::eDrawIndirectFirstInstance: return static_cast<bool>(feats.drawIndirectFirstInstance);
		case device_feature::eShaderDrawParameters:
		{
			const auto chain = phys.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan11Features>(dispatch);
			return static_cast<bool>(chain.get<vk::PhysicalDeviceVulkan11Features>().shaderDrawParameters);
		}
		case device_feature::eSparseResources:	  return static_cast<bool>(feats.sparseBinding);
		case device_feature::eSparseBuffers:	  return static_cast<bool>(feats.sparseResidencyBuffer);
		case device_feature::eSparseTextures:	  return static_cast<bool>(feats.sparseResidencyImage2D);
		case device_feature::eSparseVolumes:	  return static_cast<bool>(feats.sparseResidencyImage3D);
		case device_feature::eTextureViewSwizzle: return adapter_supports_view_swizzle(phys, dispatch);
		case device_feature::eMultiPlanarFormats: return adapter_supports_multi_planar_formats(phys, dispatch);
		case device_feature::eSamplerYcbcrConversion:
		{
			const auto chain = phys.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan11Features>(dispatch);
			return adapter_supports_multi_planar_formats(phys, dispatch) &&
				   static_cast<bool>(chain.get<vk::PhysicalDeviceVulkan11Features>().samplerYcbcrConversion);
		}
		case device_feature::eTextureCubeArray: return static_cast<bool>(feats.imageCubeArray);
		}

		return false;
	}

	[[nodiscard]] bool adapter_supports_all_features(
		vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, std::span<const device_feature> features) AZO_NOEXCEPT
	{
		return std::ranges::all_of(features,
			[phys, &dispatch](const device_feature feature) AZO_NOEXCEPT
			{
				return adapter_supports_feature(phys, dispatch, feature);
			});
	}

	void enable_feature_bit(vk::PhysicalDeviceFeatures & features, vk::PhysicalDeviceVulkan11Features & features11, device_feature feature) AZO_NOEXCEPT
	{
		switch (feature)
		{
		case device_feature::eShaderDrawParameters:		 features11.shaderDrawParameters = VK_TRUE; break;
		case device_feature::eSamplerAnisotropy:		 features.samplerAnisotropy = VK_TRUE; break;
		case device_feature::eIndependentBlend:			 features.independentBlend = VK_TRUE; break;
		case device_feature::eDepthBounds:				 features.depthBounds = VK_TRUE; break;
		case device_feature::ePipelineStatisticsQueries: features.pipelineStatisticsQuery = VK_TRUE; break;
		case device_feature::eMultiDrawIndirect:		 features.multiDrawIndirect = VK_TRUE; break;
		case device_feature::eDrawIndirectFirstInstance: features.drawIndirectFirstInstance = VK_TRUE; break;
		case device_feature::eSparseResources:			 features.sparseBinding = VK_TRUE; break;
		case device_feature::eSparseBuffers:			 features.sparseResidencyBuffer = VK_TRUE; break;
		case device_feature::eSparseTextures:			 features.sparseResidencyImage2D = VK_TRUE; break;
		case device_feature::eSparseVolumes:			 features.sparseResidencyImage3D = VK_TRUE; break;
		case device_feature::eSamplerYcbcrConversion:	 features11.samplerYcbcrConversion = VK_TRUE; break;
		case device_feature::eTextureCubeArray:			 features.imageCubeArray = VK_TRUE; break;

		case device_feature::eTimestampQueries:
		case device_feature::eTextureViewSwizzle:
		case device_feature::eMultiPlanarFormats: break;
		}
	}

	[[nodiscard]] const char * required_feature_message(device_feature feature) AZO_NOEXCEPT
	{
		switch (feature)
		{
		case device_feature::eTimestampQueries:			 return "no Vulkan adapter supports the required feature: timestamp queries";
		case device_feature::eSamplerAnisotropy:		 return "no Vulkan adapter supports the required feature: sampler anisotropy";
		case device_feature::eIndependentBlend:			 return "no Vulkan adapter supports the required feature: independent blend";
		case device_feature::eDepthBounds:				 return "no Vulkan adapter supports the required feature: depth bounds";
		case device_feature::ePipelineStatisticsQueries: return "no Vulkan adapter supports the required feature: pipeline statistics queries";
		case device_feature::eMultiDrawIndirect:		 return "no Vulkan adapter supports the required feature: multi-draw indirect";
		case device_feature::eDrawIndirectFirstInstance: return "no Vulkan adapter supports the required feature: indirect draw first instance";
		case device_feature::eShaderDrawParameters:		 return "no Vulkan adapter supports the required feature: shader draw parameters";
		case device_feature::eSparseResources:			 return "no Vulkan adapter supports the required feature: sparse resources";
		case device_feature::eSparseBuffers:			 return "no Vulkan adapter supports the required feature: sparse buffers";
		case device_feature::eSparseTextures:			 return "no Vulkan adapter supports the required feature: sparse textures";
		case device_feature::eSparseVolumes:			 return "no Vulkan adapter supports the required feature: sparse volumes";
		case device_feature::eTextureViewSwizzle:		 return "no Vulkan adapter supports the required feature: texture view swizzle";
		case device_feature::eMultiPlanarFormats:		 return "no Vulkan adapter supports the required feature: multi-planar formats";
		case device_feature::eSamplerYcbcrConversion:	 return "no Vulkan adapter supports the required feature: sampler Y'CbCr conversion";
		case device_feature::eTextureCubeArray:			 return "no Vulkan adapter supports the required feature: cube array textures";
		}

		return "no Vulkan adapter supports a required device feature";
	}

	[[nodiscard]] vk::ShaderStageFlags map_shader_stages(flags<shader_stage> stages) AZO_NOEXCEPT
	{
		if (stages.contains(shader_stage::eAll))
		{
			return vk::ShaderStageFlagBits::eAll;
		}

		vk::ShaderStageFlags out{};
		if (stages.contains(shader_stage::eVertex))
		{
			out |= vk::ShaderStageFlagBits::eVertex;
		}

		if (stages.contains(shader_stage::eTessellationControl))
		{
			out |= vk::ShaderStageFlagBits::eTessellationControl;
		}

		if (stages.contains(shader_stage::eTessellationEvaluation))
		{
			out |= vk::ShaderStageFlagBits::eTessellationEvaluation;
		}

		if (stages.contains(shader_stage::eGeometry))
		{
			out |= vk::ShaderStageFlagBits::eGeometry;
		}

		if (stages.contains(shader_stage::eFragment))
		{
			out |= vk::ShaderStageFlagBits::eFragment;
		}

		if (stages.contains(shader_stage::eCompute))
		{
			out |= vk::ShaderStageFlagBits::eCompute;
		}

		if (stages.contains(shader_stage::eAllGraphics))
		{
			out |= vk::ShaderStageFlagBits::eAllGraphics;
		}

		if (stages.contains(shader_stage::eRayGeneration))
		{
			out |= vk::ShaderStageFlagBits::eRaygenKHR;
		}

		if (stages.contains(shader_stage::eAnyHit))
		{
			out |= vk::ShaderStageFlagBits::eAnyHitKHR;
		}

		if (stages.contains(shader_stage::eClosestHit))
		{
			out |= vk::ShaderStageFlagBits::eClosestHitKHR;
		}

		if (stages.contains(shader_stage::eMiss))
		{
			out |= vk::ShaderStageFlagBits::eMissKHR;
		}

		if (stages.contains(shader_stage::eIntersection))
		{
			out |= vk::ShaderStageFlagBits::eIntersectionKHR;
		}

		if (stages.contains(shader_stage::eCallable))
		{
			out |= vk::ShaderStageFlagBits::eCallableKHR;
		}

		if (stages.contains(shader_stage::eAllRayTracing))
		{
			out |= vk::ShaderStageFlagBits::eRaygenKHR | vk::ShaderStageFlagBits::eAnyHitKHR | vk::ShaderStageFlagBits::eClosestHitKHR |
				   vk::ShaderStageFlagBits::eMissKHR | vk::ShaderStageFlagBits::eIntersectionKHR | vk::ShaderStageFlagBits::eCallableKHR;
		}

		return out;
	}

	[[nodiscard]] vk::ShaderStageFlagBits map_shader_stage_bit(shader_stage stage) AZO_NOEXCEPT
	{
		switch (stage)
		{
		case shader_stage::eVertex:					return vk::ShaderStageFlagBits::eVertex;
		case shader_stage::eTessellationControl:	return vk::ShaderStageFlagBits::eTessellationControl;
		case shader_stage::eTessellationEvaluation: return vk::ShaderStageFlagBits::eTessellationEvaluation;
		case shader_stage::eGeometry:				return vk::ShaderStageFlagBits::eGeometry;
		case shader_stage::eFragment:				return vk::ShaderStageFlagBits::eFragment;
		case shader_stage::eCompute:				return vk::ShaderStageFlagBits::eCompute;
		case shader_stage::eRayGeneration:			return vk::ShaderStageFlagBits::eRaygenKHR;
		case shader_stage::eAnyHit:					return vk::ShaderStageFlagBits::eAnyHitKHR;
		case shader_stage::eClosestHit:				return vk::ShaderStageFlagBits::eClosestHitKHR;
		case shader_stage::eMiss:					return vk::ShaderStageFlagBits::eMissKHR;
		case shader_stage::eIntersection:			return vk::ShaderStageFlagBits::eIntersectionKHR;
		case shader_stage::eCallable:				return vk::ShaderStageFlagBits::eCallableKHR;
		default:									return vk::ShaderStageFlagBits::eVertex;
		}
	}

	[[nodiscard]] vk::PrimitiveTopology map_topology(primitive_topology topology) AZO_NOEXCEPT
	{
		switch (topology)
		{
		case primitive_topology::ePointList:	 return vk::PrimitiveTopology::ePointList;
		case primitive_topology::eLineList:		 return vk::PrimitiveTopology::eLineList;
		case primitive_topology::eLineStrip:	 return vk::PrimitiveTopology::eLineStrip;
		case primitive_topology::eTriangleList:	 return vk::PrimitiveTopology::eTriangleList;
		case primitive_topology::eTriangleStrip: return vk::PrimitiveTopology::eTriangleStrip;
		case primitive_topology::ePatchList:	 return vk::PrimitiveTopology::ePatchList;
		}

		return vk::PrimitiveTopology::eTriangleList;
	}

	[[nodiscard]] vk::PolygonMode map_fill_mode(fill_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case fill_mode::eWireframe: return vk::PolygonMode::eLine;
		case fill_mode::eSolid:		return vk::PolygonMode::eFill;
		}

		return vk::PolygonMode::eFill;
	}

	[[nodiscard]] vk::CullModeFlags map_cull_mode(cull_mode mode) AZO_NOEXCEPT
	{
		switch (mode)
		{
		case cull_mode::eFront: return vk::CullModeFlagBits::eFront;
		case cull_mode::eBack:	return vk::CullModeFlagBits::eBack;
		case cull_mode::eNone:	return vk::CullModeFlagBits::eNone;
		}

		return vk::CullModeFlagBits::eNone;
	}

	[[nodiscard]] vk::FrontFace map_front_face(front_face face) AZO_NOEXCEPT
	{
		return face == front_face::eClockwise ? vk::FrontFace::eClockwise : vk::FrontFace::eCounterClockwise;
	}

	[[nodiscard]] vk::CompareOp map_compare_op(compare_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case compare_op::eNever:		  return vk::CompareOp::eNever;
		case compare_op::eLess:			  return vk::CompareOp::eLess;
		case compare_op::eEqual:		  return vk::CompareOp::eEqual;
		case compare_op::eLessOrEqual:	  return vk::CompareOp::eLessOrEqual;
		case compare_op::eGreater:		  return vk::CompareOp::eGreater;
		case compare_op::eNotEqual:		  return vk::CompareOp::eNotEqual;
		case compare_op::eGreaterOrEqual: return vk::CompareOp::eGreaterOrEqual;
		case compare_op::eAlways:		  return vk::CompareOp::eAlways;
		}

		return vk::CompareOp::eAlways;
	}

	[[nodiscard]] vk::StencilOp map_stencil_op(stencil_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case stencil_op::eKeep:			  return vk::StencilOp::eKeep;
		case stencil_op::eZero:			  return vk::StencilOp::eZero;
		case stencil_op::eReplace:		  return vk::StencilOp::eReplace;
		case stencil_op::eIncrementClamp: return vk::StencilOp::eIncrementAndClamp;
		case stencil_op::eDecrementClamp: return vk::StencilOp::eDecrementAndClamp;
		case stencil_op::eInvert:		  return vk::StencilOp::eInvert;
		case stencil_op::eIncrementWrap:  return vk::StencilOp::eIncrementAndWrap;
		case stencil_op::eDecrementWrap:  return vk::StencilOp::eDecrementAndWrap;
		}

		return vk::StencilOp::eKeep;
	}

	[[nodiscard]] vk::StencilOpState map_stencil_face(const stencil_face_desc & face) AZO_NOEXCEPT
	{
		return { map_stencil_op(face.failOp),
			map_stencil_op(face.passOp),
			map_stencil_op(face.depthFailOp),
			map_compare_op(face.compareOp),
			face.compareMask,
			face.writeMask,
			face.reference };
	}

	[[nodiscard]] vk::BlendFactor map_blend_factor(blend_factor factor) AZO_NOEXCEPT
	{
		switch (factor)
		{
		case blend_factor::eZero:				   return vk::BlendFactor::eZero;
		case blend_factor::eOne:				   return vk::BlendFactor::eOne;
		case blend_factor::eSrcColor:			   return vk::BlendFactor::eSrcColor;
		case blend_factor::eOneMinusSrcColor:	   return vk::BlendFactor::eOneMinusSrcColor;
		case blend_factor::eDstColor:			   return vk::BlendFactor::eDstColor;
		case blend_factor::eOneMinusDstColor:	   return vk::BlendFactor::eOneMinusDstColor;
		case blend_factor::eSrcAlpha:			   return vk::BlendFactor::eSrcAlpha;
		case blend_factor::eOneMinusSrcAlpha:	   return vk::BlendFactor::eOneMinusSrcAlpha;
		case blend_factor::eDstAlpha:			   return vk::BlendFactor::eDstAlpha;
		case blend_factor::eOneMinusDstAlpha:	   return vk::BlendFactor::eOneMinusDstAlpha;
		case blend_factor::eConstantColor:		   return vk::BlendFactor::eConstantColor;
		case blend_factor::eOneMinusConstantColor: return vk::BlendFactor::eOneMinusConstantColor;
		case blend_factor::eConstantAlpha:		   return vk::BlendFactor::eConstantAlpha;
		case blend_factor::eOneMinusConstantAlpha: return vk::BlendFactor::eOneMinusConstantAlpha;
		}

		return vk::BlendFactor::eZero;
	}

	[[nodiscard]] vk::BlendOp map_blend_op(blend_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case blend_op::eAdd:			 return vk::BlendOp::eAdd;
		case blend_op::eSubtract:		 return vk::BlendOp::eSubtract;
		case blend_op::eReverseSubtract: return vk::BlendOp::eReverseSubtract;
		case blend_op::eMin:			 return vk::BlendOp::eMin;
		case blend_op::eMax:			 return vk::BlendOp::eMax;
		}

		return vk::BlendOp::eAdd;
	}

	[[nodiscard]] vk::ColorComponentFlags map_color_write_mask(flags<color_write> mask) AZO_NOEXCEPT
	{
		vk::ColorComponentFlags out{};
		if (mask.contains(color_write::eR))
		{
			out |= vk::ColorComponentFlagBits::eR;
		}

		if (mask.contains(color_write::eG))
		{
			out |= vk::ColorComponentFlagBits::eG;
		}

		if (mask.contains(color_write::eB))
		{
			out |= vk::ColorComponentFlagBits::eB;
		}

		if (mask.contains(color_write::eA))
		{
			out |= vk::ColorComponentFlagBits::eA;
		}

		return out;
	}

	[[nodiscard]] azo::vector<vk::DynamicState> map_dynamic_states(flags<dynamic_state> states)
	{
		azo::vector<vk::DynamicState> out;
		out.push_back(vk::DynamicState::eViewport);
		out.push_back(vk::DynamicState::eScissor);

		if (states.contains(dynamic_state::eBlendConstants))
		{
			out.push_back(vk::DynamicState::eBlendConstants);
		}

		if (states.contains(dynamic_state::eStencilReference))
		{
			out.push_back(vk::DynamicState::eStencilReference);
		}

		if (states.contains(dynamic_state::eDepthBias))
		{
			out.push_back(vk::DynamicState::eDepthBias);
		}

		return out;
	}

	[[nodiscard]] bool has_stencil_aspect(rhi::format format) AZO_NOEXCEPT
	{
		return format == format::eD24UNormS8UInt || format == format::eD32FloatS8UInt;
	}

	[[nodiscard]] vk::ImageViewType map_image_view_type(texture_view_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case texture_view_type::eTex1D:		   return vk::ImageViewType::e1D;
		case texture_view_type::eTex1DArray:   return vk::ImageViewType::e1DArray;
		case texture_view_type::eTex2DArray:   return vk::ImageViewType::e2DArray;
		case texture_view_type::eTex3D:		   return vk::ImageViewType::e3D;
		case texture_view_type::eTexCube:	   return vk::ImageViewType::eCube;
		case texture_view_type::eTexCubeArray: return vk::ImageViewType::eCubeArray;
		case texture_view_type::eTex2D:		   return vk::ImageViewType::e2D;
		}

		return vk::ImageViewType::e2D;
	}

	[[nodiscard]] vk::ImageAspectFlags map_aspect(flags<texture_aspect> aspects) AZO_NOEXCEPT
	{
		vk::ImageAspectFlags out{};
		if (aspects.contains(texture_aspect::eColor))
		{
			out |= vk::ImageAspectFlagBits::eColor;
		}

		if (aspects.contains(texture_aspect::eDepth))
		{
			out |= vk::ImageAspectFlagBits::eDepth;
		}

		if (aspects.contains(texture_aspect::eStencil))
		{
			out |= vk::ImageAspectFlagBits::eStencil;
		}

		if (aspects.contains(texture_aspect::ePlane0))
		{
			out |= vk::ImageAspectFlagBits::ePlane0;
		}

		if (aspects.contains(texture_aspect::ePlane1))
		{
			out |= vk::ImageAspectFlagBits::ePlane1;
		}

		if (aspects.contains(texture_aspect::ePlane2))
		{
			out |= vk::ImageAspectFlagBits::ePlane2;
		}

		return out;
	}

	[[nodiscard]] vk::AttachmentLoadOp map_load_op(load_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case load_op::eClear:	 return vk::AttachmentLoadOp::eClear;
		case load_op::eDontCare: return vk::AttachmentLoadOp::eDontCare;
		case load_op::eLoad:	 return vk::AttachmentLoadOp::eLoad;
		}

		return vk::AttachmentLoadOp::eLoad;
	}

	[[nodiscard]] vk::AttachmentStoreOp map_store_op(store_op op) AZO_NOEXCEPT
	{
		switch (op)
		{
		case store_op::eDontCare: return vk::AttachmentStoreOp::eDontCare;
		case store_op::eStore:	  return vk::AttachmentStoreOp::eStore;
		}

		return vk::AttachmentStoreOp::eStore;
	}

	[[nodiscard]] vk::ImageSubresourceRange map_subresource_range(const texture_subresource_range & range) AZO_NOEXCEPT
	{
		return { map_aspect(range.aspects), range.baseMip, range.mipCount, range.baseLayer, range.layerCount };
	}

	[[nodiscard]] vk::ImageAspectFlags aspect_for_view_format(vk::Format format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case vk::Format::eD16Unorm:
		case vk::Format::eX8D24UnormPack32:
		case vk::Format::eD32Sfloat:
		case vk::Format::eD16UnormS8Uint:
		case vk::Format::eD24UnormS8Uint:
		case vk::Format::eD32SfloatS8Uint:	return vk::ImageAspectFlagBits::eDepth;
		case vk::Format::eS8Uint:			return vk::ImageAspectFlagBits::eStencil;
		default:							return vk::ImageAspectFlagBits::eColor;
		}
	}

	[[nodiscard]] adapter_type map_adapter_type(vk::PhysicalDeviceType type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case vk::PhysicalDeviceType::eIntegratedGpu: return adapter_type::eIntegrated;
		case vk::PhysicalDeviceType::eDiscreteGpu:	 return adapter_type::eDiscrete;
		case vk::PhysicalDeviceType::eVirtualGpu:	 return adapter_type::eVirtual;
		case vk::PhysicalDeviceType::eCpu:			 return adapter_type::eCpu;
		default:									 return adapter_type::eUnknown;
		}
	}

	[[nodiscard]] driver_id map_driver_id(const vk::DriverId id) AZO_NOEXCEPT
	{
		return static_cast<driver_id>(static_cast<std::uint32_t>(std::to_underlying(id)));
	}

	void fill_adapter_identity(adapter_info & adapter, const vk::PhysicalDeviceIDProperties & id) AZO_NOEXCEPT
	{
		std::ranges::copy(id.deviceUUID, adapter.deviceUUID.begin());
		std::ranges::copy(id.driverUUID, adapter.driverUUID.begin());

		adapter.deviceLUIDValid = static_cast<bool>(id.deviceLUIDValid);
		if (adapter.deviceLUIDValid)
		{
			std::ranges::copy(id.deviceLUID, adapter.deviceLUID.begin());
		}
	}

} // namespace azo::rhi::vulkan

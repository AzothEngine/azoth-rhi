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

#pragma once

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/__detail/blend_state.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <algorithm>
#include <cstdint>

namespace azo::rhi::detail_rhi
{
	[[nodiscard]] constexpr const char * ungranted_feature_message(const device_feature feature) AZO_NOEXCEPT
	{
		switch (feature)
		{
		case device_feature::eTimestampQueries:
			return "timestamps need device_feature::eTimestampQueries declared, and this device was not granted it (device_caps::supportsTimestampQueries is "
				   "false)";
		case device_feature::eSamplerAnisotropy:
			return "an anisotropic sampler needs device_feature::eSamplerAnisotropy declared, and this device was not granted it "
				   "(device_caps::supportsAnisotropy is false)";
		case device_feature::eIndependentBlend:
			return "color targets that blend differently need device_feature::eIndependentBlend declared, and this device was not granted it "
				   "(device_caps::supportsIndependentBlend is false)";
		case device_feature::eDepthBounds:
			return "a depth bounds test needs device_feature::eDepthBounds declared, and this device was not granted it (device_caps::supportsDepthBounds is "
				   "false)";
		case device_feature::ePipelineStatisticsQueries:
			return "a pipeline statistics pool needs device_feature::ePipelineStatisticsQueries declared, and this device was not granted it "
				   "(device_caps::supportsPipelineStatisticsQueries is false)";
		case device_feature::eMultiDrawIndirect:
			return "multi-draw indirect needs device_feature::eMultiDrawIndirect declared, and this device was not granted it "
				   "(device_caps::supportsMultiDrawIndirect is false)";
		case device_feature::eDrawIndirectFirstInstance:
			return "an indirect draw with a first instance needs device_feature::eDrawIndirectFirstInstance declared, and this device was not granted it "
				   "(device_caps::supportsDrawIndirectFirstInstance is false)";
		case device_feature::eShaderDrawParameters:
			return "shader draw parameters need device_feature::eShaderDrawParameters declared, and this device was not granted it "
				   "(device_caps::supportsShaderDrawParameters is false)";
		case device_feature::eSparseResources:
		case device_feature::eSparseBuffers:
			return "a sparse buffer needs device_feature::eSparseBuffers declared, and this device was not granted it (device_caps::sparseTier is below "
				   "eBuffers)";
		case device_feature::eSparseTextures:
			return "a sparse texture needs device_feature::eSparseTextures declared, and this device was not granted it "
				   "(device_caps::sparseTier is below eResidentTextures)";
		case device_feature::eSparseVolumes:
			return "a sparse 3D texture needs device_feature::eSparseVolumes declared, and this device was not granted it "
				   "(device_caps::sparseTier is below eResidentVolumes)";
		case device_feature::eTextureViewSwizzle:
			return "a swizzled texture view needs device_feature::eTextureViewSwizzle declared, and this device was not granted it "
				   "(device_caps::supportsTextureViewSwizzle is false)";
		case device_feature::eMultiPlanarFormats:
			return "a multi-planar format needs device_feature::eMultiPlanarFormats declared, and this device was not granted it "
				   "(device_caps::supportsMultiPlanarFormats is false)";
		case device_feature::eSamplerYcbcrConversion:
			return "a Y'CbCr conversion needs device_feature::eSamplerYcbcrConversion declared, and this device was not granted it "
				   "(device_caps::supportsSamplerYcbcrConversion is false)";
		case device_feature::eTextureCubeArray:
			return "a cube array view needs device_feature::eTextureCubeArray declared, and this device was not granted it "
				   "(device_caps::supportsCubeArrays is false)";
		}

		return "this request needs an optional feature this device was not granted";
	}

	[[nodiscard]] inline bool refuse(rhi::error * error, const error_code code, const char * message) AZO_NOEXCEPT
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

	[[nodiscard]] inline bool grants(
		const device_caps & caps, const device_feature feature, rhi::error * error, const error_code code = error_code::eUnsupportedFeature) AZO_NOEXCEPT
	{
		return caps.supports(feature) || refuse(error, code, ungranted_feature_message(feature));
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return !desc.allowSparseBinding || grants(caps, device_feature::eSparseBuffers, error);
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (is_multi_planar_format(desc.format) && !grants(caps, device_feature::eMultiPlanarFormats, error, error_code::eUnsupportedFormat))
		{
			return false;
		}

		// Vulkan requires sparseResidencyImage3D for 3D images of any depth.
		return !desc.allowSparseBinding ||
			   grants(caps, desc.type == texture_type::eTex3D ? device_feature::eSparseVolumes : device_feature::eSparseTextures, error);
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!desc.swizzle.is_identity() && !grants(caps, device_feature::eTextureViewSwizzle, error))
		{
			return false;
		}

		if (desc.type == texture_view_type::eTexCubeArray && !grants(caps, device_feature::eTextureCubeArray, error))
		{
			return false;
		}

		return desc.ycbcrConversion == nullptr || grants(caps, device_feature::eSamplerYcbcrConversion, error);
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (desc.anisotropyEnable && !grants(caps, device_feature::eSamplerAnisotropy, error))
		{
			return false;
		}

		return desc.ycbcrConversion == nullptr || grants(caps, device_feature::eSamplerYcbcrConversion, error);
	}

	[[nodiscard]] constexpr bool blends_alike(const color_blend_attachment_desc & lhs, const color_blend_attachment_desc & rhs) AZO_NOEXCEPT
	{
		return lhs.blendEnable == rhs.blendEnable && lhs.srcColorBlendFactor == rhs.srcColorBlendFactor && lhs.dstColorBlendFactor == rhs.dstColorBlendFactor &&
			   lhs.colorBlendOp == rhs.colorBlendOp && lhs.srcAlphaBlendFactor == rhs.srcAlphaBlendFactor &&
			   lhs.dstAlphaBlendFactor == rhs.dstAlphaBlendFactor && lhs.alphaBlendOp == rhs.alphaBlendOp && lhs.colorWriteMask == rhs.colorWriteMask;
	}

	[[nodiscard]] constexpr bool blends_independently(const graphics_pipeline_desc & desc) AZO_NOEXCEPT
	{
		const std::uint32_t targets				= std::min<std::uint32_t>(desc.renderTarget.colorFormatCount, desc.renderTarget.colorFormats.size());
		const color_blend_attachment_desc first = blend_attachment_for(desc.blend, 0);
		for (std::uint32_t slot = 1; slot < targets; ++slot)
		{
			if (!blends_alike(blend_attachment_for(desc.blend, slot), first))
			{
				return true;
			}
		}

		return false;
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (desc.depthStencil.depthBoundsTestEnable && !grants(caps, device_feature::eDepthBounds, error))
		{
			return false;
		}

		return !blends_independently(desc) || grants(caps, device_feature::eIndependentBlend, error);
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		switch (desc.type)
		{
		case query_type::eTimestamp:		  return grants(caps, device_feature::eTimestampQueries, error);
		case query_type::ePipelineStatistics: return grants(caps, device_feature::ePipelineStatisticsQueries, error);
		case query_type::eOcclusion:		  return true;
		}

		return true;
	}

	[[nodiscard]] inline bool grants(const device_caps & caps, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return desc.timestamps == nullptr || grants(caps, device_feature::eTimestampQueries, error);
	}

	[[nodiscard]] inline bool grants_calibration(const device_caps & caps, rhi::error * error) AZO_NOEXCEPT
	{
		if (!grants(caps, device_feature::eTimestampQueries, error))
		{
			return false;
		}

		return caps.supportsTimestampCalibration ||
			   refuse(error,
				   error_code::eUnsupportedFeature,
				   "this device cannot correlate its GPU clock with the host's (device_caps::supportsTimestampCalibration is false)");
	}

	[[nodiscard]] inline format_support granted_format_support(const device_caps & caps, const format_support & support) AZO_NOEXCEPT
	{
		if (is_multi_planar_format(support.format) && !caps.supportsMultiPlanarFormats)
		{
			return format_support{ .format = support.format };
		}

		return support;
	}
} // namespace azo::rhi::detail_rhi

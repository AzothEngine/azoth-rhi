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

#include "azoth/rhi/backend/__detail/table_validation.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/host/allocator.hpp"

#include <memory>
#include <new>

namespace azo::rhi::detail_rhi
{
	const char * missing_required_feature_message(const device_feature feature) AZO_NOEXCEPT
	{
		switch (feature)
		{
		case device_feature::eTimestampQueries:			 return "this device cannot provide a required feature: timestamp queries";
		case device_feature::eSamplerAnisotropy:		 return "this device cannot provide a required feature: sampler anisotropy";
		case device_feature::eIndependentBlend:			 return "this device cannot provide a required feature: independent blend";
		case device_feature::eDepthBounds:				 return "this device cannot provide a required feature: depth bounds";
		case device_feature::ePipelineStatisticsQueries: return "this device cannot provide a required feature: pipeline statistics queries";
		case device_feature::eMultiDrawIndirect:		 return "this device cannot provide a required feature: multi-draw indirect";
		case device_feature::eDrawIndirectFirstInstance: return "this device cannot provide a required feature: indirect draw first instance";
		case device_feature::eShaderDrawParameters:		 return "this device cannot provide a required feature: shader draw parameters";
		case device_feature::eSparseResources:			 return "this device cannot provide a required feature: sparse resources";
		case device_feature::eSparseBuffers:			 return "this device cannot provide a required feature: sparse buffers";
		case device_feature::eSparseTextures:			 return "this device cannot provide a required feature: sparse textures";
		case device_feature::eSparseVolumes:			 return "this device cannot provide a required feature: sparse volumes";
		case device_feature::eTextureViewSwizzle:		 return "this device cannot provide a required feature: texture view swizzle";
		case device_feature::eMultiPlanarFormats:		 return "this device cannot provide a required feature: multi-planar formats";
		case device_feature::eSamplerYcbcrConversion:	 return "this device cannot provide a required feature: sampler Y'CbCr conversion";
		case device_feature::eTextureCubeArray:			 return "this device cannot provide a required feature: cube array textures";
		}

		return "this device cannot provide a required feature";
	}

	backend_block_set * resolve_device_blocks(void *& deviceImpl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (checked_block<core_device_api>(deviceImpl, error) == nullptr || !declinable_device_blocks::complete(deviceImpl, error))
		{
			return nullptr;
		}

		deviceImpl = validation::wrap_device(deviceImpl, desc);

		std::unique_ptr<backend_block_set> blocks{ new (std::nothrow) backend_block_set(deviceImpl, desc) };
		if (blocks == nullptr)
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eOutOfHostMemory,
					.message = "the host allocator refused the storage a device's resolved blocks need",
				};
			}

			return nullptr;
		}

		for (const device_feature feature : desc.requiredFeatures)
		{
			if (blocks->caps().supports(feature))
			{
				continue;
			}

			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = missing_required_feature_message(feature),
				};
			}

			return nullptr;
		}

		if (blocks->allocator() != nullptr && blocks->device().placedMemory == nullptr)
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "a device memory allocator was installed on a backend that publishes no placed memory support",
				};
			}

			return nullptr;
		}

		return blocks.release();
	}

	void release_device_blocks(backend_block_set * blocks) AZO_NOEXCEPT
	{
		delete blocks;
	}

	void release_undrivable_device(void * deviceImpl) AZO_NOEXCEPT
	{
		if (const auto * partial = query_block<core_device_api>(deviceImpl); partial != nullptr && partial->destroyDevice != nullptr)
		{
			const lifetime_lock lifetime;
			partial->destroyDevice(deviceImpl);
		}
	}
} // namespace azo::rhi::detail_rhi

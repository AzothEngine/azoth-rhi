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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"

#include <vulkan/vulkan.hpp>

namespace azo::rhi::vulkan
{

	[[nodiscard]] constexpr vk::PipelineStageFlags2 map_stages(const flags<stage> stages) AZO_NOEXCEPT
	{
		vk::PipelineStageFlags2 out{};

		if (stages.contains(stage::eIndirectFetch))
		{
			out |= vk::PipelineStageFlagBits2::eDrawIndirect;
		}

		if (stages.contains(stage::eVertexWork))
		{
			out |= vk::PipelineStageFlagBits2::eVertexInput | vk::PipelineStageFlagBits2::ePreRasterizationShaders;
		}

		if (stages.contains(stage::eFragmentShading))
		{
			out |= vk::PipelineStageFlagBits2::eFragmentShader;
		}

		if (stages.contains(stage::eDepthStencil))
		{
			out |= vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests;
		}

		if (stages.contains(stage::eColorOutput))
		{
			out |= vk::PipelineStageFlagBits2::eColorAttachmentOutput;
		}

		if (stages.contains(stage::eCompute))
		{
			out |= vk::PipelineStageFlagBits2::eComputeShader;
		}

		if (stages.contains(stage::eCopy))
		{
			out |= vk::PipelineStageFlagBits2::eCopy | vk::PipelineStageFlagBits2::eBlit | vk::PipelineStageFlagBits2::eClear;
		}

		if (stages.contains(stage::eResolve))
		{
			out |= vk::PipelineStageFlagBits2::eResolve;
		}

		if (stages.contains(stage::eHost))
		{
			out |= vk::PipelineStageFlagBits2::eHost;
		}

		if (stages.contains(stage::eRayTracing))
		{
			out |= vk::PipelineStageFlagBits2::eRayTracingShaderKHR;
		}

		if (stages.contains(stage::eAccelBuild))
		{
			out |= vk::PipelineStageFlagBits2::eAccelerationStructureBuildKHR;
		}

		if (stages.contains(stage::eAllGraphics))
		{
			out |= vk::PipelineStageFlagBits2::eAllGraphics;
		}

		if (stages.contains(stage::eAllCommands))
		{
			out |= vk::PipelineStageFlagBits2::eAllCommands;
		}

		return out;
	}

	[[nodiscard]] constexpr vk::AccessFlags2 map_barrier_access(const flags<resource_use> use) AZO_NOEXCEPT
	{
		vk::AccessFlags2 out{};

		if (use.contains(resource_use::eIndirectArgs))
		{
			out |= vk::AccessFlagBits2::eIndirectCommandRead;
		}

		if (use.contains(resource_use::eVertexBuffer))
		{
			out |= vk::AccessFlagBits2::eVertexAttributeRead;
		}

		if (use.contains(resource_use::eIndexBuffer))
		{
			out |= vk::AccessFlagBits2::eIndexRead;
		}

		if (use.contains(resource_use::eUniformRead))
		{
			out |= vk::AccessFlagBits2::eUniformRead;
		}

		if (use.contains(resource_use::eSampledRead) || use.contains(resource_use::eStorageRead))
		{
			out |= vk::AccessFlagBits2::eShaderRead;
		}

		if (use.contains(resource_use::eStorageWrite))
		{
			out |= vk::AccessFlagBits2::eShaderWrite;
		}

		if (use.contains(resource_use::eColorTarget))
		{
			out |= vk::AccessFlagBits2::eColorAttachmentWrite;
		}

		if (use.contains(resource_use::eDepthStencilTarget))
		{
			out |= vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite;
		}

		if (use.contains(resource_use::eDepthStencilRead))
		{
			out |= vk::AccessFlagBits2::eDepthStencilAttachmentRead;
		}

		if (use.contains(resource_use::eCopySrc) || use.contains(resource_use::eResolveSrc))
		{
			out |= vk::AccessFlagBits2::eTransferRead;
		}

		if (use.contains(resource_use::eCopyDst) || use.contains(resource_use::eResolveDst))
		{
			out |= vk::AccessFlagBits2::eTransferWrite;
		}

		if (use.contains(resource_use::eHostRead))
		{
			out |= vk::AccessFlagBits2::eHostRead;
		}

		if (use.contains(resource_use::eHostWrite))
		{
			out |= vk::AccessFlagBits2::eHostWrite;
		}

		if (use.contains(resource_use::eAccelBuildInput))
		{
			out |= vk::AccessFlagBits2::eShaderRead;
		}

		if (use.contains(resource_use::eAccelRead))
		{
			out |= vk::AccessFlagBits2::eAccelerationStructureReadKHR;
		}

		if (use.contains(resource_use::eAccelWrite))
		{
			out |= vk::AccessFlagBits2::eAccelerationStructureWriteKHR;
		}

		if (use.contains(resource_use::eAccelBuildScratch))
		{
			out |= vk::AccessFlagBits2::eAccelerationStructureReadKHR | vk::AccessFlagBits2::eAccelerationStructureWriteKHR;
		}

		return out;
	}

	[[nodiscard]] constexpr vk::PipelineStageFlags2 derive_barrier_stages(const flags<resource_use> use) AZO_NOEXCEPT
	{
		vk::PipelineStageFlags2 out{};

		if (use.contains(resource_use::eIndirectArgs))
		{
			out |= vk::PipelineStageFlagBits2::eDrawIndirect;
		}

		if (use.contains(resource_use::eVertexBuffer) || use.contains(resource_use::eIndexBuffer))
		{
			out |= vk::PipelineStageFlagBits2::eVertexInput;
		}

		if (use.contains(resource_use::eUniformRead) || use.contains(resource_use::eSampledRead) || use.contains(resource_use::eStorageRead) ||
			use.contains(resource_use::eStorageWrite))
		{
			out |= vk::PipelineStageFlagBits2::eAllCommands;
		}

		if (use.contains(resource_use::eColorTarget))
		{
			out |= vk::PipelineStageFlagBits2::eColorAttachmentOutput;
		}

		if (use.contains(resource_use::eDepthStencilTarget) || use.contains(resource_use::eDepthStencilRead))
		{
			out |= vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests;
		}

		if (use.contains(resource_use::eCopySrc) || use.contains(resource_use::eCopyDst))
		{
			out |= vk::PipelineStageFlagBits2::eCopy | vk::PipelineStageFlagBits2::eBlit | vk::PipelineStageFlagBits2::eClear;
		}

		if (use.contains(resource_use::eResolveSrc) || use.contains(resource_use::eResolveDst))
		{
			out |= vk::PipelineStageFlagBits2::eResolve;
		}

		if (use.contains(resource_use::eHostRead) || use.contains(resource_use::eHostWrite))
		{
			out |= vk::PipelineStageFlagBits2::eHost;
		}

		if (use.contains(resource_use::eAccelBuildInput) || use.contains(resource_use::eAccelWrite) || use.contains(resource_use::eAccelBuildScratch))
		{
			out |= vk::PipelineStageFlagBits2::eAccelerationStructureBuildKHR;
		}

		if (use.contains(resource_use::eAccelRead))
		{
			out |= vk::PipelineStageFlagBits2::eAccelerationStructureBuildKHR | vk::PipelineStageFlagBits2::eRayTracingShaderKHR;
		}

		return out ? out : vk::PipelineStageFlags2(vk::PipelineStageFlagBits2::eAllCommands);
	}

	[[nodiscard]] constexpr vk::PipelineStageFlags2 map_barrier_stages(const flags<stage> stages, const flags<resource_use> use) AZO_NOEXCEPT
	{
		if (!stages.empty())
		{
			return map_stages(stages);
		}

		return map_barrier_access(use) ? derive_barrier_stages(use) : vk::PipelineStageFlags2{};
	}

	[[nodiscard]] constexpr vk::PipelineStageFlagBits2 timestamp_stage(const flags<stage> stage) AZO_NOEXCEPT
	{
		if (stage.contains(stage::eIndirectFetch))
		{
			return vk::PipelineStageFlagBits2::eDrawIndirect;
		}

		if (stage.contains(stage::eVertexWork))
		{
			return vk::PipelineStageFlagBits2::eVertexShader;
		}

		if (stage.contains(stage::eFragmentShading))
		{
			return vk::PipelineStageFlagBits2::eFragmentShader;
		}

		if (stage.contains(stage::eDepthStencil))
		{
			return vk::PipelineStageFlagBits2::eLateFragmentTests;
		}

		if (stage.contains(stage::eColorOutput))
		{
			return vk::PipelineStageFlagBits2::eColorAttachmentOutput;
		}

		if (stage.contains(stage::eCompute))
		{
			return vk::PipelineStageFlagBits2::eComputeShader;
		}

		if (stage.contains(stage::eCopy))
		{
			return vk::PipelineStageFlagBits2::eAllTransfer;
		}

		if (stage.contains(stage::eResolve))
		{
			return vk::PipelineStageFlagBits2::eResolve;
		}

		if (stage.contains(stage::eHost))
		{
			return vk::PipelineStageFlagBits2::eHost;
		}

		if (stage.contains(stage::eRayTracing))
		{
			return vk::PipelineStageFlagBits2::eRayTracingShaderKHR;
		}

		if (stage.contains(stage::eAccelBuild))
		{
			return vk::PipelineStageFlagBits2::eAccelerationStructureBuildKHR;
		}

		if (stage.contains(stage::eAllGraphics))
		{
			return vk::PipelineStageFlagBits2::eAllGraphics;
		}

		return vk::PipelineStageFlagBits2::eAllCommands;
	}

	static_assert(map_stages(stage::eVertexWork) == (vk::PipelineStageFlagBits2::eVertexInput | vk::PipelineStageFlagBits2::ePreRasterizationShaders),
		"vertex work covers vertex input and every supported pre-rasterization shader stage");

	static_assert(
		!(map_stages(stage::eVertexWork) & (vk::PipelineStageFlagBits2::eTessellationControlShader | vk::PipelineStageFlagBits2::eTessellationEvaluationShader |
											   vk::PipelineStageFlagBits2::eGeometryShader)),
		"vertex work must remain valid when optional tessellation and geometry features are disabled");

	static_assert(map_stages(stage::eCopy) == (vk::PipelineStageFlagBits2::eCopy | vk::PipelineStageFlagBits2::eBlit | vk::PipelineStageFlagBits2::eClear),
		"a copy stage names the copy, blit and clear bits, since none implies the others");

	static_assert(map_stages(stage::eDepthStencil) == (vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests),
		"depth testing covers both fragment test stages");

	static_assert(!map_stages(flags<stage>()), "an empty stage set stays empty so map_barrier_stages derives from the use");

	static_assert(map_barrier_access(resource_use::eDepthStencilTarget) ==
					  (vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite),
		"a depth target is both read and written");

	static_assert(map_barrier_access(resource_use::eAccelBuildInput) == vk::AccessFlagBits2::eShaderRead, "build inputs are read with SHADER_READ");

	static_assert(map_barrier_access(resource_use::eAccelRead) == vk::AccessFlagBits2::eAccelerationStructureReadKHR &&
					  map_barrier_access(resource_use::eAccelWrite) == vk::AccessFlagBits2::eAccelerationStructureWriteKHR,
		"reading and building a structure use the structure access bits");

	static_assert(map_barrier_access(resource_use::eAccelBuildScratch) ==
					  (vk::AccessFlagBits2::eAccelerationStructureReadKHR | vk::AccessFlagBits2::eAccelerationStructureWriteKHR),
		"a build scratch needs both structure access bits");

	static_assert(map_barrier_stages(flags<stage>(), resource_use::eAccelBuildScratch) == vk::PipelineStageFlagBits2::eAccelerationStructureBuildKHR,
		"a build scratch uses the build stage");

	static_assert(map_barrier_access(flags<resource_use>(resource_use::eCopySrc) | resource_use::eResolveSrc) == vk::AccessFlagBits2::eTransferRead,
		"Vulkan has no resolve access, so a resolve uses the transfer accesses");

	static_assert(!map_barrier_access(resource_use::eDiscard) && !map_barrier_access(resource_use::ePresent), "discard and present have no access");

	static_assert(map_barrier_stages(flags<stage>(), resource_use::eColorTarget) == vk::PipelineStageFlagBits2::eColorAttachmentOutput,
		"a use with no stage must derive one, since an access mask with an empty stage mask is invalid under synchronization2");

	static_assert(map_barrier_stages(stage::eCompute, resource_use::eColorTarget) == vk::PipelineStageFlagBits2::eComputeShader,
		"an explicit stage set is kept as written");

	static_assert(!map_barrier_stages(flags<stage>(), flags<resource_use>()) && !map_barrier_stages(flags<stage>(), resource_use::ePresent),
		"an empty state and a present state both derive no stage");

	static_assert(map_barrier_stages(flags<stage>(), resource_use::eSampledRead) == vk::PipelineStageFlagBits2::eAllCommands,
		"a shader read with no stage derives every stage");

	static_assert(is_one_timestamp_stage(flags<stage>()) && is_one_timestamp_stage(stage::eCompute) &&
					  !is_one_timestamp_stage(flags<stage>(stage::eCompute) | stage::eCopy),
		"a timestamp names one point in the pipeline, so a mask carrying two is refused");

	static_assert(timestamp_stage(stage::eCopy) == vk::PipelineStageFlagBits2::eAllTransfer,
		"a timestamp may carry one stage bit, and ALL_TRANSFER covers copy, blit and clear");

	static_assert(timestamp_stage(stage::eDepthStencil) == vk::PipelineStageFlagBits2::eLateFragmentTests,
		"a depth timestamp uses the late fragment tests, after all depth work");

	static_assert(timestamp_stage(flags<stage>()) == vk::PipelineStageFlagBits2::eAllCommands, "an unset stage means after everything");

} // namespace azo::rhi::vulkan

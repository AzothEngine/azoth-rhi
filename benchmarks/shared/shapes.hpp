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

#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>

namespace bench
{

	constexpr std::uint32_t TargetExtent = 64;

	constexpr std::uint32_t PushConstantBytes = 64;

	constexpr std::uint64_t ScratchBufferBytes = 1024;

	constexpr std::string_view MetalSource = R"(
#include <metal_stdlib>
using namespace metal;

struct VertexOut
{
	float4 position [[position]];
};

vertex VertexOut vertexMain(uint id [[vertex_id]])
{
	return VertexOut{ float4(0.0, 0.0, 0.0, 1.0) };
}

fragment float4 fragmentMain(VertexOut fragment_in [[stage_in]])
{
	return float4(1.0, 1.0, 1.0, 1.0);
}
)";

	enum class kind : std::uint8_t
	{
		eSetViewport,
		eSetScissor,
		ePushConstants,
		eBindDescriptorSet,
		eSetGraphicsPipeline,
		eDraw,
		eDrawIndexed,
		eBarrier,
	};

	constexpr azo::array Kinds
	{
		bench::kind::eSetViewport,
		bench::kind::eSetScissor,
		bench::kind::ePushConstants,
		bench::kind::eBindDescriptorSet,
		bench::kind::eSetGraphicsPipeline,
		bench::kind::eDraw,
		bench::kind::eDrawIndexed,
		bench::kind::eBarrier,
	};

	[[nodiscard]] constexpr std::string_view kind_name(const bench::kind kind)
	{
		switch (kind)
		{
		case bench::kind::eSetViewport:			return "SetViewport";
		case bench::kind::eSetScissor:			return "SetScissor";
		case bench::kind::ePushConstants:		return "PushConstants";
		case bench::kind::eBindDescriptorSet:	return "BindDescriptorSet";
		case bench::kind::eSetGraphicsPipeline: return "SetGraphicsPipeline";
		case bench::kind::eDraw:				return "Draw";
		case bench::kind::eDrawIndexed:			return "DrawIndexed";
		case bench::kind::eBarrier:				return "Barriers";
		}

		return "unknown";
	}

	[[nodiscard]] constexpr bool needs_pipeline(const bench::kind kind)
	{
		return kind == bench::kind::eSetGraphicsPipeline || kind == bench::kind::eDraw || kind == bench::kind::eDrawIndexed;
	}

	[[nodiscard]] constexpr bool needs_rendering_scope(const bench::kind kind)
	{
		return kind != bench::kind::eBarrier;
	}

	struct workload final
	{
		azo::rhi::viewport viewport
		{
			.width	= static_cast<float>(TargetExtent),
			.height = static_cast<float>(TargetExtent),
		};
		azo::rhi::rect_2d scissor
		{
			.width	= TargetExtent,
			.height = TargetExtent,
		};
		azo::array<std::uint32_t, PushConstantBytes / sizeof(std::uint32_t)> pushConstants{};

		azo::rhi::texture_handle target{};
		azo::rhi::buffer_handle scratch{};
		azo::rhi::pipeline_layout_handle layout{};
		azo::rhi::descriptor_set_handle set{};
		azo::rhi::graphics_pipeline_handle pipeline{};

		azo::array<azo::rhi::texture_barrier, 1> holdBarrier{};
	};

} // namespace bench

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

#include "dispatch/indirect.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/descriptors.hpp"

#include <cstdint> // NOLINT
#include <span>

namespace rhi = azo::rhi;

namespace bench
{

	namespace
	{

		bool indirect_set_graphics_pipeline(
			[[maybe_unused]] void * impl, [[maybe_unused]] rhi::graphics_pipeline_handle pipeline, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_bind_descriptor_set([[maybe_unused]] void * impl, [[maybe_unused]] rhi::pipeline_layout_handle layout,
			[[maybe_unused]] std::uint32_t setIndex, [[maybe_unused]] rhi::descriptor_set_handle set,
			[[maybe_unused]] std::span<const rhi::dynamic_descriptor_offset> dynamicOffsets, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_push_constants([[maybe_unused]] void * impl, [[maybe_unused]] rhi::pipeline_layout_handle layout,
			[[maybe_unused]] rhi::flags<rhi::shader_stage> stages, [[maybe_unused]] std::uint32_t offset, [[maybe_unused]] std::uint32_t size,
			[[maybe_unused]] const void * data, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_set_viewport([[maybe_unused]] void * impl, [[maybe_unused]] const rhi::viewport & viewport, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_set_scissor([[maybe_unused]] void * impl, [[maybe_unused]] const rhi::rect_2d & scissor, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_draw([[maybe_unused]] void * impl, [[maybe_unused]] std::uint32_t vertexCount, [[maybe_unused]] std::uint32_t instanceCount,
			[[maybe_unused]] std::uint32_t firstVertex, [[maybe_unused]] std::uint32_t firstInstance, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_draw_indexed([[maybe_unused]] void * impl, [[maybe_unused]] std::uint32_t indexCount, [[maybe_unused]] std::uint32_t instanceCount,
			[[maybe_unused]] std::uint32_t firstIndex, [[maybe_unused]] std::int32_t vertexOffset, [[maybe_unused]] std::uint32_t firstInstance,
			[[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		bool indirect_barriers([[maybe_unused]] void * impl, [[maybe_unused]] const rhi::barrier_batch & barriers, [[maybe_unused]] rhi::error * error) AZO_NOEXCEPT
		{
			return true;
		}

		std::uint64_t g_Impl = 0;

	} // namespace

	const indirect_api & indirect_block() AZO_NOEXCEPT
	{
		static const indirect_api block
		{
			.setGraphicsPipeline = &indirect_set_graphics_pipeline,
			.bindDescriptorSet	 = &indirect_bind_descriptor_set,
			.pushConstants		 = &indirect_push_constants,
			.setViewport		 = &indirect_set_viewport,
			.setScissor			 = &indirect_set_scissor,
			.draw				 = &indirect_draw,
			.drawIndexed		 = &indirect_draw_indexed,
			.barriers			 = &indirect_barriers,
		};

		return block;
	}

	void * indirect_impl() AZO_NOEXCEPT
	{
		return &g_Impl;
	}

} // namespace bench

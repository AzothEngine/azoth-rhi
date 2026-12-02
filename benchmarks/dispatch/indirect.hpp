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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/descriptors.hpp"

#include <cstdint> // NOLINT
#include <span>

namespace bench
{

	struct indirect_api final
	{
		bool (*setGraphicsPipeline)(void * impl, azo::rhi::graphics_pipeline_handle pipeline, azo::rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*bindDescriptorSet)(void * impl, azo::rhi::pipeline_layout_handle layout, std::uint32_t setIndex, azo::rhi::descriptor_set_handle set,
			std::span<const azo::rhi::dynamic_descriptor_offset> dynamicOffsets, azo::rhi::error * error) AZO_NOEXCEPT = nullptr;
		bool (*pushConstants)(void * impl, azo::rhi::pipeline_layout_handle layout, azo::rhi::flags<azo::rhi::shader_stage> stages, std::uint32_t offset,
			std::uint32_t size, const void * data, azo::rhi::error * error) AZO_NOEXCEPT							   = nullptr;

		bool (*setViewport)(void * impl, const azo::rhi::viewport & viewport, azo::rhi::error * error) AZO_NOEXCEPT = nullptr;
		bool (*setScissor)(void * impl, const azo::rhi::rect_2d & scissor, azo::rhi::error * error) AZO_NOEXCEPT	= nullptr;

		bool (*draw)(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
			azo::rhi::error * error) AZO_NOEXCEPT							   = nullptr;
		bool (*drawIndexed)(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
			std::uint32_t firstInstance, azo::rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*barriers)(void * impl, const azo::rhi::barrier_batch & barriers, azo::rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	[[nodiscard]] const indirect_api & indirect_block() AZO_NOEXCEPT;

	[[nodiscard]] void * indirect_impl() AZO_NOEXCEPT;

} // namespace bench

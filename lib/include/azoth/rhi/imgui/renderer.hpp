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
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"

#include <imgui.h>

#include <cstdint>

namespace azo::rhi::imgui
{
	struct renderer_desc final
	{
		descriptor_arena * arena = nullptr;

		rhi::format colorFormat = format::eUndefined;

		std::uint32_t framesInFlight = 2;

		pipeline_cache_handle cache{};

		const char * debugName = nullptr;
	};

	class AZO_RHI_API renderer final
	{
	public:
		[[nodiscard]] static rhi::result<renderer> create(rhi::device & device, const renderer_desc & desc) AZO_NOEXCEPT;

		renderer(const renderer &)			   = delete;
		renderer & operator=(const renderer &) = delete;
		renderer(renderer && other) AZO_NOEXCEPT;
		renderer & operator=(renderer && other) AZO_NOEXCEPT;

		~renderer();

		[[nodiscard]] bool update_textures(command_list & list, const ImDrawData & drawData, std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool record(command_list & list, const ImDrawData & drawData, std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] ImTextureID register_texture(texture_view_handle view, rhi::error & error) AZO_NOEXCEPT;

		void unregister_texture(ImTextureID id) AZO_NOEXCEPT;

		bool retire(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT;

		renderer() = default;

	private:
		struct texture final
		{
			texture_handle texture;
			texture_view_handle view;
			descriptor_set_handle set;

			bool owned = false;
		};

		struct staging final
		{
			buffer_handle buffer;
			std::uint8_t * data = nullptr;
			std::uint64_t size	= 0;
			std::uint64_t used	= 0;
		};

		[[nodiscard]] bool createPipeline(const renderer_desc & desc, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool createTexture(command_list & list, ImTextureData & data, std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool updateTexture(command_list & list, ImTextureData & data, std::uint32_t frameSlot, rhi::error & error) AZO_NOEXCEPT;

		void destroyTexture(ImTextureData & data) AZO_NOEXCEPT;

		[[nodiscard]] descriptor_set_handle allocateSet(texture_view_handle view, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] std::uint8_t * stageBytes(std::uint32_t frameSlot, std::uint64_t bytes, std::uint64_t & outOffset, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool reserveGeometry(std::uint32_t frameSlot, std::uint64_t vertexBytes, std::uint64_t indexBytes, rhi::error & error) AZO_NOEXCEPT;

		void clear() AZO_NOEXCEPT;

		void release() AZO_NOEXCEPT;

		device m_device{};
		descriptor_arena * m_arena = nullptr;

		std::uint64_t m_copyAlignment = 1;

		bool m_srgbTarget = false;

		sampler_handle m_sampler{};
		descriptor_set_layout_handle m_setLayout{};
		pipeline_layout_handle m_pipelineLayout{};
		graphics_pipeline_handle m_pipeline{};

		struct frame final
		{
			buffer_handle vertices;
			buffer_handle indices;
			std::uint64_t vertexBytes = 0;
			std::uint64_t indexBytes  = 0;
			std::uint8_t * vertexData = nullptr;
			std::uint8_t * indexData  = nullptr;
			renderer::staging staging;
		};

		azo::small_vector<frame, 3> m_frames;

		azo::vector<texture> m_registered;

		azo::vector<texture> m_pending;
	};
} // namespace azo::rhi::imgui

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
#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi::utils
{
	struct resampler_desc final
	{
		descriptor_arena * arena = nullptr;

		pipeline_cache_handle cache{};

		const char * debugName = nullptr;
	};

	class AZO_RHI_API resampler final
	{
	public:
		[[nodiscard]] static rhi::result<resampler> create(rhi::device & device, const resampler_desc & desc) AZO_NOEXCEPT;

		resampler(const resampler &)			 = delete;
		resampler & operator=(const resampler &) = delete;
		resampler(resampler && other) AZO_NOEXCEPT;
		resampler & operator=(resampler && other) AZO_NOEXCEPT;
		~resampler();

		[[nodiscard]] bool generate_mips(command_list & list, texture_handle texture, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool blit(
			command_list & list, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error & error) AZO_NOEXCEPT;

		bool retire(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT;

		resampler() = default;

	private:
		struct transient final
		{
			texture_view_handle source{};
			texture_view_handle destination{};
		};

		[[nodiscard]] bool resampleLevel(
			command_list & list, texture_handle texture, const texture_info & info, std::uint32_t dstMip, rhi::error & error) AZO_NOEXCEPT;

		device m_device{};
		descriptor_arena * m_arena = nullptr;
		compute_pipeline_handle m_pipeline{};
		pipeline_layout_handle m_layout{};
		descriptor_set_layout_handle m_setLayout{};
		sampler_handle m_sampler{};
		azo::vector<transient> m_transients;
	};
} // namespace azo::rhi::utils

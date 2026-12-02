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
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/query.hpp"

#include <cstdint>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API query_pool_builder final
	{
	public:
		query_pool_builder & type(query_type type) AZO_NOEXCEPT;
		query_pool_builder & timestamp() AZO_NOEXCEPT;
		query_pool_builder & occlusion() AZO_NOEXCEPT;
		query_pool_builder & pipeline_statistics(flags<pipeline_statistic> statistics) AZO_NOEXCEPT;
		query_pool_builder & query_count(std::uint32_t count) AZO_NOEXCEPT;
		query_pool_builder & debug_name(std::string_view name);

		[[nodiscard]] query_pool_desc build() const AZO_NOEXCEPT;

	private:
		query_pool_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API query_result_builder final
	{
	public:
		query_result_builder & pool(query_pool_handle pool) AZO_NOEXCEPT;
		query_result_builder & range(std::uint32_t firstQuery, std::uint32_t queryCount) AZO_NOEXCEPT;
		query_result_builder & wait(bool enabled = true) AZO_NOEXCEPT;
		query_result_builder & availability(bool enabled = true) AZO_NOEXCEPT;

		[[nodiscard]] constexpr query_result_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		query_result_desc m_desc{};
	};
} // namespace azo::rhi

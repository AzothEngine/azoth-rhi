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

#include "azoth/rhi/builders/query_builders.hpp"

#include <cstdint>
#include <string_view>

namespace azo::rhi
{
	query_pool_builder & query_pool_builder::type(query_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	query_pool_builder & query_pool_builder::timestamp() AZO_NOEXCEPT
	{
		return type(query_type::eTimestamp);
	}

	query_pool_builder & query_pool_builder::occlusion() AZO_NOEXCEPT
	{
		return type(query_type::eOcclusion);
	}

	query_pool_builder & query_pool_builder::pipeline_statistics(flags<pipeline_statistic> statistics) AZO_NOEXCEPT
	{
		m_desc.type		  = query_type::ePipelineStatistics;
		m_desc.statistics = statistics;

		return *this;
	}

	query_pool_builder & query_pool_builder::query_count(std::uint32_t count) AZO_NOEXCEPT
	{
		m_desc.queryCount = count;

		return *this;
	}

	query_pool_builder & query_pool_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	query_pool_desc query_pool_builder::build() const AZO_NOEXCEPT
	{
		query_pool_desc desc = m_desc;
		desc.debugName		 = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	query_result_builder & query_result_builder::pool(query_pool_handle pool) AZO_NOEXCEPT
	{
		m_desc.pool = pool;

		return *this;
	}

	query_result_builder & query_result_builder::range(std::uint32_t firstQuery, std::uint32_t queryCount) AZO_NOEXCEPT
	{
		m_desc.firstQuery = firstQuery;
		m_desc.queryCount = queryCount;

		return *this;
	}

	query_result_builder & query_result_builder::wait(bool enabled) AZO_NOEXCEPT
	{
		m_desc.wait = enabled;

		return *this;
	}

	query_result_builder & query_result_builder::availability(bool enabled) AZO_NOEXCEPT
	{
		m_desc.withAvailability = enabled;

		return *this;
	}
} // namespace azo::rhi

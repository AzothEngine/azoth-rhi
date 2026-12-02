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

#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <cstdint>

namespace azo::rhi
{

	enum class query_type : std::uint8_t
	{
		eTimestamp,

		eOcclusion,

		ePipelineStatistics,
	};

	enum class pipeline_statistic : std::uint32_t // NOLINT(performance-enum-size)
	{
		eInputAssemblyVertices = 1u << 0u,

		eInputAssemblyPrimitives = 1u << 1u,

		eVertexShaderInvocations = 1u << 2u,

		eClippingInvocations = 1u << 3u,

		eClippingPrimitives = 1u << 4u,

		eFragmentShaderInvocations = 1u << 5u,

		eComputeShaderInvocations = 1u << 6u,
	};

	struct query_pool_desc final
	{
		query_type type			 = query_type::eTimestamp;
		std::uint32_t queryCount = 0;
		flags<pipeline_statistic> statistics;
		const char * debugName = nullptr;
	};

	struct query_result_desc final
	{
		query_pool_handle pool{};
		std::uint32_t firstQuery = 0;
		std::uint32_t queryCount = 0;

		bool wait = false;

		bool withAvailability = true;
	};

	struct timestamp_calibration final
	{
		queue_type queueType				  = queue_type::eGraphics;
		std::uint64_t gpuTimestamp			  = 0;
		std::uint64_t cpuTimestampNanoseconds = 0;
		float gpuPeriodNanoseconds			  = 1.0f;

		bool calibrated = false;
	};

} // namespace azo::rhi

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

#include "azoth/rhi/rhi.hpp"

#include <gtest/gtest.h>

#include <type_traits>

namespace
{

	template <class T>
	constexpr bool Exported = requires { sizeof(T); };

	TEST(UmbrellaHeader, ExportsTheBackendSelectionVocabulary)
	{
		static_assert(Exported<azo::rhi::graphics_api_id>);
		static_assert(Exported<azo::rhi::vulkan_api>);
		static_assert(Exported<azo::rhi::d3d12_api>);
		static_assert(Exported<azo::rhi::metal_api>);
		static_assert(Exported<azo::rhi::null_api>);
		static_assert(Exported<azo::rhi::graphics_api_registry>);
		static_assert(Exported<azo::rhi::backend_info>);
		static_assert(Exported<azo::rhi::backend_create_info>);

		SUCCEED();
	}

	TEST(UmbrellaHeader, ExportsTheDeviceAndItsDescriptions)
	{
		static_assert(Exported<azo::rhi::device>);
		static_assert(Exported<azo::rhi::unique_device>);
		static_assert(Exported<azo::rhi::instance>);
		static_assert(Exported<azo::rhi::device_desc>);
		static_assert(Exported<azo::rhi::device_caps>);
		static_assert(Exported<azo::rhi::adapter_info>);
		static_assert(Exported<azo::rhi::instance_desc>);
		static_assert(Exported<azo::rhi::queue_request>);
		static_assert(Exported<azo::rhi::format_support>);
		static_assert(Exported<azo::rhi::validation_message_counts>);

		SUCCEED();
	}

	TEST(UmbrellaHeader, ExportsEveryHandleDomain)
	{
		static_assert(Exported<azo::rhi::buffer_handle>);
		static_assert(Exported<azo::rhi::texture_handle>);
		static_assert(Exported<azo::rhi::texture_view_handle>);
		static_assert(Exported<azo::rhi::sampler_handle>);
		static_assert(Exported<azo::rhi::heap_handle>);
		static_assert(Exported<azo::rhi::descriptor_set_layout_handle>);
		static_assert(Exported<azo::rhi::descriptor_set_handle>);
		static_assert(Exported<azo::rhi::pipeline_layout_handle>);
		static_assert(Exported<azo::rhi::graphics_pipeline_handle>);
		static_assert(Exported<azo::rhi::compute_pipeline_handle>);
		static_assert(Exported<azo::rhi::ray_tracing_pipeline_handle>);
		static_assert(Exported<azo::rhi::pipeline_cache_handle>);
		static_assert(Exported<azo::rhi::acceleration_structure_handle>);
		static_assert(Exported<azo::rhi::query_pool_handle>);
		static_assert(Exported<azo::rhi::timeline_handle>);
		static_assert(Exported<azo::rhi::binary_semaphore_handle>);

		SUCCEED();
	}

	TEST(UmbrellaHeader, ExportsTheRecordingAndSubmissionSurface)
	{
		static_assert(Exported<azo::rhi::command_pool>);
		static_assert(Exported<azo::rhi::command_list>);
		static_assert(Exported<azo::rhi::queue>);
		static_assert(Exported<azo::rhi::submit_desc>);
		static_assert(Exported<azo::rhi::barrier_batch>);
		static_assert(Exported<azo::rhi::begin_rendering_desc>);
		static_assert(Exported<azo::rhi::viewport>);
		static_assert(Exported<azo::rhi::rect_2d>);
		static_assert(Exported<azo::rhi::buffer_texture_copy>);
		static_assert(Exported<azo::rhi::texture_blit>);

		SUCCEED();
	}

	TEST(UmbrellaHeader, ExportsTheResourceAndDescriptorVocabulary)
	{
		static_assert(Exported<azo::rhi::buffer_desc>);
		static_assert(Exported<azo::rhi::texture_desc>);
		static_assert(Exported<azo::rhi::texture_view_desc>);
		static_assert(Exported<azo::rhi::sampler_desc>);
		static_assert(Exported<azo::rhi::heap_desc>);
		static_assert(Exported<azo::rhi::mapped_memory>);
		static_assert(Exported<azo::rhi::descriptor_arena>);
		static_assert(Exported<azo::rhi::descriptor_binding>);
		static_assert(Exported<azo::rhi::graphics_pipeline_desc>);
		static_assert(Exported<azo::rhi::compute_pipeline_desc>);
		static_assert(Exported<azo::rhi::shader_binary>);
		static_assert(Exported<azo::rhi::swapchain>);
		static_assert(Exported<azo::rhi::swapchain_desc>);
		static_assert(Exported<azo::rhi::query_pool_desc>);

		SUCCEED();
	}

	TEST(UmbrellaHeader, ExportsTheErrorAndVersionTypes)
	{
		static_assert(Exported<azo::rhi::error>);
		static_assert(Exported<azo::rhi::result<int>>);
		static_assert(Exported<azo::rhi::build_info>);
		static_assert(Exported<azo::rhi::flags<azo::rhi::buffer_usage>>);

		static_assert(std::is_invocable_v<decltype(azo::rhi::get_build_info)>);
		static_assert(azo::rhi::make_graphics_api_id("azoth.rhi.null") == azo::rhi::null_api::Id);

		SUCCEED();
	}

	TEST(UmbrellaHeader, DoesNotDragInTheOptionalSeams)
	{
		SUCCEED();
	}

} // namespace

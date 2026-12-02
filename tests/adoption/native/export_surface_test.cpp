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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/host/presentation_backend.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/backend_module.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"

#include <gtest/gtest.h>

#include <span>
#include <string_view>
#include <utility>

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN
	#include "azoth/rhi/native/vulkan_native.hpp"
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_METAL
	#include "azoth/rhi/native/metal_native.hpp"
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_D3D12
	#include "azoth/rhi/native/d3d12_native.hpp"
#endif

namespace rhi = azo::rhi;

namespace
{

	template <class Fn>
	void reference(Fn function) AZO_NOEXCEPT
	{
		Fn volatile sink = function;
		AZO_DISCARD(sink);
	}

	TEST(ExportSurface, TheFreeEntryPointsResolve)
	{
		reference(&rhi::detail_rhi::guards_held);
		reference(&rhi::detail_rhi::reentrancy_violation_count);
		reference(&rhi::detail_rhi::device_allocator_slot);
		reference(&rhi::detail_rhi::profiler_slot);

		reference(&rhi::set_clip_space);
		reference(&rhi::get_clip_space);

		reference(&rhi::select_graphics_api);
		reference(&rhi::make_presentation_backend);
		reference(&rhi::native::resolve_vulkan_loader);

		reference(
			static_cast<rhi::result<rhi::unique_instance> (*)(rhi::graphics_api_registry &, std::span<const rhi::graphics_api_id>, const rhi::instance_desc &)>(
				&rhi::create_instance));
		reference(
			static_cast<rhi::result<rhi::unique_device> (*)(rhi::graphics_api_registry &, std::span<const rhi::graphics_api_id>, const rhi::device_desc &)>(
				&rhi::create_device));

		reference(&rhi::create_device<rhi::null_api>);

		reference(&rhi::available_backends);
		reference(static_cast<const rhi::backend_entry * (*)(std::string_view) AZO_NOEXCEPT>(&rhi::find_available_backend));
		reference(static_cast<const rhi::backend_entry * (*)(rhi::graphics_api_id) AZO_NOEXCEPT>(&rhi::find_available_backend));
		reference(&rhi::self_registered_backends);
		reference(static_cast<rhi::result<void> (*)(rhi::graphics_api_registry &, rhi::graphics_api_id)>(&rhi::register_backend));
	}

	TEST(ExportSurface, TheOutOfLineMembersResolve)
	{
		reference(static_cast<rhi::result<void> (rhi::backend_selection::*)(const rhi::backend_entry &)>(&rhi::backend_selection::add));
		reference(&rhi::backend_selection::add_all);
		reference(&rhi::backend_selection::add_available);
		reference(&rhi::backend_selection::add_self_registered);
		reference(&rhi::backend_selection::add_module);
		reference(&rhi::backend_selection::add_catalog);
		reference(
			static_cast<rhi::result<rhi::unique_instance> (rhi::backend_selection::*)(const rhi::instance_desc &)>(&rhi::backend_selection::create_instance));
		reference(static_cast<rhi::result<rhi::unique_device> (rhi::backend_selection::*)(const rhi::device_desc &)>(&rhi::backend_selection::create_device));
		reference(static_cast<rhi::result<rhi::unique_instance> (rhi::backend_selection::*)(rhi::graphics_api_id, const rhi::instance_desc &)>(
			&rhi::backend_selection::create_instance));
		reference(static_cast<rhi::result<rhi::unique_device> (rhi::backend_selection::*)(rhi::graphics_api_id, const rhi::device_desc &)>(
			&rhi::backend_selection::create_device));

		reference(&rhi::backend_module::load);
		reference(&rhi::backend_module::live_objects);
		reference(&rhi::backend_module::unload);
	}

	TEST(ExportSurface, TheConstructorsAndDestructorsResolve)
	{
		rhi::backend_selection selection(rhi::backend_preference{});
		rhi::backend_selection moved(std::move(selection));
		selection = std::move(moved);

		rhi::backend_module module;
		rhi::backend_module adopted(std::move(module));
		module = std::move(adopted);

		EXPECT_FALSE(module.is_loaded());
	}

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN

	TEST(ExportSurface, TheVulkanNativeEntryPointsResolve)
	{
		reference(&rhi::create_device<rhi::vulkan_api>);
		reference(&rhi::get_vulkan_native_device);
		reference(&rhi::get_vulkan_native_swapchain);
		reference(&rhi::get_vulkan_semaphore);
		reference(&rhi::get_vulkan_command_buffer);
		reference(&rhi::get_vulkan_command_pool);
		reference(&rhi::get_vulkan_queue_view);
		reference(&rhi::native::native_access<rhi::vulkan_api>::make_command_list_view);
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_METAL3

	TEST(ExportSurface, TheMetal3NativeEntryPointsResolve)
	{
		reference(&rhi::create_device<rhi::metal_api>);
		reference(&rhi::get_metal_native_device);
		reference(&rhi::get_metal_command_buffer);
		reference(&rhi::get_metal_render_command_encoder);
		reference(&rhi::get_metal_queue_view);
		reference(&rhi::native::native_access<rhi::metal_api>::make_command_list_view);
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_METAL4

	TEST(ExportSurface, TheMetal4NativeEntryPointsResolve)
	{
		reference(&rhi::create_device<rhi::metal4_api>);
		reference(&rhi::get_metal4_native_device);
		reference(&rhi::get_metal4_command_buffer);
		reference(&rhi::get_metal4_render_command_encoder);
		reference(&rhi::get_metal4_compute_command_encoder);
		reference(&rhi::get_metal4_argument_table);
		reference(&rhi::get_metal4_queue_view);
		reference(&rhi::native::native_access<rhi::metal4_api>::make_command_list_view);
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_D3D12

	TEST(ExportSurface, TheDirect3DNativeEntryPointsResolve)
	{
		reference(&rhi::create_device<rhi::d3d12_api>);
		reference(&rhi::get_d3d12_native_device);
		reference(&rhi::get_d3d12_native_swapchain);
		reference(&rhi::get_d3d12_command_list);
		reference(&rhi::get_d3d12_command_allocator);
		reference(&rhi::get_d3d12_queue_view);
		reference(&rhi::native::native_access<rhi::d3d12_api>::make_command_list_view);
	}

#endif

} // namespace

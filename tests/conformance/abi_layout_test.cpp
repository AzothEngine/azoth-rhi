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

#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/abi_stamp.hpp"
#include "azoth/rhi/module/entry_point.hpp"
#include "azoth/rhi/rhi.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <type_traits>

namespace rhi = azo::rhi;

namespace
{

	template <class T>
	constexpr bool IsPlainDesc = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> && std::is_default_constructible_v<T>;

	constexpr std::size_t InstanceDescSize = 112;
	constexpr std::size_t DeviceDescSize   = 248;
	constexpr std::size_t DeviceCapsSize   = 240;

	TEST(AbiLayout, EveryResourceDescIsAPlainDescription)
	{
		static_assert(IsPlainDesc<rhi::buffer_desc>);
		static_assert(IsPlainDesc<rhi::texture_desc>);
		static_assert(IsPlainDesc<rhi::texture_view_desc>);
		static_assert(IsPlainDesc<rhi::sampler_desc>);
		static_assert(IsPlainDesc<rhi::heap_desc>);
		static_assert(IsPlainDesc<rhi::placed_buffer_desc>);
		static_assert(IsPlainDesc<rhi::placed_texture_desc>);
		static_assert(IsPlainDesc<rhi::map_desc>);
		static_assert(IsPlainDesc<rhi::memory_info>);
		static_assert(IsPlainDesc<rhi::memory_budget_info>);
		static_assert(IsPlainDesc<rhi::residency_priority_desc>);
		static_assert(IsPlainDesc<rhi::external_handle>);
		static_assert(IsPlainDesc<rhi::external_handle_support_desc>);
		static_assert(IsPlainDesc<rhi::external_handle_support>);
		static_assert(IsPlainDesc<rhi::external_buffer_import_desc>);
		static_assert(IsPlainDesc<rhi::external_texture_import_desc>);
		static_assert(IsPlainDesc<rhi::external_heap_import_desc>);

		SUCCEED();
	}

	TEST(AbiLayout, EverySynchronizationTypeIsAPlainDescription)
	{
		static_assert(IsPlainDesc<rhi::timeline_desc>);
		static_assert(IsPlainDesc<rhi::external_timeline_import_desc>);
		static_assert(IsPlainDesc<rhi::external_binary_semaphore_import_desc>);
		static_assert(IsPlainDesc<rhi::timeline_point>);
		static_assert(IsPlainDesc<rhi::binary_semaphore_desc>);
		static_assert(IsPlainDesc<rhi::swapchain_sync>);
		static_assert(IsPlainDesc<rhi::resource_state>);
		static_assert(IsPlainDesc<rhi::queue_ownership>);
		static_assert(IsPlainDesc<rhi::buffer_barrier>);
		static_assert(IsPlainDesc<rhi::texture_barrier>);
		static_assert(IsPlainDesc<rhi::memory_barrier>);
		static_assert(IsPlainDesc<rhi::texture_subresource>);
		static_assert(IsPlainDesc<rhi::texture_subresource_range>);
		static_assert(IsPlainDesc<rhi::retire_point>);

		SUCCEED();
	}

	TEST(AbiLayout, EveryPipelineAndDescriptorDescIsAPlainDescription)
	{
		static_assert(IsPlainDesc<rhi::descriptor_binding>);
		static_assert(IsPlainDesc<rhi::push_constant_range>);
		static_assert(IsPlainDesc<rhi::descriptor_arena_desc>);
		static_assert(IsPlainDesc<rhi::descriptor_set_alloc_desc>);
		static_assert(IsPlainDesc<rhi::descriptor_write_buffer>);
		static_assert(IsPlainDesc<rhi::descriptor_write_texture>);
		static_assert(IsPlainDesc<rhi::descriptor_write_sampler>);
		static_assert(IsPlainDesc<rhi::descriptor_write_acceleration_structure>);
		static_assert(IsPlainDesc<rhi::dynamic_descriptor_offset>);
		static_assert(IsPlainDesc<rhi::shader_binary>);
		static_assert(IsPlainDesc<rhi::vertex_binding_desc>);
		static_assert(IsPlainDesc<rhi::vertex_attribute_desc>);
		static_assert(IsPlainDesc<rhi::raster_state_desc>);
		static_assert(IsPlainDesc<rhi::stencil_face_desc>);
		static_assert(IsPlainDesc<rhi::depth_stencil_state_desc>);
		static_assert(IsPlainDesc<rhi::color_blend_attachment_desc>);
		static_assert(IsPlainDesc<rhi::blend_state_desc>);
		static_assert(IsPlainDesc<rhi::graphics_pipeline_desc>);
		static_assert(IsPlainDesc<rhi::pipeline_cache_desc>);

		SUCCEED();
	}

	TEST(AbiLayout, EveryCommandAndRenderingTypeIsAPlainDescription)
	{
		static_assert(IsPlainDesc<rhi::viewport>);
		static_assert(IsPlainDesc<rhi::rect_2d>);
		static_assert(IsPlainDesc<rhi::command_pool_desc>);
		static_assert(IsPlainDesc<rhi::clear_color>);
		static_assert(IsPlainDesc<rhi::clear_depth_stencil>);
		static_assert(IsPlainDesc<rhi::rendering_attachment>);
		static_assert(IsPlainDesc<rhi::begin_rendering_desc>);
		static_assert(IsPlainDesc<rhi::offset_3d>);
		static_assert(IsPlainDesc<rhi::extent_2d>);
		static_assert(IsPlainDesc<rhi::extent_3d>);
		static_assert(IsPlainDesc<rhi::buffer_texture_copy>);
		static_assert(IsPlainDesc<rhi::texture_copy>);
		static_assert(IsPlainDesc<rhi::texture_resolve>);
		static_assert(IsPlainDesc<rhi::texture_blit>);
		static_assert(IsPlainDesc<rhi::query_pool_desc>);
		static_assert(IsPlainDesc<rhi::query_result_desc>);
		static_assert(IsPlainDesc<rhi::timestamp_calibration>);
		static_assert(IsPlainDesc<rhi::swapchain_desc>);
		static_assert(IsPlainDesc<rhi::acquire_result>);
		static_assert(IsPlainDesc<rhi::present_result>);
		static_assert(IsPlainDesc<rhi::surface_handle>);

		SUCCEED();
	}

	TEST(AbiLayout, EveryDeviceLevelDescriptionIsPlainToo)
	{
		static_assert(IsPlainDesc<rhi::device_desc>);
		static_assert(IsPlainDesc<rhi::instance_desc>);
		static_assert(IsPlainDesc<rhi::queue_request>);
		static_assert(IsPlainDesc<rhi::api_version>);
		static_assert(IsPlainDesc<rhi::native_validation_desc>);
		static_assert(IsPlainDesc<rhi::device_caps>);
		static_assert(IsPlainDesc<rhi::adapter_info>);
		static_assert(IsPlainDesc<rhi::format_support>);
		static_assert(IsPlainDesc<rhi::destroy_desc>);
		static_assert(IsPlainDesc<rhi::backend_info>);
		static_assert(IsPlainDesc<rhi::validation_message_counts>);
		static_assert(IsPlainDesc<rhi::error>);
		static_assert(IsPlainDesc<rhi::build_info>);

		SUCCEED();
	}

	TEST(AbiLayout, DescsThatFeedInstanceCreationHaveNotChangedShape)
	{
		static_assert(sizeof(rhi::instance_desc) == InstanceDescSize,
			"instance_desc changed shape. Check instance_desc_for_device carries any field a device has to pass on, then update InstanceDescSize.");
		static_assert(sizeof(rhi::device_desc) == DeviceDescSize,
			"device_desc changed shape. Check instance_desc_for_device carries any field the instance behind a device needs, then update DeviceDescSize.");

		SUCCEED();
	}

	TEST(AbiLayout, TheCapsEveryBackendFillsInHaveNotChangedShape)
	{
		static_assert(sizeof(rhi::device_caps) == DeviceCapsSize,
			"device_caps changed shape. An out of tree backend fills it in through getCaps, so check the new field went at the end, then update "
			"DeviceCapsSize.");

		// A new bool can shift offsets and leave the size alone so pin the offsets too.
		static_assert(offsetof(rhi::device_caps, supportsTimestampCalibration) == 49,
			"a field moved above supportsTimestampCalibration, so every bool an out of tree backend wrote after it now lands one field across. Measure the "
			"new offsets and update them here.");
		static_assert(offsetof(rhi::device_caps, maxOpenCommandListsPerQueue) == 68,
			"maxOpenCommandListsPerQueue moved, so an out of tree backend's open list budget now lands on another field. Measure it and update this.");
		static_assert(offsetof(rhi::device_caps, supportsCommandListResubmit) == 72,
			"supportsCommandListResubmit moved, so the bools after the queue counts now land one field across. Measure them and update this.");
		static_assert(offsetof(rhi::device_caps, hasDedicatedTransferQueue) == 74,
			"the dedicated queue flags moved, and the padding byte after them hides that from every other assert here. Measure them and update this.");
		static_assert(offsetof(rhi::device_caps, timestampValidBits) == 220, "timestampValidBits moved, so every cap after it now lands one field across.");
		static_assert(offsetof(rhi::device_caps, maxSamplerLodBias) == 232, "maxSamplerLodBias moved, so every cap after it now lands one field across.");
		static_assert(offsetof(rhi::device_caps, supportsCubeArrays) == 236,
			"supportsCubeArrays is no longer the last field. Adding a cap at the end is fine, but update DeviceCapsSize and pin the new last field "
			"here.");

		EXPECT_EQ(rhi::current_abi_stamp().moduleAbiVersion, 3u)
			<< "device_caps is 240 bytes from module ABI version 2 on, and version 3 hands the module a host table at entry. A module built against an "
			   "older layout carries an older version, and the stamp is what keeps it from being loaded. Move this number with the layout pins above.";
	}

	TEST(AbiLayout, TheModuleEntryStructsHaveNotChangedShape)
	{
		static_assert(sizeof(rhi::abi_stamp) == 32, "abi_stamp changed shape. Every module reads it at the same offsets, so bump the module ABI version.");
		static_assert(offsetof(rhi::abi_stamp, moduleAbiVersion) == 0, "moduleAbiVersion has to stay first so any module can read it.");
		static_assert(offsetof(rhi::abi_stamp, pointerBits) == 4);
		static_assert(offsetof(rhi::abi_stamp, languageValue) == 8);
		static_assert(offsetof(rhi::abi_stamp, standardLibrary) == 16);
		static_assert(offsetof(rhi::abi_stamp, rhiVersionMajor) == 24);
		static_assert(offsetof(rhi::abi_stamp, rhiVersionMinor) == 28);

		static_assert(sizeof(rhi::module_host) == 104,
			"module_host changed shape. A module calls through it by offset, so append new entries at the end, where byteSize guards the size. "
			"Bump the module ABI version only when an existing entry changes.");
		static_assert(offsetof(rhi::module_host, byteSize) == 0, "byteSize has to stay first so a module can refuse a smaller table.");
		static_assert(offsetof(rhi::module_host, assertFailed) == 8);
		static_assert(offsetof(rhi::module_host, registerBackend) == 16);
		static_assert(offsetof(rhi::module_host, acquireDeviceTag) == 24);
		static_assert(offsetof(rhi::module_host, releaseDeviceTag) == 32);
		static_assert(offsetof(rhi::module_host, profilerSlot) == 40);
		static_assert(offsetof(rhi::module_host, getClipSpace) == 48);
		static_assert(offsetof(rhi::module_host, resolveDeviceBlocks) == 56);
		static_assert(offsetof(rhi::module_host, deviceGraphicsApiId) == 64);
		static_assert(offsetof(rhi::module_host, resetUniqueDevice) == 72);
		static_assert(offsetof(rhi::module_host, checkShaderBindingMap) == 80);
		static_assert(offsetof(rhi::module_host, releaseUndrivableDevice) == 88);
		static_assert(offsetof(rhi::module_host, stagedVulkanLoader) == 96);

		static_assert(sizeof(rhi::module_description) == 56, "module_description changed shape. Bump the module ABI version.");
		static_assert(offsetof(rhi::module_description, stamp) == 0, "the stamp has to stay first so the host can read it from any module.");
		static_assert(offsetof(rhi::module_description, entries) == 32);
		static_assert(offsetof(rhi::module_description, entryCount) == 40);
		static_assert(offsetof(rhi::module_description, liveObjectCount) == 48);

		EXPECT_STREQ(rhi::ModuleEntryPointName, "azoRhiDescribeModuleV3") << "the entry symbol has to carry the module ABI version";
	}

	TEST(AbiLayout, EveryHandleIsExactlyTwoWords)
	{
		constexpr std::size_t handleSize = 2 * sizeof(std::uint32_t);

		static_assert(sizeof(rhi::buffer_handle) == handleSize);
		static_assert(sizeof(rhi::texture_handle) == handleSize);
		static_assert(sizeof(rhi::texture_view_handle) == handleSize);
		static_assert(sizeof(rhi::sampler_handle) == handleSize);
		static_assert(sizeof(rhi::heap_handle) == handleSize);
		static_assert(sizeof(rhi::descriptor_set_layout_handle) == handleSize);
		static_assert(sizeof(rhi::descriptor_set_handle) == handleSize);
		static_assert(sizeof(rhi::pipeline_layout_handle) == handleSize);
		static_assert(sizeof(rhi::graphics_pipeline_handle) == handleSize);
		static_assert(sizeof(rhi::compute_pipeline_handle) == handleSize);
		static_assert(sizeof(rhi::query_pool_handle) == handleSize);
		static_assert(sizeof(rhi::timeline_handle) == handleSize);
		static_assert(sizeof(rhi::binary_semaphore_handle) == handleSize);

		SUCCEED();
	}

	TEST(AbiLayout, TheFacadesAreThinViewsRatherThanObjects)
	{
		static_assert(sizeof(rhi::queue) == 2 * sizeof(void *));
		static_assert(sizeof(rhi::instance) == 2 * sizeof(void *));
		static_assert(sizeof(rhi::swapchain) == 2 * sizeof(void *));
		static_assert(sizeof(rhi::device) == 2 * sizeof(void *));
		static_assert(sizeof(rhi::command_list) == 2 * sizeof(void *));

		static_assert(sizeof(rhi::unique_device) == 2 * sizeof(void *));
		static_assert(sizeof(rhi::unique_instance) == 2 * sizeof(void *));

		static_assert(sizeof(rhi::command_pool) == 3 * sizeof(void *));
		static_assert(sizeof(rhi::descriptor_arena) == 3 * sizeof(void *));

		SUCCEED();
	}

	TEST(AbiLayout, TheNonOwningFacadesCopyFreelyAndTheOwningOneDoesNot)
	{
		static_assert(std::is_trivially_copyable_v<rhi::device>);
		static_assert(std::is_trivially_copyable_v<rhi::queue>);
		static_assert(std::is_trivially_copyable_v<rhi::command_pool>);
		static_assert(std::is_trivially_copyable_v<rhi::command_list>);
		static_assert(std::is_trivially_copyable_v<rhi::descriptor_arena>);
		static_assert(std::is_trivially_copyable_v<rhi::swapchain>);
		static_assert(std::is_trivially_copyable_v<rhi::instance>);

		static_assert(!std::is_copy_constructible_v<rhi::unique_device>);
		static_assert(AZOTH_CONFIG_DISABLE_NOEXCEPT || std::is_nothrow_move_constructible_v<rhi::unique_device>);

		SUCCEED();
	}

	TEST(AbiLayout, TheFlagWrappersCostNothingOverTheirUnderlyingType)
	{
		static_assert(sizeof(rhi::flags<rhi::buffer_usage>) == sizeof(std::uint32_t));
		static_assert(sizeof(rhi::flags<rhi::texture_usage>) == sizeof(std::uint32_t));
		static_assert(sizeof(rhi::flags<rhi::shader_stage>) == sizeof(std::uint32_t));
		static_assert(sizeof(rhi::flags<rhi::texture_aspect>) == sizeof(std::uint8_t));
		static_assert(sizeof(rhi::flags<rhi::stage>) == sizeof(std::uint64_t));
		static_assert(sizeof(rhi::flags<rhi::resource_use>) == sizeof(std::uint32_t));

		SUCCEED();
	}

	TEST(AbiLayout, TheTypesThatOwnStorageAreTheOnesExpectedTo)
	{
		static_assert(!std::is_trivially_copyable_v<rhi::device_builder>);
		static_assert(!std::is_trivially_copyable_v<rhi::graphics_api_registry>);

		static_assert(std::is_trivially_copyable_v<rhi::buffer_desc>);
		static_assert(std::is_trivially_copyable_v<rhi::barrier_batch>);

		SUCCEED();
	}

	TEST(AbiLayout, TheSeamInterfacesArePolymorphicAndTheDataTypesAreNot)
	{
		static_assert(std::is_polymorphic_v<rhi::profiler>);
		static_assert(std::is_polymorphic_v<rhi::device_memory_allocator>);
		static_assert(std::has_virtual_destructor_v<rhi::profiler>);
		static_assert(std::has_virtual_destructor_v<rhi::device_memory_allocator>);

		static_assert(!std::is_polymorphic_v<rhi::buffer_desc>);
		static_assert(!std::is_polymorphic_v<rhi::device>);
		static_assert(!std::is_polymorphic_v<rhi::command_list>);

		SUCCEED();
	}

	TEST(AbiLayout, TheSpanCarryingDescsBorrowRatherThanOwn)
	{
		static_assert(std::is_trivially_copyable_v<rhi::barrier_batch>);
		static_assert(std::is_trivially_copyable_v<rhi::submit_desc>);
		static_assert(std::is_trivially_copyable_v<rhi::descriptor_set_layout_desc>);
		static_assert(std::is_trivially_copyable_v<rhi::pipeline_layout_desc>);
		static_assert(std::is_trivially_copyable_v<rhi::shader_binding_map>);
		static_assert(std::is_trivially_copyable_v<rhi::shader_binding_entry>);
		static_assert(std::is_trivially_copyable_v<rhi::sparse_bind_desc>);

		SUCCEED();
	}

} // namespace

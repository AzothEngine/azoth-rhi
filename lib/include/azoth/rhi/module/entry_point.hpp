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
#include "azoth/core/debug/__assert/utilities.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/abi_stamp.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace azo::rhi
{

	// Host functions a loaded module calls instead of linking engine code.
	struct module_host final
	{
		std::uint32_t byteSize = sizeof(module_host);

		azo::debug::host_assert_handler assertFailed = nullptr;

		rhi::result<void> (*registerBackend)(
			graphics_api_registry & registry, graphics_api_id id, const backend_create_info & createInfo) AZO_NOEXCEPT = nullptr;

		bool (*acquireDeviceTag)(std::uint32_t & outTag) AZO_NOEXCEPT = nullptr;

		void (*releaseDeviceTag)(std::uint32_t tag) AZO_NOEXCEPT = nullptr;

		std::atomic<rhi::profiler *> & (*profilerSlot)() AZO_NOEXCEPT = nullptr;

		clip_space_convention (*getClipSpace)() AZO_NOEXCEPT = nullptr;

		backend_block_set * (*resolveDeviceBlocks)(void *& deviceImpl, const device_desc & desc, rhi::error * error)AZO_NOEXCEPT = nullptr;

		graphics_api_id (*deviceGraphicsApiId)(const device & owner) AZO_NOEXCEPT = nullptr;

		void (*resetUniqueDevice)(unique_device & owner) AZO_NOEXCEPT = nullptr;

		shader_binding_disagreement (*checkShaderBindingMap)(
			graphics_api_id api, binding_tier tier, const shader_abi_layout & layout, const shader_binding_map & map) AZO_NOEXCEPT = nullptr;

		void (*releaseUndrivableDevice)(void * deviceImpl) AZO_NOEXCEPT = nullptr;

		std::filesystem::path (*stagedVulkanLoader)() = nullptr;
	};

	struct module_description final
	{
		abi_stamp stamp{};

		const backend_entry * entries = nullptr;
		std::size_t entryCount		  = 0;

		std::size_t (*liveObjectCount)() AZO_NOEXCEPT = nullptr;
	};

	using module_entry_point = bool (*)(const module_host * host, module_description * description) AZO_NOEXCEPT;

} // namespace azo::rhi

#define AZO_RHI_DETAIL_PASTE_ENTRY(version) azoRhiDescribeModuleV##version
#define AZO_RHI_DETAIL_ENTRY(version)		AZO_RHI_DETAIL_PASTE_ENTRY(version)
#define AZO_RHI_DETAIL_QUOTE(token)			#token
#define AZO_RHI_DETAIL_STRINGIFY(token)		AZO_RHI_DETAIL_QUOTE(token)
#define AZO_RHI_MODULE_ENTRY_SYMBOL			AZO_RHI_DETAIL_ENTRY(AZO_RHI_MODULE_ABI_VERSION)
#define AZO_RHI_MODULE_ENTRY_NAME			AZO_RHI_DETAIL_STRINGIFY(AZO_RHI_MODULE_ENTRY_SYMBOL)
#define AZO_RHI_MODULE_ABI_VERSION_STRING	AZO_RHI_DETAIL_STRINGIFY(AZO_RHI_MODULE_ABI_VERSION)

namespace azo::rhi
{
	// The versioned name keeps a host from calling an entry with an unknown signature.
	inline constexpr const char * ModuleEntryPointName = AZO_RHI_MODULE_ENTRY_NAME;

	inline constexpr const char * ModuleEntryPointPrefix = "azoRhiDescribeModuleV";

	// Modules before module ABI 3 exported this unversioned name with another signature.
	inline constexpr const char * UnversionedModuleEntryPointName = "azoRhiDescribeModule";

	namespace detail_rhi
	{
		// AZO_RHI_DEFINE_MODULE defines it in the module's own translation unit.
		[[nodiscard]] const module_host *& module_host_slot() AZO_NOEXCEPT;

		// A module that links core already asserts through core.
		inline void adopt_host_assert_handler([[maybe_unused]] const module_host & host) AZO_NOEXCEPT
		{
#if AZOTH_CONFIG_ASSERT_HOST_HANDLER
			::azo::debug::set_host_assert_handler(host.assertFailed);
#endif
		}
	} // namespace detail_rhi

} // namespace azo::rhi

#ifdef _WIN32
	#define AZO_RHI_MODULE_EXPORT __declspec(dllexport)
#else
	#define AZO_RHI_MODULE_EXPORT __attribute__((visibility("default")))
#endif

#define AZO_RHI_DEFINE_MODULE(fillDescription)                                                                                                                 \
	const ::azo::rhi::module_host *& azo::rhi::detail_rhi::module_host_slot() AZO_NOEXCEPT                                                                     \
	{                                                                                                                                                          \
		static constinit const ::azo::rhi::module_host * s_Host = nullptr;                                                                                     \
                                                                                                                                                               \
		return s_Host;                                                                                                                                         \
	}                                                                                                                                                          \
                                                                                                                                                               \
	extern "C" AZO_RHI_MODULE_EXPORT bool AZO_RHI_MODULE_ENTRY_SYMBOL(const ::azo::rhi::module_host * host, ::azo::rhi::module_description * description)      \
		AZO_NOEXCEPT                                                                                                                                           \
	{                                                                                                                                                          \
		if (description == nullptr)                                                                                                                            \
		{                                                                                                                                                      \
			return false;                                                                                                                                      \
		}                                                                                                                                                      \
                                                                                                                                                               \
		description->stamp = ::azo::rhi::current_abi_stamp();                                                                                                  \
		if (host == nullptr || host->byteSize < sizeof(::azo::rhi::module_host))                                                                               \
		{                                                                                                                                                      \
			return false;                                                                                                                                      \
		}                                                                                                                                                      \
                                                                                                                                                               \
		::azo::rhi::detail_rhi::module_host_slot() = host;                                                                                                     \
		::azo::rhi::detail_rhi::adopt_host_assert_handler(*host);                                                                                              \
                                                                                                                                                               \
		return (fillDescription)(*description);                                                                                                                \
	}                                                                                                                                                          \
	AZO_RHI_DETAIL_MODULE_FORWARDERS

#ifdef AZOTH_RHI_MODULE_SDK
	#define AZO_RHI_DETAIL_MODULE_FORWARDERS                                                                                                                   \
		::azo::rhi::result<void> azo::rhi::graphics_api_registry::insert(                                                                                      \
			const ::azo::rhi::graphics_api_id id, const ::azo::rhi::backend_create_info & createInfo)                                                          \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->registerBackend(*this, id, createInfo);                                                         \
		}                                                                                                                                                      \
                                                                                                                                                               \
		bool azo::rhi::detail_rhi::acquire_device_tag(std::uint32_t & outTag) AZO_NOEXCEPT                                                                     \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->acquireDeviceTag(outTag);                                                                       \
		}                                                                                                                                                      \
                                                                                                                                                               \
		void azo::rhi::detail_rhi::release_device_tag(const std::uint32_t tag) AZO_NOEXCEPT                                                                    \
		{                                                                                                                                                      \
			::azo::rhi::detail_rhi::module_host_slot()->releaseDeviceTag(tag);                                                                                 \
		}                                                                                                                                                      \
                                                                                                                                                               \
		std::atomic<::azo::rhi::profiler *> & azo::rhi::detail_rhi::profiler_slot() AZO_NOEXCEPT                                                               \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->profilerSlot();                                                                                 \
		}                                                                                                                                                      \
                                                                                                                                                               \
		::azo::rhi::clip_space_convention azo::rhi::get_clip_space() AZO_NOEXCEPT                                                                              \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->getClipSpace();                                                                                 \
		}                                                                                                                                                      \
                                                                                                                                                               \
		::azo::rhi::backend_block_set * azo::rhi::detail_rhi::resolve_device_blocks(                                                                           \
			void *& deviceImpl, const ::azo::rhi::device_desc & desc, ::azo::rhi::error * error) AZO_NOEXCEPT                                                  \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->resolveDeviceBlocks(deviceImpl, desc, error);                                                   \
		}                                                                                                                                                      \
                                                                                                                                                               \
		::azo::rhi::graphics_api_id azo::rhi::device::get_graphics_api_id() const AZO_NOEXCEPT                                                                 \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->deviceGraphicsApiId(*this);                                                                     \
		}                                                                                                                                                      \
                                                                                                                                                               \
		void azo::rhi::unique_device::reset() AZO_NOEXCEPT                                                                                                     \
		{                                                                                                                                                      \
			::azo::rhi::detail_rhi::module_host_slot()->resetUniqueDevice(*this);                                                                              \
		}                                                                                                                                                      \
                                                                                                                                                               \
		::azo::rhi::shader_binding_disagreement azo::rhi::check_shader_binding_map(const ::azo::rhi::graphics_api_id api,                                      \
			const ::azo::rhi::binding_tier tier,                                                                                                               \
			const ::azo::rhi::shader_abi_layout & layout,                                                                                                      \
			const ::azo::rhi::shader_binding_map & map) AZO_NOEXCEPT                                                                                           \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->checkShaderBindingMap(api, tier, layout, map);                                                  \
		}                                                                                                                                                      \
                                                                                                                                                               \
		void azo::rhi::detail_rhi::release_undrivable_device(void * deviceImpl) AZO_NOEXCEPT                                                                   \
		{                                                                                                                                                      \
			::azo::rhi::detail_rhi::module_host_slot()->releaseUndrivableDevice(deviceImpl);                                                                   \
		}                                                                                                                                                      \
                                                                                                                                                               \
		std::filesystem::path azo::rhi::native::staged_vulkan_loader()                                                                                         \
		{                                                                                                                                                      \
			return ::azo::rhi::detail_rhi::module_host_slot()->stagedVulkanLoader();                                                                           \
		}
#else
	#define AZO_RHI_DETAIL_MODULE_FORWARDERS
#endif

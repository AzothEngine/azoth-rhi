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

#include "azoth/rhi/module/backend_module.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/core/debug/__assert/utilities.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/abi_stamp.hpp"
#include "azoth/rhi/module/entry_point.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint> // NOLINT
#include <mutex>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif
	#include "azoth/core/platform/win32/windows.hpp"
#else
	#include <dlfcn.h>
#endif

namespace azo::rhi
{
	namespace
	{

		[[nodiscard]] AZO_RHI_PROFILE_LOCKABLE_TYPE(spin_lock) & module_guard() AZO_NOEXCEPT
		{
			static AZO_RHI_PROFILE_LOCKABLE(spin_lock, s_Guard, "rhi.backendModules");

			return s_Guard;
		}

		[[nodiscard]] void * open_library(const char * path) AZO_NOEXCEPT
		{
#ifdef _WIN32
			return static_cast<void *>(::LoadLibraryA(path));
#else
			return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
		}

		void close_library(void * handle) AZO_NOEXCEPT
		{
			if (handle == nullptr)
			{
				return;
			}

#ifdef _WIN32
			AZO_DISCARD(::FreeLibrary(static_cast<HMODULE>(handle)));
#else
			AZO_DISCARD(dlclose(handle));
#endif
		}

		template <class Fn>
		requires std::is_pointer_v<Fn> && std::is_function_v<std::remove_pointer_t<Fn>>
		[[nodiscard]] Fn find_symbol(void * handle, const char * name) AZO_NOEXCEPT
		{
#ifdef _WIN32
			const FARPROC symbol = ::GetProcAddress(static_cast<HMODULE>(handle), name);
#else
			void * const symbol = dlsym(handle, name);
#endif
			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the loader returns an untyped symbol.
			return reinterpret_cast<Fn>(symbol);
		}

		rhi::result<void> register_for_module(graphics_api_registry & registry, const graphics_api_id id, const backend_create_info & createInfo) AZO_NOEXCEPT
		{
			return detail_rhi::registry_access::insert(registry, id, createInfo);
		}

		graphics_api_id device_api_for_module(const device & owner) AZO_NOEXCEPT
		{
			return owner.get_graphics_api_id();
		}

		void reset_for_module(unique_device & owner) AZO_NOEXCEPT
		{
			owner = unique_device{};
		}

		[[nodiscard]] const module_host & host_table() AZO_NOEXCEPT
		{
			static const module_host s_Host
			{
				.assertFailed			 = &azo::debug::report_host_assert,
				.registerBackend		 = &register_for_module,
				.acquireDeviceTag		 = &detail_rhi::acquire_device_tag,
				.releaseDeviceTag		 = &detail_rhi::release_device_tag,
				.profilerSlot			 = &detail_rhi::profiler_slot,
				.getClipSpace			 = &get_clip_space,
				.resolveDeviceBlocks	 = &detail_rhi::resolve_device_blocks,
				.deviceGraphicsApiId	 = &device_api_for_module,
				.resetUniqueDevice		 = &reset_for_module,
				.checkShaderBindingMap	 = &check_shader_binding_map,
				.releaseUndrivableDevice = &detail_rhi::release_undrivable_device,
				.stagedVulkanLoader		 = &native::staged_vulkan_loader,
			};

			return s_Host;
		}

		// Version zero is never a module ABI. A module that never writes its stamp keeps this one.
		[[nodiscard]] constexpr abi_stamp unwritten_stamp() AZO_NOEXCEPT
		{
			abi_stamp stamp{};
			stamp.moduleAbiVersion = 0;

			return stamp;
		}

		[[nodiscard]] rhi::error incompatible(const char * message) AZO_NOEXCEPT
		{
			return rhi::error{
				.code	 = error_code::eIncompatibleAbi,
				.message = message,
			};
		}

		[[nodiscard]] rhi::error stamp_mismatch_error(const abi_stamp & theirs) AZO_NOEXCEPT
		{
			const abi_stamp mine = current_abi_stamp();

			if (theirs == unwritten_stamp())
			{
				return incompatible("the module entry returned without writing its ABI stamp, so nothing it described was used");
			}

			if (theirs.moduleAbiVersion != mine.moduleAbiVersion)
			{
				return incompatible("the module stamped a module ABI other than this host's module ABI " AZO_RHI_MODULE_ABI_VERSION_STRING
									", so nothing it described was used");
			}

			if (theirs.pointerBits != mine.pointerBits)
			{
				return incompatible("the module was built for another pointer width, so nothing it described was used");
			}

			if (theirs.languageValue != mine.languageValue)
			{
				return incompatible(
					"the module was built with another C++ language version or exception or noexcept setting, so nothing it described was used");
			}

			if (theirs.standardLibrary != mine.standardLibrary)
			{
				return incompatible("the module was built against another C++ standard library ABI, so nothing it described was used");
			}

			return incompatible("the module was built against another AzothRHI version, so nothing it described was used");
		}

		[[nodiscard]] bool exports_entry_version(void * handle, const std::uint32_t version) AZO_NOEXCEPT
		{
			azo::array<char, 64> name{};
			const std::string_view prefix = ModuleEntryPointPrefix;
			std::copy(prefix.begin(), prefix.end(), name.begin());
			const std::to_chars_result written = std::to_chars(name.data() + prefix.size(), name.data() + name.size() - 1, version);
			if (written.ec != std::errc{})
			{
				return false;
			}

			return find_symbol<module_entry_point>(handle, name.data()) != nullptr;
		}

		// Only names are looked up here. An entry built for another module ABI is never called.
		[[nodiscard]] rhi::error missing_entry_error(void * handle) AZO_NOEXCEPT
		{
			if (find_symbol<module_entry_point>(handle, UnversionedModuleEntryPointName) != nullptr)
			{
				return incompatible(
					"the module was built for an older module ABI: it exports azoRhiDescribeModule, the entry point of module ABI 2 "
					"and older, and this host loads module ABI " AZO_RHI_MODULE_ABI_VERSION_STRING " through " AZO_RHI_MODULE_ENTRY_NAME
					", so nothing in it was called");
			}

			constexpr std::uint32_t VersionsProbed = 64;
			for (std::uint32_t version = ModuleAbiVersion + 1; version <= ModuleAbiVersion + VersionsProbed; ++version)
			{
				if (exports_entry_version(handle, version))
				{
					return incompatible("the module was built for a newer module ABI than this host's module ABI " AZO_RHI_MODULE_ABI_VERSION_STRING
										", so nothing in it was called");
				}
			}

			for (std::uint32_t version = 1; version < ModuleAbiVersion; ++version)
			{
				if (exports_entry_version(handle, version))
				{
					return incompatible("the module was built for an older module ABI than this host's module ABI " AZO_RHI_MODULE_ABI_VERSION_STRING
										", so nothing in it was called");
				}
			}

			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the module exports no " AZO_RHI_MODULE_ENTRY_NAME " entry point",
			};
		}

	} // namespace

	backend_module::backend_module(backend_module && other) AZO_NOEXCEPT
	{
		adopt(std::move(other));
	}

	backend_module & backend_module::operator=(backend_module && other) AZO_NOEXCEPT
	{
		if (this != &other)
		{
			AZO_DISCARD(unload());
			adopt(std::move(other));
		}

		return *this;
	}

	// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved): the members move one at a time and the handle through exchange.
	void backend_module::adopt(backend_module && other) AZO_NOEXCEPT
	{
		m_handle		  = std::exchange(other.m_handle, nullptr);
		m_names			  = std::move(other.m_names);
		m_entries		  = std::move(other.m_entries);
		m_path			  = std::move(other.m_path);
		m_liveObjectCount = std::exchange(other.m_liveObjectCount, nullptr);

		other.m_names.clear();
		other.m_entries.clear();
	}

	backend_module::~backend_module()
	{
		AZO_DISCARD(unload());
	}

	std::span<const backend_entry> backend_module::entries() const AZO_NOEXCEPT
	{
		return std::span<const backend_entry>{ m_entries.data(), m_entries.size() };
	}

	std::size_t backend_module::live_objects() const AZO_NOEXCEPT
	{
		return m_liveObjectCount != nullptr ? m_liveObjectCount() : 0;
	}

	bool backend_module::is_loaded() const AZO_NOEXCEPT
	{
		return m_handle != nullptr;
	}

	std::string_view backend_module::path() const AZO_NOEXCEPT
	{
		return m_path;
	}

	rhi::result<backend_module> backend_module::load(const std::string_view path)
	{
		AZO_RHI_PROFILE_ZONE("rhi.module.load");
		azo::string terminated(path);

		void * handle = nullptr;
		module_description description{ .stamp = unwritten_stamp() };

		{
			const std::scoped_lock guard(module_guard());

			handle = open_library(terminated.c_str());
			if (handle == nullptr)
			{
				return rhi::error{
					.code	 = error_code::eInvalidArgument,
					.message = "the module could not be loaded",
				};
			}

			auto * describe = find_symbol<module_entry_point>(handle, ModuleEntryPointName);
			if (describe == nullptr)
			{
				const rhi::error refused = missing_entry_error(handle);
				close_library(handle);
				return refused;
			}

			const bool described = describe(&host_table(), &description);

			if (!(description.stamp == current_abi_stamp()))
			{
				close_library(handle);
				return stamp_mismatch_error(description.stamp);
			}

			if (!described)
			{
				close_library(handle);
				return rhi::error{
					.code	 = error_code::eInvalidState,
					.message = "the module declined to describe itself",
				};
			}

			if (description.entries == nullptr || description.entryCount == 0)
			{
				close_library(handle);
				return rhi::error{
					.code	 = error_code::eInvalidState,
					.message = "the module described no backends",
				};
			}
		}

		backend_module loaded;
		loaded.m_handle			 = handle;
		loaded.m_path			 = std::move(terminated);
		loaded.m_liveObjectCount = description.liveObjectCount;

		loaded.m_names.reserve(description.entryCount * 2);
		loaded.m_entries.reserve(description.entryCount);

		for (std::size_t index = 0; index < description.entryCount; ++index)
		{
			const backend_entry & theirs = azo::unchecked_access(description.entries, index);

			loaded.m_names.emplace_back(theirs.canonicalName);
			loaded.m_names.emplace_back(theirs.displayName);
		}

		for (std::size_t index = 0; index < description.entryCount; ++index)
		{
			backend_entry mine = azo::unchecked_access(description.entries, index);

			mine.canonicalName = azo::rhi::detail_rhi::at(loaded.m_names, index * 2);
			mine.displayName   = azo::rhi::detail_rhi::at(loaded.m_names, (index * 2) + 1);
			loaded.m_entries.push_back(mine);
		}

		return loaded;
	}

	rhi::result<void> backend_module::unload()
	{
		AZO_RHI_PROFILE_ZONE("rhi.module.unload");
		const std::scoped_lock guard(module_guard());

		if (m_handle == nullptr)
		{
			return {};
		}

		if (live_objects() != 0)
		{
			return rhi::error{
				.code	 = error_code::eInvalidState,
				.message = "the module still has live objects, so it was not unloaded",
			};
		}

		m_entries.clear();
		m_names.clear();
		m_liveObjectCount = nullptr;

		close_library(std::exchange(m_handle, nullptr));

		return {};
	}

} // namespace azo::rhi

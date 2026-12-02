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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/debug/assert.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/entry_point.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint> // NOLINT
#include <span>
#include <string_view>
#include <utility>

namespace
{

	struct loadable_api final : azo::rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "studio.rhi.loadable";
		static constexpr std::string_view DisplayName	= "Studio Loadable";
		static constexpr azo::rhi::graphics_api_id Id	= azo::rhi::make_graphics_api_id(CanonicalName);
	};

	static_assert(azo::rhi::graphics_api_tag<loadable_api>);

	std::atomic<std::size_t> g_LiveInstances{ 0 };

	struct instance final
	{
		const azo::rhi::backend_object * object = nullptr;
	};

	azo::rhi::instance_api g_Table{};
	instance g_Instance{};

	[[nodiscard]] const void * query_interface(void * /*object*/, const azo::rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		using traits = azo::rhi::interface_traits<azo::rhi::instance_api>;
		if (id != traits::Id || minVersion > traits::Version)
		{
			return nullptr;
		}

		return &g_Table;
	}

	constexpr azo::rhi::backend_object Published{ .queryInterface = &query_interface };

	struct undrivable_device final
	{
		const azo::rhi::backend_object * object = nullptr;
	};

	azo::rhi::core_device_api g_UndrivableTable{};
	bool g_UndrivableDestroyed = false;

	[[nodiscard]] const void * query_undrivable(void * /*object*/, const azo::rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		using traits = azo::rhi::interface_traits<azo::rhi::core_device_api>;
		if (id != traits::Id || minVersion > traits::Version)
		{
			return nullptr;
		}

		return &g_UndrivableTable;
	}

	constexpr azo::rhi::backend_object PublishedUndrivable{ .queryInterface = &query_undrivable };

	void destroy_instance(void * /*impl*/) AZO_NOEXCEPT
	{
		g_LiveInstances.fetch_sub(1, std::memory_order_relaxed);
	}

	[[nodiscard]] azo::rhi::backend_create_info create_info() AZO_NOEXCEPT
	{
		azo::rhi::backend_create_info info{};
		info.info.canonicalName = loadable_api::CanonicalName;
		info.info.displayName	= loadable_api::DisplayName;
		info.createInstance		= [](const void *, azo::rhi::error *) AZO_NOEXCEPT
		{
			g_LiveInstances.fetch_add(1, std::memory_order_relaxed);
			g_Instance.object = &Published;
			return static_cast<void *>(&g_Instance);
		};

		return info;
	}

	azo::rhi::result<void> register_loadable(azo::rhi::graphics_api_registry & registry) AZO_NOEXCEPT
	{
		g_Table					 = azo::rhi::instance_api{};
		g_Table.getGraphicsApiId = [](void *) AZO_NOEXCEPT
		{
			return loadable_api::Id;
		};
		g_Table.enumerateAdapters = [](void *, const std::span<azo::rhi::adapter_info> adapters, std::uint32_t * count, azo::rhi::error *) AZO_NOEXCEPT
		{
			*count = 1;
			AZO_ENFORCE(adapters.size() <= 1, "the loadable backend reports one adapter");
			if (adapters.empty())
			{
				return true;
			}

			std::uint32_t tag = 0;
			if (!azo::rhi::detail_rhi::acquire_device_tag(tag))
			{
				return false;
			}

			azo::rhi::detail_rhi::release_device_tag(tag);

			azo::rhi::adapter_info & reported	= adapters.front();
			reported.deviceId					= tag;
			reported.vendorId					= std::to_underlying(azo::rhi::get_clip_space());
			reported.dedicatedSystemMemoryBytes = std::bit_cast<std::uintptr_t>(&azo::rhi::detail_rhi::profiler_slot());

			// The instance answers no device block query. The host's validation says so through the forwarder.
			void * notADevice = &g_Instance;
			azo::rhi::error refused{};
			const azo::rhi::backend_block_set * blocks = azo::rhi::detail_rhi::resolve_device_blocks(notADevice, azo::rhi::device_desc{}, &refused);
			reported.sharedSystemMemoryBytes = (blocks != nullptr ? 1ULL << 32U : 0ULL) | static_cast<std::uint64_t>(std::to_underlying(refused.code));

			const azo::rhi::shader_binding_disagreement disagreement =
				azo::rhi::check_shader_binding_map(loadable_api::Id, azo::rhi::binding_tier{}, azo::rhi::shader_abi_layout{}, azo::rhi::shader_binding_map{});
			reported.unifiedMemoryArchitecture = disagreement.wrongAbiVersion;
			reported.linkedAdapter			   = disagreement.found;

			// The host releases a device it could not drive through the module's own destroyDevice.
			g_UndrivableDestroyed = false;
			undrivable_device undrivable{ .object = &PublishedUndrivable };
			azo::rhi::detail_rhi::release_undrivable_device(&undrivable);
			if (!g_UndrivableDestroyed)
			{
				return false;
			}

			// Reaches the host's loader lookup. A missing host entry would crash here.
			AZO_DISCARD(azo::rhi::native::staged_vulkan_loader());

			// Destroying an empty handle still goes through the host's reset.
			{
				const azo::rhi::unique_device empty;
			}

			return true;
		};
		g_Table.createDevice = [](void *, const azo::rhi::device_desc &, azo::rhi::error *) AZO_NOEXCEPT
		{
			return static_cast<void *>(nullptr);
		};
		g_Table.destroyInstance = &destroy_instance;

		g_UndrivableTable				= azo::rhi::core_device_api{};
		g_UndrivableTable.destroyDevice = [](void *) AZO_NOEXCEPT
		{
			g_UndrivableDestroyed = true;
		};

		return registry.Register<loadable_api>(create_info());
	}

	[[nodiscard]] std::size_t live_objects() AZO_NOEXCEPT
	{
		return g_LiveInstances.load(std::memory_order_relaxed);
	}

	constinit azo::array<azo::rhi::backend_entry, 1> g_Entries{};

	[[nodiscard]] bool describe(azo::rhi::module_description & description) AZO_NOEXCEPT
	{
		g_Entries.at(0) = azo::rhi::backend_entry{
			.id			   = loadable_api::Id,
			.canonicalName = loadable_api::CanonicalName,
			.displayName   = loadable_api::DisplayName,
			.Register	   = &register_loadable,
			.rank		   = azo::rhi::backend_rank::eHardware,
		};

		description.entries			= g_Entries.data();
		description.entryCount		= g_Entries.size();
		description.liveObjectCount = &live_objects;

		return true;
	}

} // namespace

AZO_RHI_DEFINE_MODULE(describe)

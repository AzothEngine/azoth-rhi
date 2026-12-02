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

#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/object_pool.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"

#include <cstdint> // NOLINT
#include <cstdio>
#include <span>
#include <string_view>

namespace
{

	struct consumer_api final : azo::rhi::graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "consumer.rhi.outoftree";
		static constexpr std::string_view DisplayName	= "Out Of Tree Consumer";
		static constexpr azo::rhi::graphics_api_id Id	= azo::rhi::make_graphics_api_id(CanonicalName);
	};

	static_assert(azo::rhi::graphics_api_tag<consumer_api>);

	struct instance final
	{
		const azo::rhi::backend_object * object = nullptr;
	};

	azo::rhi::instance_api g_Table{};
	instance g_Instance{};
	bool g_Destroyed = false;

	[[nodiscard]] const void * query_interface(void *, const azo::rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		using traits = azo::rhi::interface_traits<azo::rhi::instance_api>;

		return (id == traits::Id && minVersion <= traits::Version) ? &g_Table : nullptr;
	}

	constexpr azo::rhi::backend_object Published{ .queryInterface = &query_interface };

	azo::rhi::result<void> register_consumer(azo::rhi::graphics_api_registry & registry) AZO_NOEXCEPT
	{
		g_Table					 = azo::rhi::instance_api{};
		g_Table.getGraphicsApiId = [](void *) AZO_NOEXCEPT
		{
			return consumer_api::Id;
		};
		g_Table.enumerateAdapters = [](void *, std::span<azo::rhi::adapter_info>, std::uint32_t *, azo::rhi::error *) AZO_NOEXCEPT
		{
			return false;
		};
		g_Table.createDevice = [](void *, const azo::rhi::device_desc &, azo::rhi::error *) AZO_NOEXCEPT
		{
			return static_cast<void *>(nullptr);
		};
		g_Table.destroyInstance = [](void *) AZO_NOEXCEPT
		{
			g_Destroyed = true;
		};

		azo::rhi::backend_create_info info{};
		info.info.canonicalName = consumer_api::CanonicalName;
		info.info.displayName	= consumer_api::DisplayName;
		info.createInstance		= [](const void *, azo::rhi::error *) AZO_NOEXCEPT
		{
			g_Instance.object = &Published;
			return static_cast<void *>(&g_Instance);
		};

		return registry.Register<consumer_api>(info);
	}

	struct tag final
	{
	};

	struct payload final
	{
		int value = 0;
	};

	[[nodiscard]] bool exercise_the_toolkit()
	{
		azo::spin_lock lock;
		lock.lock();
		lock.unlock();

		azo::vector<int> numbers;
		numbers.push_back(7);

		azo::rhi::slot_map<tag, payload> slots;
		slots.rebind(1);
		const auto handle = slots.store(payload{ .value = 8 });

		azo::rhi::detail_rhi::typed_object_pool<payload> pool{ 8 };
		payload * pooled = pool.New(payload{ .value = 9 });

		return numbers.size() == 1 && handle.is_valid() && pooled != nullptr && pooled->value == 9;
	}

} // namespace

int main()
{
	if (!exercise_the_toolkit())
	{
		std::puts("the backend SDK toolkit did not behave");
		return 1;
	}

	azo::rhi::backend_selection backends
	{
		azo::rhi::backend_preference{
			.requested		  = "outoftree",
			.includeAvailable = false,
		},
	};

	const azo::rhi::result<void> added = backends.add(azo::rhi::backend_entry{
		.id			   = consumer_api::Id,
		.canonicalName = consumer_api::CanonicalName,
		.displayName   = consumer_api::DisplayName,
		.Register	   = &register_consumer,
	});

	if (!added)
	{
		std::puts("the out of tree backend was refused registration");
		return 1;
	}

	{
		const azo::rhi::result<azo::rhi::unique_instance> instance = backends.create_instance();
		if (!instance)
		{
			std::puts("the out of tree backend could not bring up an instance");
			return 1;
		}

		if (instance.value().get().get_graphics_api_id() != consumer_api::Id)
		{
			std::puts("the selection reached a backend other than the one registered");
			return 1;
		}
	}

	if (!g_Destroyed)
	{
		std::puts("the instance was not taken back down");
		return 1;
	}

	std::puts("out of tree backend: registered, created, and released through installed headers only");

	return 0;
}

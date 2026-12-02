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

#include "azoth/rhi/device/selection.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/platform/env.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"

#include "__backends/registration.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	namespace
	{

		constexpr std::size_t MaxAvailableBackends = 5;

		struct available_table final
		{
			azo::array<backend_entry, MaxAvailableBackends> entries{};
			std::size_t count = 0;

			constexpr void add(const backend_entry & entry) AZO_NOEXCEPT
			{
				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				entries[count] = entry;
				++count;
			}

			constexpr void sort_by_rank() AZO_NOEXCEPT
			{
				// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				for (std::size_t index = 1; index < count; ++index)
				{
					const backend_entry entry = entries[index];

					std::size_t at = index;
					while (at > 0 && entries[at - 1].rank > entry.rank)
					{
						entries[at] = entries[at - 1];
						--at;
					}

					entries[at] = entry;
				}
				// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			}
		};

		[[nodiscard]] consteval available_table make_available_table()
		{
			available_table table;

#ifdef AZOTH_RHI_BACKEND_METAL4
			table.add(make_backend_entry<metal4_api>(&register_metal4_backend));
#endif

#ifdef AZOTH_RHI_BACKEND_METAL
			table.add(make_backend_entry<metal_api>(&register_metal_backend));
#endif

#ifdef AZOTH_RHI_BACKEND_D3D12
			table.add(make_backend_entry<d3d12_api>(&register_d3d12_backend));
#endif

#ifdef AZOTH_RHI_BACKEND_VULKAN
			table.add(make_backend_entry<vulkan_api>(&register_vulkan_backend));
#endif

			table.add(make_backend_entry<null_api>(&register_null_backend, backend_rank::eFallback));

			table.sort_by_rank();
			return table;
		}

		constexpr available_table AvailableTable = make_available_table();

		struct resolved_request final
		{
			std::string name;

			bool asked = false;
		};

		[[nodiscard]] resolved_request resolve_requested_name(const backend_preference & preference)
		{
			if (preference.requested != nullptr && *preference.requested != '\0')
			{
				return resolved_request{
					.name  = preference.requested,
					.asked = true,
				};
			}

			if (preference.consultEnvironment)
			{
				if (std::optional<std::string> fromEnvironment = azo::getdevenv("AZOTH_RHI_BACKEND"); fromEnvironment && !fromEnvironment->empty())
				{
					return resolved_request{
						.name  = std::move(*fromEnvironment),
						.asked = true,
					};
				}
			}

			return resolved_request{
				.name  = AZOTH_RHI_BACKEND_DEFAULT,
				.asked = false,
			};
		}

		[[nodiscard]] backend_request resolve_request(const backend_preference & preference)
		{
			if (preference.request == backend_request::eForce || !preference.consultEnvironment)
			{
				return preference.request;
			}

			return azo::getdevenv_flag("AZOTH_RHI_BACKEND_FORCE") ? backend_request::eForce : backend_request::eTry;
		}

		[[nodiscard]] bool name_refers_to(const std::string_view name, const std::string_view canonicalName) AZO_NOEXCEPT
		{
			return name == canonicalName || name == short_api_name(canonicalName);
		}

		constinit std::atomic<const static_backend_registration *> g_SelfRegistered{ nullptr };

		void sort_for_reproducible_order(azo::small_vector<backend_entry, 4> & entries)
		{
			std::ranges::sort(entries,
				[](const backend_entry & lhs, const backend_entry & rhs)
				{
					return lhs.rank != rhs.rank ? lhs.rank < rhs.rank : lhs.canonicalName < rhs.canonicalName;
				});
		}

	} // namespace

	static_backend_registration::static_backend_registration(const backend_entry & entry) AZO_NOEXCEPT
		: m_entry(entry),
		  m_next(g_SelfRegistered.load(std::memory_order_relaxed))
	{

		while (!g_SelfRegistered.compare_exchange_weak(m_next, this, std::memory_order_release, std::memory_order_relaxed))
		{
		}
	}

	const backend_entry & static_backend_registration::entry() const AZO_NOEXCEPT
	{
		return m_entry;
	}

	const static_backend_registration * static_backend_registration::next() const AZO_NOEXCEPT
	{
		return m_next;
	}

	const static_backend_registration * self_registered_backends() AZO_NOEXCEPT
	{
		return g_SelfRegistered.load(std::memory_order_acquire);
	}

	std::span<const backend_entry> available_backends() AZO_NOEXCEPT
	{
		return std::span{ AvailableTable.entries.data(), AvailableTable.count };
	}

	const backend_entry * find_available_backend(const std::string_view name) AZO_NOEXCEPT
	{
		for (const backend_entry & entry : available_backends())
		{
			if (name_refers_to(name, entry.canonicalName))
			{
				return &entry;
			}
		}

		return nullptr;
	}

	const backend_entry * find_available_backend(const graphics_api_id id) AZO_NOEXCEPT
	{
		for (const backend_entry & entry : available_backends())
		{
			if (entry.id == id)
			{
				return &entry;
			}
		}

		return nullptr;
	}

	rhi::result<void> graphics_api_registry::insert(const graphics_api_id id, const backend_create_info & createInfo)
	{
		if (is_registered(id))
		{
			return rhi::error{
				.code	 = error_code::eInvalidState,
				.message = "graphics API backend already registered",
			};
		}

		backend_create_info entry = createInfo;
		entry.info.id			  = id;

		m_entries.push_back(entry);
		m_infos.push_back(entry.info);

		return {};
	}

	rhi::result<void> register_backend(graphics_api_registry & registry, const graphics_api_id id)
	{
		const backend_entry * entry = find_available_backend(id);
		if (entry == nullptr || entry->Register == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "this build compiled no backend in for that graphics API",
			};
		}

		return entry->Register(registry);
	}

	backend_selection::backend_selection(const backend_preference & preference) : m_includeNull(preference.includeNull), m_request(resolve_request(preference))
	{
		resolved_request requested		 = resolve_requested_name(preference);
		m_requestedName					 = std::move(requested.name);
		m_wasAskedFor					 = requested.asked;

		if (preference.includeAvailable)
		{
			add_available();
		}
	}

	backend_selection::backend_selection(backend_selection && other) AZO_NOEXCEPT
	{
		const std::scoped_lock guard(other.m_guard);

		m_registry		 = std::move(other.m_registry);
		m_preferred		 = std::move(other.m_preferred);
		m_preferredApis	 = std::move(other.m_preferredApis);
		m_requestedName	 = std::move(other.m_requestedName);
		m_wasAskedFor	 = other.m_wasAskedFor;
		m_honoredRequest = other.m_honoredRequest;
		m_includeNull	 = other.m_includeNull;
		m_request		 = other.m_request;
	}

	backend_selection & backend_selection::operator=(backend_selection && other) AZO_NOEXCEPT
	{
		if (this == &other)
		{
			return *this;
		}

		const std::scoped_lock guard(other.m_guard);

		m_registry		 = std::move(other.m_registry);
		m_preferred		 = std::move(other.m_preferred);
		m_preferredApis	 = std::move(other.m_preferredApis);
		m_requestedName	 = std::move(other.m_requestedName);
		m_wasAskedFor	 = other.m_wasAskedFor;
		m_honoredRequest = other.m_honoredRequest;
		m_includeNull	 = other.m_includeNull;
		m_request		 = other.m_request;

		return *this;
	}

	rhi::result<void> backend_selection::addOne(const backend_entry & entry)
	{
		if (entry.Register == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "backend_selection was handed an entry with no registration entry point",
			};
		}

		const std::size_t before		   = registeredCount();
		const rhi::result<void> registered = entry.Register(m_registry);
		if (!registered)
		{
			return registered;
		}

		recordFrom(before);

		return {};
	}

	std::span<const backend_info> backend_selection::preferred() const AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_guard);

		return std::span<const backend_info>{ m_preferred.data(), m_preferred.size() };
	}

	std::span<const graphics_api_id> backend_selection::preferred_apis() const AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_guard);

		return std::span<const graphics_api_id>{ m_preferredApis.data(), m_preferredApis.size() };
	}

	bool backend_selection::is_empty() const AZO_NOEXCEPT
	{
		const std::scoped_lock guard(m_guard);

		return m_preferred.empty();
	}

	std::string_view backend_selection::requested_name() const AZO_NOEXCEPT
	{
		return m_requestedName;
	}

	bool backend_selection::honored_request() const AZO_NOEXCEPT
	{
		return m_honoredRequest;
	}

	backend_request backend_selection::request() const AZO_NOEXCEPT
	{
		return m_request;
	}

	graphics_api_registry & backend_selection::registry() AZO_NOEXCEPT
	{
		return m_registry;
	}

	const graphics_api_registry & backend_selection::registry() const AZO_NOEXCEPT
	{
		return m_registry;
	}

	std::size_t backend_selection::registeredCount() const AZO_NOEXCEPT
	{
		return m_registry.enumerate_backends().size();
	}

	rhi::result<void> backend_selection::add(const backend_entry & entry)
	{
		const std::scoped_lock guard(m_guard);

		return addOne(entry);
	}

	rhi::result<void> backend_selection::add_all(const std::span<const backend_entry> entries)
	{
		const std::scoped_lock guard(m_guard);

		rhi::result<void> firstFailure;

		for (const backend_entry & entry : entries)
		{
			const rhi::result<void> added = addOne(entry);
			if (!added && firstFailure)
			{
				firstFailure = added.get_error();
			}
		}

		return firstFailure;
	}

	void backend_selection::take(const backend_entry & entry, rhi::result<void> & firstFailure)
	{
		if (m_registry.is_registered(entry.id))
		{
			return;
		}

		const bool unwantedFallback = !m_includeNull && entry.rank == backend_rank::eFallback && !name_refers_to(m_requestedName, entry.canonicalName);
		if (unwantedFallback)
		{
			return;
		}

		const bool notTheOneAskedFor = m_request == backend_request::eForce && m_wasAskedFor && !name_refers_to(m_requestedName, entry.canonicalName);
		if (notTheOneAskedFor)
		{
			return;
		}

		if (const rhi::result<void> added = addOne(entry); !added && firstFailure)
		{
			firstFailure = added.get_error();
		}
	}

	rhi::result<void> backend_selection::addInOrder(const std::span<const backend_entry> entries)
	{
		rhi::result<void> firstFailure;

		const auto named = std::ranges::find_if(entries,
			[this](const backend_entry & entry)
			{
				return name_refers_to(m_requestedName, entry.canonicalName);
			});

		if (named != entries.end())
		{
			take(*named, firstFailure);
		}

		for (const backend_entry & entry : entries)
		{
			take(entry, firstFailure);
		}

		return firstFailure;
	}

	rhi::result<void> backend_selection::add_available()
	{
		const std::scoped_lock guard(m_guard);

		return addInOrder(available_backends());
	}

	rhi::result<void> backend_selection::add_self_registered()
	{
		const std::scoped_lock guard(m_guard);

		azo::small_vector<backend_entry, 4> registered;
		for (const static_backend_registration * node = self_registered_backends(); node != nullptr; node = node->next())
		{
			registered.push_back(node->entry());
		}

		sort_for_reproducible_order(registered);

		return addInOrder(registered);
	}

	rhi::result<void> backend_selection::add_module(const std::span<const backend_entry> entries)
	{
		const std::scoped_lock guard(m_guard);

		azo::small_vector<backend_entry, 4> fromModule(entries.begin(), entries.end());
		sort_for_reproducible_order(fromModule);

		return addInOrder(fromModule);
	}

	rhi::result<void> backend_selection::add_catalog()
	{
		AZO_RHI_PROFILE_ZONE("rhi.selection.addCatalog");

		const std::scoped_lock guard(m_guard);

		azo::small_vector<backend_entry, 4> catalog;
		for (const static_backend_registration * node = self_registered_backends(); node != nullptr; node = node->next())
		{
			catalog.push_back(node->entry());
		}

		const std::size_t selfRegistered = catalog.size();

		for (const backend_entry & entry : available_backends())
		{
			const std::span<const backend_entry> mine{ catalog.data(), selfRegistered };
			const bool shadowed = std::ranges::any_of(mine,
				[&entry](const backend_entry & ours)
				{
					return ours.id == entry.id;
				});

			if (!shadowed)
			{
				catalog.push_back(entry);
			}
		}

		sort_for_reproducible_order(catalog);

		return addInOrder(catalog);
	}

	void backend_selection::recordFrom(const std::size_t firstNew)
	{
		for (std::size_t index = firstNew; index < registeredCount(); ++index)
		{
			record(azo::rhi::detail_rhi::at(m_registry.enumerate_backends(), index));
		}
	}

	void backend_selection::record(const backend_info & info)
	{
		const bool matchesRequest = !m_honoredRequest && name_refers_to(m_requestedName, info.canonicalName);
		if (matchesRequest)
		{
			m_honoredRequest = true;
		}

		if (matchesRequest && m_wasAskedFor)
		{
			m_preferred.insert(m_preferred.begin(), info);
			m_preferredApis.insert(m_preferredApis.begin(), info.id);
			return;
		}

		m_preferred.push_back(info);
		m_preferredApis.push_back(info.id);
	}

	rhi::result<unique_instance> backend_selection::create_instance(const instance_desc & desc)
	{
		AZO_RHI_PROFILE_ZONE("rhi.selection.createInstance");

		azo::small_vector<graphics_api_id, 4> order;
		{
			const std::scoped_lock guard(m_guard);
			order = m_preferredApis;
		}

		return azo::rhi::create_instance(m_registry, order, desc);
	}

	rhi::result<unique_device> backend_selection::create_device(const device_desc & desc)
	{
		AZO_RHI_PROFILE_ZONE("rhi.selection.createDevice");

		azo::small_vector<graphics_api_id, 4> order;
		{
			const std::scoped_lock guard(m_guard);
			order = m_preferredApis;
		}

		return azo::rhi::create_device(m_registry, order, desc);
	}

	rhi::result<unique_instance> backend_selection::create_instance(const graphics_api_id api, const instance_desc & desc)
	{
		const azo::array only{ api };

		return azo::rhi::create_instance(m_registry, only, desc);
	}

	rhi::result<unique_device> backend_selection::create_device(const graphics_api_id api, const device_desc & desc)
	{
		const azo::array only{ api };

		return azo::rhi::create_device(m_registry, only, desc);
	}

} // namespace azo::rhi

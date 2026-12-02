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

#include "azoth/rhi/validation/registry.hpp"

#include "azoth/core/atomic/min_max.hpp"
#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/core/stl/allocator.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace azo::rhi::validation
{
	struct handle_registry::table::slot final
	{
		std::atomic<std::uint32_t> index{ InvalidHandleIndex };
		std::atomic<std::uint32_t> generation{ 0 };
		std::atomic<bool> live{ false };
		resource_record record;
	};

	bool handle_registry::table::identifies(const table::slot & slot, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
	{
		return slot.index.load(std::memory_order_acquire) == index && slot.generation.load(std::memory_order_acquire) == generation;
	}

	template <class Self>
	auto handle_registry::table::at(Self & self, const std::uint32_t index) AZO_NOEXCEPT -> std::conditional_t<std::is_const_v<Self>, const slot *, slot *>
	{
		if (index >= self.m_count.load(std::memory_order_acquire))
		{
			return nullptr;
		}

		const std::uint32_t chunk = detail_rhi::chunk_of_slot(index);
		slot * slots			  = azo::rhi::detail_rhi::at(self.m_chunks, chunk).load(std::memory_order_acquire);

		return slots != nullptr ? slots + (index - detail_rhi::slot_chunk_base(chunk)) : nullptr; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
	}

	template <class Self>
	auto handle_registry::table::find(Self & self, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		-> std::conditional_t<std::is_const_v<Self>, const resource_record *, resource_record *>
	{
		auto * slot = at(self, detail_rhi::slot_of_index(index));
		if (slot == nullptr || !slot->live.load(std::memory_order_acquire))
		{
			return nullptr;
		}

		return identifies(*slot, index, generation) ? &slot->record : nullptr;
	}

	resource_record * handle_registry::table::claim(const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
	{
		table::slot * slot = ensureSlot(detail_rhi::slot_of_index(index));
		if (slot == nullptr)
		{
			return nullptr;
		}

		slot->index.store(index, std::memory_order_relaxed);
		slot->generation.store(generation, std::memory_order_relaxed);

		slot->record.use.store(0, std::memory_order_relaxed);
		slot->record.useKnown.store(false, std::memory_order_relaxed);
		slot->record.owner.store(0, std::memory_order_relaxed);
		slot->record.owned.store(false, std::memory_order_relaxed);
		slot->record.detail.store(0, std::memory_order_relaxed);
		slot->record.format.store(0, std::memory_order_relaxed);
		slot->record.origin.store(0, std::memory_order_relaxed);

		if (!slot->live.exchange(true, std::memory_order_release))
		{
			m_live.fetch_add(1, std::memory_order_relaxed);
		}

		return &slot->record;
	}

	resource_record * handle_registry::table::find(const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
	{
		return find(*this, index, generation);
	}

	const resource_record * handle_registry::table::find(const std::uint32_t index, const std::uint32_t generation) const AZO_NOEXCEPT
	{
		return find(*this, index, generation);
	}

	bool handle_registry::table::retire(const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
	{
		table::slot * slot = at(*this, detail_rhi::slot_of_index(index));
		if (slot == nullptr || !identifies(*slot, index, generation))
		{
			return false;
		}

		if (!slot->live.exchange(false, std::memory_order_release))
		{
			return false;
		}

		m_live.fetch_sub(1, std::memory_order_relaxed);

		return true;
	}

	bool handle_registry::table::restore(const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
	{
		table::slot * slot = at(*this, detail_rhi::slot_of_index(index));
		if (slot == nullptr || !identifies(*slot, index, generation))
		{
			return false;
		}

		if (slot->live.exchange(true, std::memory_order_release))
		{
			return false;
		}

		m_live.fetch_add(1, std::memory_order_relaxed);

		return true;
	}

	std::size_t handle_registry::table::retire_from(const std::uint64_t origin) AZO_NOEXCEPT
	{
		if (origin == 0)
		{
			return 0;
		}

		const std::uint32_t reach = m_count.load(std::memory_order_acquire);
		std::size_t retired		  = 0;

		for (std::uint32_t index = 0; index < reach; ++index)
		{
			table::slot * slot = at(*this, index);
			if (slot == nullptr || slot->record.origin.load(std::memory_order_relaxed) != origin)
			{
				continue;
			}

			if (slot->live.exchange(false, std::memory_order_release))
			{
				m_live.fetch_sub(1, std::memory_order_relaxed);
				++retired;
			}
		}

		return retired;
	}

	std::size_t handle_registry::table::live_count() const AZO_NOEXCEPT
	{
		return m_live.load(std::memory_order_relaxed);
	}

	void handle_registry::table::release() AZO_NOEXCEPT
	{
		for (std::uint32_t chunk = 0; chunk < detail_rhi::MaxSlotChunks; ++chunk)
		{
			slot * slots = azo::rhi::detail_rhi::at(m_chunks, chunk).load(std::memory_order_relaxed);
			if (slots == nullptr)
			{
				continue;
			}

			const std::uint32_t size = detail_rhi::slot_chunk_size(chunk);
			std::destroy_n(slots, size);
			azo::heap_allocator{}.deallocate(slots, static_cast<std::size_t>(size) * sizeof(slot), alignof(slot));
			azo::rhi::detail_rhi::at(m_chunks, chunk).store(nullptr, std::memory_order_relaxed);
		}

		m_count.store(0, std::memory_order_relaxed);
		m_live.store(0, std::memory_order_relaxed);
	}

	handle_registry::table::slot * handle_registry::table::ensureSlot(const std::uint32_t index) AZO_NOEXCEPT
	{
		const std::uint32_t chunk = detail_rhi::chunk_of_slot(index);
		if (chunk >= detail_rhi::MaxSlotChunks)
		{
			return nullptr;
		}

		slot * slots = azo::rhi::detail_rhi::at(m_chunks, chunk).load(std::memory_order_acquire);
		if (slots == nullptr)
		{
			const std::uint32_t size = detail_rhi::slot_chunk_size(chunk);
			void * storage			 = azo::heap_allocator{}.allocate(static_cast<std::size_t>(size) * sizeof(slot), alignof(slot));
			if (storage == nullptr)
			{
				return nullptr;
			}

			auto * built = static_cast<slot *>(storage);
			std::uninitialized_value_construct_n(built, size);

			slots = nullptr;
			if (!azo::rhi::detail_rhi::at(m_chunks, chunk).compare_exchange_strong(slots, built, std::memory_order_release, std::memory_order_acquire))
			{
				std::destroy_n(built, size);
				azo::heap_allocator{}.deallocate(built, static_cast<std::size_t>(size) * sizeof(slot), alignof(slot));
			}
			else
			{
				slots = built;
			}
		}

		const std::uint32_t reach = detail_rhi::slot_chunk_base(chunk) + detail_rhi::slot_chunk_size(chunk);
		AZO_DISCARD(azo::atomic_fetch_max_explicit(&m_count, reach, std::memory_order_release));

		return slots + (index - detail_rhi::slot_chunk_base(chunk)); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
	}

	handle_registry::~handle_registry()
	{
		for (handle_registry::table & table : m_tables)
		{
			table.release();
		}
	}

	bool handle_registry::record(const registered_handle handle) AZO_NOEXCEPT
	{
		if (handle.index == InvalidHandleIndex)
		{
			return false;
		}

		return tableFor(handle.type).claim(handle.index, handle.generation) != nullptr;
	}

	resource_record * handle_registry::lookup(const registered_handle handle) AZO_NOEXCEPT
	{
		return tableFor(handle.type).find(handle.index, handle.generation);
	}

	const resource_record * handle_registry::lookup(const registered_handle handle) const AZO_NOEXCEPT
	{
		return tableFor(handle.type).find(handle.index, handle.generation);
	}

	bool handle_registry::is_live(const registered_handle handle) const AZO_NOEXCEPT
	{
		return lookup(handle) != nullptr;
	}

	bool handle_registry::retire(const registered_handle handle) AZO_NOEXCEPT
	{
		return tableFor(handle.type).retire(handle.index, handle.generation);
	}

	bool handle_registry::restore(const registered_handle handle) AZO_NOEXCEPT
	{
		return tableFor(handle.type).restore(handle.index, handle.generation);
	}

	std::size_t handle_registry::retire_from(const resource_type type, const std::uint64_t origin) AZO_NOEXCEPT
	{
		return tableFor(type).retire_from(origin);
	}

	std::size_t handle_registry::live_count(const resource_type type) const AZO_NOEXCEPT
	{
		return tableFor(type).live_count();
	}

	std::size_t handle_registry::live_count() const AZO_NOEXCEPT
	{
		std::size_t live = 0;
		for (std::size_t kind = 0; kind < ResourceTypeCount; ++kind)
		{
			live += live_count(static_cast<resource_type>(kind));
		}

		return live;
	}

	handle_registry::table & handle_registry::tableFor(const resource_type type) AZO_NOEXCEPT
	{
		return azo::rhi::detail_rhi::at(m_tables, static_cast<std::size_t>(std::to_underlying(type)));
	}

	const handle_registry::table & handle_registry::tableFor(const resource_type type) const AZO_NOEXCEPT
	{
		return azo::rhi::detail_rhi::at(m_tables, static_cast<std::size_t>(std::to_underlying(type)));
	}
} // namespace azo::rhi::validation

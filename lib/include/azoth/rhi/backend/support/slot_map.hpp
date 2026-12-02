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

#include "azoth/base/attr/force_inline.hpp"
#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/allocator.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/unchecked_access.hpp"
#include "azoth/core/stl/vector.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/handle.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace azo::rhi
{
	enum class slot_lifetime : std::uint8_t
	{
		eOwned,

		eSwapchainBorrowed,

		eAdopted, //!< The caller still owns the native object when the slot retires.
	};

	template <class Tag, class Payload>
	class slot_map final
	{
	public:
		using handle_type = azo::handle<Tag>;

		slot_map() = default;

		explicit slot_map(std::uint32_t deviceTag) AZO_NOEXCEPT : m_deviceTag(deviceTag) {}

		slot_map(const slot_map &)			   = delete;
		slot_map & operator=(const slot_map &) = delete;
		slot_map(slot_map &&)				   = delete;
		slot_map & operator=(slot_map &&)	   = delete;

		~slot_map()
		{
			reset();
		}

		void rebind(const std::uint32_t deviceTag) AZO_NOEXCEPT
		{
			reset();
			m_deviceTag = deviceTag;
		}

		[[nodiscard]] handle_type store(Payload payload)
		{
			if (!m_free.empty())
			{
				const std::uint32_t slotIndex = m_free.back();
				m_free.pop_back();

				slot_map::slot & slot = at(*this, slotIndex);
				slot.payload		  = std::move(payload);

				slot.live.store(true, std::memory_order_release);
				return handle_type{
					.index		= detail_rhi::compose_index(m_deviceTag, slotIndex),
					.generation = slot.generation.load(std::memory_order_relaxed),
				};
			}

			const std::uint32_t slotIndex = m_count.load(std::memory_order_relaxed);
			if (slotIndex >= detail_rhi::MaxSlotCount || !ensureChunkFor(slotIndex))
			{
				return handle_type{};
			}

			slot_map::slot & slot = at(*this, slotIndex);
			slot.generation.store(InitialGeneration, std::memory_order_relaxed);
			slot.payload = std::move(payload);
			slot.live.store(true, std::memory_order_release);

			m_count.store(slotIndex + 1, std::memory_order_release);

			return handle_type{
				.index		= detail_rhi::compose_index(m_deviceTag, slotIndex),
				.generation = InitialGeneration,
			};
		}

		[[nodiscard]] AZO_FORCE_INLINE Payload * resolve(handle_type handle, bool validate) AZO_NOEXCEPT
		{
			slot_map::slot * slot = find(*this, handle, validate);

			return slot != nullptr ? &slot->payload : nullptr;
		}

		[[nodiscard]] AZO_FORCE_INLINE const Payload * resolve(handle_type handle, bool validate) const AZO_NOEXCEPT
		{
			const slot_map::slot * slot = find(*this, handle, validate);

			return slot != nullptr ? &slot->payload : nullptr;
		}

		[[nodiscard]] bool retire(handle_type handle, bool validate) AZO_NOEXCEPT
		{
			slot_map::slot * slot = find(*this, handle, validate);
			if (slot == nullptr)
			{
				return false;
			}

			if (!slot->live.exchange(false, std::memory_order_acq_rel))
			{
				return false;
			}

			slot->generation.fetch_add(1, std::memory_order_release);

			AZO_DISCARD(detail_rhi::try_push_back(m_free, detail_rhi::slot_of_index(handle.index)));

			return true;
		}

		template <class Fn>
		// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): predicate runs once per live slot and forwarding would move from it.
		std::size_t retire_if(Fn && predicate)
		{
			const std::uint32_t count = m_count.load(std::memory_order_relaxed);
			std::size_t retired		  = 0;

			for (std::uint32_t index = 0; index < count; ++index)
			{
				slot_map::slot & slot = at(*this, index);
				if (!slot.live.load(std::memory_order_relaxed) || !predicate(std::as_const(slot.payload)))
				{
					continue;
				}

				slot.live.store(false, std::memory_order_release);
				slot.generation.fetch_add(1, std::memory_order_release);
				AZO_DISCARD(detail_rhi::try_push_back(m_free, index));
				++retired;
			}

			return retired;
		}

		template <class Fn>
		// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): fn runs once per live slot and forwarding would move from it.
		void for_each_live(Fn && fn)
		{
			const std::uint32_t count = m_count.load(std::memory_order_acquire);
			for (std::uint32_t index = 0; index < count; ++index)
			{
				slot_map::slot & slot = at(*this, index);
				if (slot.live.load(std::memory_order_acquire))
				{
					fn(slot.payload);
				}
			}
		}

		void reset() AZO_NOEXCEPT
		{
			const std::uint32_t count = m_count.load(std::memory_order_relaxed);
			for (std::uint32_t chunk = 0; chunk < detail_rhi::MaxSlotChunks; ++chunk)
			{
				slot * slots = detail_rhi::at(m_chunks, chunk);
				if (slots == nullptr)
				{
					continue;
				}

				const std::uint32_t base = detail_rhi::slot_chunk_base(chunk);
				const std::uint32_t size = detail_rhi::slot_chunk_size(chunk);
				std::destroy_n(slots, count > base ? (std::min)(size, count - base) : 0);
				azo::heap_allocator{}.deallocate(slots, static_cast<std::size_t>(size) * sizeof(slot), alignof(slot));
				detail_rhi::at(m_chunks, chunk) = nullptr;
			}

			m_count.store(0, std::memory_order_relaxed);
			m_free.clear();
		}

		[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT
		{
			const std::uint32_t count = m_count.load(std::memory_order_acquire);
			std::size_t live		  = 0;
			for (std::uint32_t index = 0; index < count; ++index)
			{
				if (at(*this, index).live.load(std::memory_order_acquire))
				{
					++live;
				}
			}

			return live;
		}

	private:
		static constexpr std::uint32_t InitialGeneration = 1;

		struct slot final
		{
			std::atomic<std::uint32_t> generation{ 0 };
			std::atomic<bool> live{ false };
			Payload payload{};
		};

		template <class Self>
		[[nodiscard]] AZO_FORCE_INLINE static auto & at(Self & self, const std::uint32_t slotIndex) AZO_NOEXCEPT
		{
			using slot_type			  = std::conditional_t<std::is_const_v<Self>, const slot, slot>;
			const std::uint32_t chunk = detail_rhi::chunk_of_slot(slotIndex);
			slot_type * slots		  = detail_rhi::at(self.m_chunks, chunk);

			return azo::unchecked_access(slots, slotIndex - detail_rhi::slot_chunk_base(chunk));
		}

		[[nodiscard]] bool ensureChunkFor(const std::uint32_t slotIndex) AZO_NOEXCEPT
		{
			const std::uint32_t chunk = detail_rhi::chunk_of_slot(slotIndex);
			if (chunk >= detail_rhi::MaxSlotChunks)
			{
				return false;
			}

			if (detail_rhi::at(m_chunks, chunk) != nullptr)
			{
				return true;
			}

			const std::uint32_t size = detail_rhi::slot_chunk_size(chunk);
			void * storage			 = azo::heap_allocator{}.allocate(static_cast<std::size_t>(size) * sizeof(slot), alignof(slot));
			if (storage == nullptr)
			{
				return false;
			}

			auto * slots = static_cast<slot *>(storage);
			std::uninitialized_value_construct_n(slots, size);
			detail_rhi::at(m_chunks, chunk) = slots;

			return true;
		}

		template <class Self>
		[[nodiscard]] AZO_FORCE_INLINE static auto find(Self & self, const handle_type handle, const bool validate) AZO_NOEXCEPT -> decltype(&at(self, 0))
		{
			if (detail_rhi::tag_of_index(handle.index) != self.m_deviceTag)
			{
				return nullptr;
			}

			const std::uint32_t slotIndex = detail_rhi::slot_of_index(handle.index);

			if (slotIndex >= self.m_count.load(std::memory_order_acquire))
			{
				return nullptr;
			}

			auto & slot = at(self, slotIndex);
			if (validate && (!slot.live.load(std::memory_order_acquire) || slot.generation.load(std::memory_order_acquire) != handle.generation))
			{
				return nullptr;
			}

			return &slot;
		}

		azo::array<slot *, detail_rhi::MaxSlotChunks> m_chunks{};
		std::atomic<std::uint32_t> m_count{ 0 };
		azo::vector<std::uint32_t> m_free;
		std::uint32_t m_deviceTag = 0;
	};
} // namespace azo::rhi

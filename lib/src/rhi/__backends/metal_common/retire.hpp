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

#include "azoth/base/attr/visible_type.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLAllocation.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLResidencySet.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace azo::rhi::metal_common
{

	inline constexpr std::size_t QueueTypeCount = static_cast<std::size_t>(std::to_underlying(queue_type::eCopy)) + 1;

	using commit_stamp = azo::array<std::uint64_t, QueueTypeCount>;

	[[nodiscard]] constexpr bool reached(const commit_stamp & done, const commit_stamp & after) AZO_NOEXCEPT
	{
		for (std::size_t queue = 0; queue < QueueTypeCount; ++queue)
		{
			if (done[queue] < after[queue]) // NOLINT(*-pro-bounds-constant-array-index)
			{
				return false;
			}
		}

		return true;
	}

	class retire_clock final
	{
	public:
		[[nodiscard]] bool create(MTL::Device * device) AZO_NOEXCEPT
		{
			for (NS::SharedPtr<MTL::SharedEvent> & event : m_completed)
			{
				event = NS::TransferPtr(device->newSharedEvent());
				if (event.get() == nullptr)
				{
					return false;
				}
			}

			return true;
		}

		[[nodiscard]] std::uint64_t commit(const queue_type queue) AZO_NOEXCEPT
		{
			return m_committed[index(queue)].fetch_add(1, std::memory_order_acq_rel) + 1; // NOLINT(*-pro-bounds-constant-array-index)
		}

		[[nodiscard]] MTL::SharedEvent * completed_event(const queue_type queue) const AZO_NOEXCEPT
		{
			return m_completed[index(queue)].get(); // NOLINT(*-pro-bounds-constant-array-index)
		}

		[[nodiscard]] commit_stamp committed() const AZO_NOEXCEPT
		{
			commit_stamp stamp{};
			for (std::size_t queue = 0; queue < QueueTypeCount; ++queue)
			{
				stamp[queue] = m_committed[queue].load(std::memory_order_acquire); // NOLINT(*-pro-bounds-constant-array-index)
			}

			return stamp;
		}

		[[nodiscard]] commit_stamp completed() const AZO_NOEXCEPT
		{
			commit_stamp stamp{};
			for (std::size_t queue = 0; queue < QueueTypeCount; ++queue)
			{
				// NOLINTBEGIN(*-pro-bounds-constant-array-index)
				if (m_committed[queue].load(std::memory_order_acquire) != 0)
				{
					stamp[queue] = m_completed[queue]->signaledValue();
				}
				// NOLINTEND(*-pro-bounds-constant-array-index)
			}

			return stamp;
		}

	private:
		[[nodiscard]] static constexpr std::size_t index(const queue_type queue) AZO_NOEXCEPT
		{
			return static_cast<std::size_t>(std::to_underlying(queue));
		}

		azo::array<std::atomic<std::uint64_t>, QueueTypeCount> m_committed{};
		azo::array<NS::SharedPtr<MTL::SharedEvent>, QueueTypeCount> m_completed;
	};

	// Release needs an admission to remove an allocation from residency.
	class admission final
	{
	public:
		admission() = default;

	private:
		friend class residency_ledger;

		explicit admission(const MTL::Allocation * allocation) AZO_NOEXCEPT : m_allocation(allocation) {}

		const MTL::Allocation * m_allocation = nullptr;
	};

	struct AZO_RHI_API retired
	{
		virtual ~retired() = default;

		std::unique_ptr<retired> next;
		admission admitted{};
		retire_point safeAfter{};
		commit_stamp after{};
	};

	template <class Payload>
	struct AZO_ATTR_VISIBLE_TYPE retired_of final : retired
	{
		Payload payload{};
	};

	inline void drop(std::unique_ptr<retired> & head) AZO_NOEXCEPT
	{
		while (head != nullptr)
		{
			std::unique_ptr<retired> next = std::move(head->next);
			head						  = std::move(next);
		}
	}

	// No locks: every call runs under the RHI guard of this ledger's resource type.
	class residency_ledger final
	{
	public:
		residency_ledger()									   = default;
		residency_ledger(const residency_ledger &)			   = delete;
		residency_ledger & operator=(const residency_ledger &) = delete;
		residency_ledger(residency_ledger &&)				   = delete;
		residency_ledger & operator=(residency_ledger &&)	   = delete;

		~residency_ledger()
		{
			drop(m_head);
		}

		void bind(MTL::ResidencySet * set) AZO_NOEXCEPT
		{
			m_set = set;
		}

		// Failed slot creation must leave the residency set unchanged.
		template <class Table, class Slot>
		[[nodiscard]] auto store_admitted(Table & table, Slot slot, const MTL::Allocation * allocation)
		{
			const auto handle = table.store(std::move(slot));
			if (handle.is_valid())
			{
				table.resolve(handle, true)->admitted = admit(allocation);
			}

			return handle;
		}

		template <class Tag, class Payload>
		[[nodiscard]] bool retire(slot_map<Tag, Payload> & slots, const raw_handle raw, const destroy_desc & desc, const retire_clock & clock,
			std::atomic<std::uint64_t> & pendingRetire) AZO_NOEXCEPT
		{
			constexpr bool matchIdentity = true;
			const auto handle = typed<typename slot_map<Tag, Payload>::handle_type>(raw);
			Payload * const payload = slots.resolve(handle, matchIdentity);
			if (payload == nullptr)
			{
				return false;
			}

			admission admitted{};
			if constexpr (requires { payload->admitted; })
			{
				admitted = payload->admitted;
			}

			// Deferred entries without a timeline use this snapshot of queue commits.
			const commit_stamp after = clock.committed();
			if (desc.policy == destroy_policy::eRequireAlreadyIdle || (!desc.safeAfter.timeline.is_valid() && reached(clock.completed(), after)))
			{
				release(*payload, admitted);
			}
			else
			{
				pendingRetire.fetch_add(1, std::memory_order_relaxed);
				defer(*payload, admitted, desc.safeAfter, after);
			}

			return slots.retire(handle, matchIdentity);
		}

		template <class Payload>
		void release(Payload & payload, const admission admitted) AZO_NOEXCEPT
		{
			if (admitted.m_allocation != nullptr)
			{
				m_set->removeAllocation(admitted.m_allocation);
				m_set->commit();
			}

			[[maybe_unused]] const Payload gone = std::move(payload);
		}

		template <class Payload>
		void defer(Payload & payload, const admission admitted, const retire_point safeAfter, const commit_stamp & after) AZO_NOEXCEPT
		{
			auto node = std::make_unique<retired_of<Payload>>();
			node->payload	= std::move(payload);
			node->admitted	= admitted;
			node->safeAfter = safeAfter;
			node->after		= after;

			node->next = std::move(m_head);
			m_head	   = std::move(node);
			++m_pending;
		}

		template <class Covers>
		// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): covers runs once per entry and forwarding would move from it.
		std::size_t release_if(Covers && covers) AZO_NOEXCEPT
		{
			std::unique_ptr<retired> ready;
			std::size_t released			= 0;
			bool left						= false;
			std::unique_ptr<retired> * link = &m_head;
			while (*link != nullptr)
			{
				retired & entry = **link;
				if (!covers(std::as_const(entry.safeAfter), std::as_const(entry.after)))
				{
					link = &entry.next;
					continue;
				}

				if (entry.admitted.m_allocation != nullptr)
				{
					m_set->removeAllocation(entry.admitted.m_allocation);
					left = true;
				}

				std::unique_ptr<retired> taken = std::move(*link);
				*link						   = std::move(taken->next);
				taken->next					   = std::move(ready);
				ready						   = std::move(taken);
				++released;
			}

			if (left)
			{
				m_set->commit();
			}

			m_pending -= released;

			drop(ready);

			return released;
		}

		[[nodiscard]] std::size_t pending() const AZO_NOEXCEPT
		{
			return m_pending;
		}

	private:
		[[nodiscard]] admission admit(const MTL::Allocation * allocation) AZO_NOEXCEPT
		{
			if (allocation == nullptr || m_set == nullptr)
			{
				return {};
			}

			m_set->addAllocation(allocation);
			m_set->commit();
			m_set->requestResidency();

			return admission{ allocation };
		}

		MTL::ResidencySet * m_set = nullptr;
		std::unique_ptr<retired> m_head;
		std::size_t m_pending = 0;
	};

	template <class Device, class RetireSlot>
	[[nodiscard]] bool retire_resource(Device & device, const resource_type type, const raw_handle handle, const RetireSlot & retireSlot,
		rhi::error * error) AZO_NOEXCEPT
	{
		constexpr bool matchIdentity = true;

		if (type == resource_type::eTexture)
		{
			const auto * const slot = device.textures.resolve(typed<texture_handle>(handle), matchIdentity);
			if (slot != nullptr && slot->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a borrowed swapchain back buffer texture is not allowed");
			}
		}
		else if (type == resource_type::eTextureView)
		{
			const auto * const slot = device.textureViews.resolve(typed<texture_view_handle>(handle), matchIdentity);
			if (slot != nullptr && slot->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a borrowed swapchain back buffer view is not allowed");
			}
		}

		bool retired = false;
		switch (type)
		{
		case resource_type::eBuffer: retired = retireSlot(device.buffers); break;
		case resource_type::eTexture: retired = retireSlot(device.textures); break;
		case resource_type::eTextureView: retired = retireSlot(device.textureViews); break;
		case resource_type::eSampler: retired = retireSlot(device.samplers); break;
		case resource_type::eHeap: retired = retireSlot(device.heaps); break;
		case resource_type::eTimeline: retired = retireSlot(device.timelines); break;
		case resource_type::eBinarySemaphore: retired = retireSlot(device.binarySemaphores); break;
		case resource_type::eGraphicsPipeline: retired = retireSlot(device.graphicsPipelines); break;
		case resource_type::eComputePipeline: retired = retireSlot(device.computePipelines); break;
		case resource_type::eQueryPool: retired = retireSlot(device.queryPools); break;
		case resource_type::eDescriptorSet: retired = retireSlot(device.descriptorSets); break;
		case resource_type::eDescriptorSetLayout: retired = retireSlot(device.descriptorSetLayouts); break;
		case resource_type::ePipelineLayout: retired = retireSlot(device.pipelineLayouts); break;
		default: retired = device.tracked.retire(type, handle, matchIdentity); break;
		}

		return retired || fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed handle");
	}

	[[nodiscard]] inline auto completed_before(const commit_stamp & done) AZO_NOEXCEPT
	{
		return [done](const retire_point & safeAfter, const commit_stamp & after) AZO_NOEXCEPT
		{
			return !safeAfter.timeline.is_valid() && reached(done, after);
		};
	}

	[[nodiscard]] inline auto reached_on(const timeline_handle timeline, const std::uint64_t completedValue, const commit_stamp & done) AZO_NOEXCEPT
	{
		return [timeline, completedValue, done](const retire_point & safeAfter, const commit_stamp & after) AZO_NOEXCEPT
		{
			return safeAfter.timeline.is_valid() ? (safeAfter.timeline == timeline && safeAfter.value <= completedValue) : reached(done, after);
		};
	}

} // namespace azo::rhi::metal_common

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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/enums.hpp"

#include <atomic>
#include <cstdint>
#include <limits>

namespace azo::rhi
{
	enum class list_lifecycle : std::uint8_t
	{
		eFresh,
		eRecording,
		eEnded,
		eSubmitted, //!< Resubmission requires backend support and a completed prior submission.
	};

	/**
	 * \brief Atomic counter whose copies and moves snapshot the value without resetting the source.
	 */
	class bounded_count final
	{
	public:
		bounded_count() = default;

		bounded_count(const bounded_count & other) AZO_NOEXCEPT : m_count(other.load()) {}

		bounded_count & operator=(const bounded_count & other) AZO_NOEXCEPT
		{
			m_count.store(other.load(), std::memory_order_relaxed);

			return *this;
		}

		bounded_count(bounded_count && other) AZO_NOEXCEPT : m_count(other.load()) {}

		bounded_count & operator=(bounded_count && other) AZO_NOEXCEPT
		{
			return *this = other;
		}

		~bounded_count() = default;

		/**
		 * \brief Increments the count if it is below the supplied bound.
		 */
		[[nodiscard]] bool try_acquire(const std::uint32_t bound) AZO_NOEXCEPT
		{
			std::uint32_t held = m_count.load(std::memory_order_relaxed);
			while (held < bound)
			{
				if (m_count.compare_exchange_weak(held, held + 1, std::memory_order_acq_rel, std::memory_order_relaxed))
				{
					return true;
				}
			}

			return false;
		}

		/**
		 * \brief Increments the count unless it would overflow.
		 */
		[[nodiscard]] bool try_acquire() AZO_NOEXCEPT
		{
			return try_acquire((std::numeric_limits<std::uint32_t>::max)());
		}

		/**
		 * \brief Decrements the count if it is nonzero.
		 */
		[[nodiscard]] bool try_release() AZO_NOEXCEPT
		{
			std::uint32_t held = m_count.load(std::memory_order_relaxed);
			while (held > 0)
			{
				if (m_count.compare_exchange_weak(held, held - 1, std::memory_order_acq_rel, std::memory_order_relaxed))
				{
					return true;
				}
			}

			return false;
		}

		[[nodiscard]] std::uint32_t exchange(const std::uint32_t value) AZO_NOEXCEPT
		{
			return m_count.exchange(value, std::memory_order_acq_rel);
		}

		[[nodiscard]] std::uint32_t load() const AZO_NOEXCEPT
		{
			return m_count.load(std::memory_order_acquire);
		}

	private:
		std::atomic<std::uint32_t> m_count{ 0 };
	};

	inline constexpr auto MapCountWouldOverflow = "map of a buffer whose outstanding map count would overflow";

	inline constexpr auto SubmitOfRecordingList = "submit of a command list that is still recording, so end was never called on it";

	inline constexpr auto SubmitOfNeverBegunList = "submit of a command list that was never begun, so it carries no recorded work";

	inline constexpr auto SubmitOfSubmittedList = "submit of a command list that was already submitted, so begin it again before submitting it again";

	inline constexpr auto ResetOfPoolWithRunningList =
		"reset of a command pool holding a command list that is still executing, so wait for that work to complete first";

	inline constexpr auto SubmitOfPendingList =
		"submit of a command list whose earlier submission is still executing, so wait for that submission to complete first";

	/**
	 * \brief Returns nullptr when submission is allowed.
	 */
	[[nodiscard]] constexpr const char * submit_refusal_for(
		const list_lifecycle lifecycle, const bool backendResubmits, const bool earlierSubmitPending) AZO_NOEXCEPT
	{
		switch (lifecycle)
		{
		case list_lifecycle::eFresh:	 return SubmitOfNeverBegunList;
		case list_lifecycle::eRecording: return SubmitOfRecordingList;
		case list_lifecycle::eSubmitted:
			if (!backendResubmits)
			{
				return SubmitOfSubmittedList;
			}

			return earlierSubmitPending ? SubmitOfPendingList : nullptr;
		case list_lifecycle::eEnded: break;
		}

		return nullptr;
	}

	enum class record_scope : std::uint8_t
	{
		eAnywhere, //!< Valid inside or outside a render pass while the list is recording.
		eInsideRendering,
		eOutsideRendering,
	};

	inline constexpr auto RecordIntoClosedList = "a command recorded into a command list that is not between begin and end";

	inline constexpr auto RecordOutsideRendering = "a command that only a rendering scope takes was recorded outside one";

	inline constexpr auto RecordInsideRendering = "a command recorded inside a rendering scope, which has to be recorded between passes";

	/**
	 * \brief Returns nullptr when the command can be recorded in this scope.
	 */
	[[nodiscard]] constexpr const char * record_refusal_for(const list_lifecycle lifecycle, const bool rendering, const record_scope scope) AZO_NOEXCEPT
	{
		if (lifecycle != list_lifecycle::eRecording)
		{
			return RecordIntoClosedList;
		}

		if (scope == record_scope::eInsideRendering && !rendering)
		{
			return RecordOutsideRendering;
		}

		return scope == record_scope::eOutsideRendering && rendering ? RecordInsideRendering : nullptr;
	}

	static_assert(record_refusal_for(list_lifecycle::eRecording, false, record_scope::eAnywhere) == nullptr);
	static_assert(record_refusal_for(list_lifecycle::eEnded, true, record_scope::eInsideRendering) == RecordIntoClosedList);
	static_assert(record_refusal_for(list_lifecycle::eFresh, false, record_scope::eAnywhere) == RecordIntoClosedList);
	static_assert(record_refusal_for(list_lifecycle::eSubmitted, false, record_scope::eAnywhere) == RecordIntoClosedList);
	static_assert(record_refusal_for(list_lifecycle::eRecording, false, record_scope::eInsideRendering) == RecordOutsideRendering);
	static_assert(record_refusal_for(list_lifecycle::eRecording, true, record_scope::eOutsideRendering) == RecordInsideRendering);

	/**
	 * \brief Returns the first refusal or nullptr. Skips null lists and lists without a record. pending tells if an earlier submission still runs.
	 */
	template <typename Lists, typename RecordOf, typename Pending>
	[[nodiscard]] const char * submit_refusal_for_lists(const Lists & lists, const bool backendResubmits, RecordOf recordOf, Pending pending)
	{
		for (const auto * list : lists)
		{
			if (list == nullptr)
			{
				continue;
			}

			const auto * record = recordOf(*list);
			if (record == nullptr)
			{
				continue;
			}

			if (const char * refusal = submit_refusal_for(record->lifecycle, backendResubmits, pending(*record)); refusal != nullptr)
			{
				return refusal;
			}
		}

		return nullptr;
	}

	inline constexpr auto OpenListBudgetExhausted =
		"too many command lists are begun and not yet submitted on this queue, so submit or reset one before beginning another";

	/**
	 * \brief Limits open command list counts separately for each queue type.
	 */
	class open_list_budget final
	{
	public:
		/**
		 * \brief Call before concurrent use.
		 */
		void set_bound(const std::uint32_t bound) AZO_NOEXCEPT
		{
			m_bound = bound;
		}

		[[nodiscard]] bool try_open(const queue_type type) AZO_NOEXCEPT
		{
			return countFor(type).try_acquire(m_bound);
		}

		/**
		 * \brief Releases one open slot without decrementing below zero.
		 */
		void close(const queue_type type) AZO_NOEXCEPT
		{
			AZO_DISCARD(countFor(type).try_release());
		}

		[[nodiscard]] std::uint32_t open(const queue_type type) const AZO_NOEXCEPT
		{
			return countFor(type).load();
		}

	private:
		[[nodiscard]] bounded_count & countFor(const queue_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return m_compute;
			case queue_type::eCopy:		return m_copy;
			case queue_type::eGraphics: break;
			}

			return m_graphics;
		}

		[[nodiscard]] const bounded_count & countFor(const queue_type type) const AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return m_compute;
			case queue_type::eCopy:		return m_copy;
			case queue_type::eGraphics: break;
			}

			return m_graphics;
		}

		std::uint32_t m_bound = 0;
		bounded_count m_graphics;
		bounded_count m_compute;
		bounded_count m_copy;
	};
} // namespace azo::rhi

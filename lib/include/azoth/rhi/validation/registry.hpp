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
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/core/stl/array.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace azo::rhi::validation
{

	struct registered_handle final
	{
		resource_type type		 = resource_type::eBuffer;
		std::uint32_t index		 = InvalidHandleIndex;
		std::uint32_t generation = 0;

		[[nodiscard]] friend constexpr bool operator==(registered_handle lhs, registered_handle rhs) AZO_NOEXCEPT = default;
	};

	struct resource_record final
	{
		resource_record() = default;

		resource_record(const resource_record &)			 = delete;
		resource_record & operator=(const resource_record &) = delete;
		resource_record(resource_record &&)					 = delete;
		resource_record & operator=(resource_record &&)		 = delete;
		~resource_record()									 = default;

		std::atomic<std::uint32_t> use{ 0 };

		std::atomic<bool> useKnown{ false };

		std::atomic<std::uint8_t> owner{ 0 };

		std::atomic<bool> owned{ false };

		std::atomic<std::uint64_t> origin{ 0 };

		std::atomic<std::uint64_t> detail{ 0 };

		std::atomic<std::uint16_t> format{ 0 };
	};

	class AZO_RHI_API handle_registry final
	{
	public:
		handle_registry() = default;

		handle_registry(const handle_registry &)			 = delete;
		handle_registry & operator=(const handle_registry &) = delete;
		handle_registry(handle_registry &&)					 = delete;
		handle_registry & operator=(handle_registry &&)		 = delete;

		~handle_registry();

		[[nodiscard]] bool record(registered_handle handle) AZO_NOEXCEPT;

		[[nodiscard]] resource_record * lookup(registered_handle handle) AZO_NOEXCEPT;

		[[nodiscard]] const resource_record * lookup(registered_handle handle) const AZO_NOEXCEPT;

		[[nodiscard]] bool is_live(registered_handle handle) const AZO_NOEXCEPT;

		[[nodiscard]] bool retire(registered_handle handle) AZO_NOEXCEPT;

		[[nodiscard]] bool restore(registered_handle handle) AZO_NOEXCEPT;

		std::size_t retire_from(resource_type type, std::uint64_t origin) AZO_NOEXCEPT;

		[[nodiscard]] std::size_t live_count(resource_type type) const AZO_NOEXCEPT;

		[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT;

	private:
		class AZO_RHI_API table final
		{
		public:
			[[nodiscard]] resource_record * claim(std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT;

			[[nodiscard]] resource_record * find(std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT;

			[[nodiscard]] const resource_record * find(std::uint32_t index, std::uint32_t generation) const AZO_NOEXCEPT;

			[[nodiscard]] bool retire(std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT;

			[[nodiscard]] bool restore(std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT;

			[[nodiscard]] std::size_t retire_from(std::uint64_t origin) AZO_NOEXCEPT;

			[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT;

			void release() AZO_NOEXCEPT;

		private:
			struct slot;

			[[nodiscard]] static bool identifies(const slot & slot, std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT;

			template <class Self>
			[[nodiscard]] static auto at(Self & self, std::uint32_t index) AZO_NOEXCEPT -> std::conditional_t<std::is_const_v<Self>, const slot *, slot *>;

			template <class Self>
			[[nodiscard]] static auto find(Self & self, std::uint32_t index, std::uint32_t generation) AZO_NOEXCEPT
				-> std::conditional_t<std::is_const_v<Self>, const resource_record *, resource_record *>;

			[[nodiscard]] slot * ensureSlot(std::uint32_t index) AZO_NOEXCEPT;

			azo::array<std::atomic<slot *>, detail_rhi::MaxSlotChunks> m_chunks{};

			std::atomic<std::uint32_t> m_count{ 0 };
			std::atomic<std::size_t> m_live{ 0 };
		};

		[[nodiscard]] table & tableFor(resource_type type) AZO_NOEXCEPT;

		[[nodiscard]] const table & tableFor(resource_type type) const AZO_NOEXCEPT;

		azo::array<table, ResourceTypeCount> m_tables;
	};

} // namespace azo::rhi::validation

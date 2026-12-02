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

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/core/stl/allocator.hpp"
#include "azoth/core/stl/vector.hpp"

#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::detail_rhi
{
	template <class T>
	class typed_object_pool final
	{
	public:
		explicit typed_object_pool(std::size_t blocksPerPage, std::size_t maxPages = 0, const char * debugName = nullptr) AZO_NOEXCEPT
			: m_blocksPerPage(blocksPerPage != 0 ? blocksPerPage : 1),
			  m_maxPages(maxPages),
			  m_debugName(debugName)
		{
		}

		~typed_object_pool()
		{
			reset();
		}

		typed_object_pool(const typed_object_pool &)			 = delete;
		typed_object_pool & operator=(const typed_object_pool &) = delete;

		typed_object_pool(typed_object_pool && other) AZO_NOEXCEPT
			: m_pages(std::move(other.m_pages)),
			  m_count(other.m_count),
			  m_blocksPerPage(other.m_blocksPerPage),
			  m_maxPages(other.m_maxPages),
			  m_debugName(other.m_debugName)
		{
			other.m_count = 0;
		}

		typed_object_pool & operator=(typed_object_pool && other) AZO_NOEXCEPT
		{
			if (this != &other)
			{
				reset();

				m_pages			= std::move(other.m_pages);
				m_count			= other.m_count;
				m_blocksPerPage = other.m_blocksPerPage;
				m_maxPages		= other.m_maxPages;
				m_debugName		= other.m_debugName;
				other.m_count	= 0;
			}

			return *this;
		}

		template <class... Args>
		[[nodiscard]] T * New(Args &&... args)
		{
			const std::size_t pageIndex = m_count / m_blocksPerPage;
			if (pageIndex == m_pages.size())
			{
				if (m_maxPages != 0 && m_pages.size() >= m_maxPages)
				{
					return nullptr;
				}

				const std::size_t bytes = m_blocksPerPage * sizeof(T);
				void * memory			= azo::heap_allocator{}.allocate(bytes, static_cast<std::size_t>(Align));
				if (memory == nullptr)
				{
					return nullptr;
				}

				if (!try_push_back(m_pages, page{ static_cast<std::byte *>(memory), bytes }))
				{
					return nullptr;
				}
			}

			std::byte * slot = detail_rhi::at(m_pages, pageIndex).block(m_count % m_blocksPerPage);
			T * object = std::construct_at(reinterpret_cast<T *>(slot), AZO_FWD(args)...); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
			++m_count;

			return object;
		}

		void reset() AZO_NOEXCEPT
		{
			for (std::size_t i = m_count; i > 0; --i)
			{
				const std::size_t index = i - 1;
				std::byte * slot		= detail_rhi::at(m_pages, index / m_blocksPerPage).block(index % m_blocksPerPage);
				std::destroy_at(reinterpret_cast<T *>(slot)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
			}

			m_pages.clear();
			m_count = 0;
		}

		[[nodiscard]] std::size_t live_count() const AZO_NOEXCEPT
		{
			return m_count;
		}

		[[nodiscard]] const char * debug_name() const AZO_NOEXCEPT
		{
			return m_debugName;
		}

	private:
		static constexpr std::align_val_t Align{ alignof(T) > alignof(void *) ? alignof(T) : alignof(void *) };

		struct page final
		{
			std::byte * memory = nullptr;
			std::size_t bytes  = 0;

			page(std::byte * m, std::size_t n) AZO_NOEXCEPT : memory(m), bytes(n) {}

			[[nodiscard]] std::byte * block(std::size_t index) const AZO_NOEXCEPT
			{
				return std::span(memory, bytes).subspan(index * sizeof(T), sizeof(T)).data();
			}

			~page()
			{
				release();
			}

			page(const page &)			   = delete;
			page & operator=(const page &) = delete;

			page(page && other) AZO_NOEXCEPT : memory(other.memory), bytes(other.bytes)
			{
				other.memory = nullptr;
				other.bytes	 = 0;
			}

			page & operator=(page && other) AZO_NOEXCEPT
			{
				if (this != &other)
				{
					release();

					memory		 = other.memory;
					bytes		 = other.bytes;
					other.memory = nullptr;
					other.bytes	 = 0;
				}

				return *this;
			}

		private:
			void release() const AZO_NOEXCEPT
			{
				if (memory != nullptr)
				{
					azo::heap_allocator{}.deallocate(memory, bytes, static_cast<std::size_t>(Align));
				}
			}
		};

		azo::vector<page> m_pages;
		std::size_t m_count			= 0;
		std::size_t m_blocksPerPage = 1;
		std::size_t m_maxPages		= 0;
		const char * m_debugName	= nullptr;
	};
} // namespace azo::rhi::detail_rhi

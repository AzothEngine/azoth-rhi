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

#include "azoth/rhi/backend/device_tag.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>

namespace azo::rhi::detail_rhi
{
	namespace
	{
		class device_tag_pool final
		{
		public:
			[[nodiscard]] bool acquire(std::uint32_t & outTag) AZO_NOEXCEPT
			{
				const std::scoped_lock lock(m_mutex);

				if (m_freeCount != 0)
				{
					--m_freeCount;

					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					outTag = m_free[m_freeCount];
					return true;
				}

				if (m_next > MaxDeviceTag)
				{
					return false;
				}

				outTag = m_next;
				++m_next;

				return true;
			}

			void release(std::uint32_t tag) AZO_NOEXCEPT
			{
				if (tag == 0)
				{
					return;
				}

				const std::scoped_lock lock(m_mutex);

				if (m_freeCount < m_free.size())
				{
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					m_free[m_freeCount] = tag;
					++m_freeCount;
				}
			}

		private:
			AZO_RHI_PROFILE_LOCKABLE(std::mutex, m_mutex, "rhi.deviceTags");
			azo::array<std::uint32_t, MaxDeviceTag> m_free{};
			std::size_t m_freeCount = 0;
			std::uint32_t m_next	= 1;
		};

		[[nodiscard]] device_tag_pool & device_tags() AZO_NOEXCEPT
		{
			static device_tag_pool s_Pool;

			return s_Pool;
		}
	} // namespace

	bool acquire_device_tag(std::uint32_t & outTag) AZO_NOEXCEPT
	{
		return device_tags().acquire(outTag);
	}

	void release_device_tag(const std::uint32_t tag) AZO_NOEXCEPT
	{
		device_tags().release(tag);
	}
} // namespace azo::rhi::detail_rhi

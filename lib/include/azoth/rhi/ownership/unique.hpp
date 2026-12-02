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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

namespace azo::rhi
{

	template <class HandleT>
	class unique final
	{
	public:
		unique() = default;

		unique(rhi::device device, HandleT handle, const destroy_desc & destroy = {}) AZO_NOEXCEPT : m_device(device), m_handle(handle), m_destroy(destroy) {}

		unique(const unique &)			   = delete;
		unique & operator=(const unique &) = delete;

		unique(unique && other) AZO_NOEXCEPT : m_device(other.m_device), m_handle(other.m_handle), m_destroy(other.m_destroy)
		{
			other.m_handle = {};
		}

		unique & operator=(unique && other) AZO_NOEXCEPT
		{
			if (this != &other)
			{
				reset();
				m_device	   = other.m_device;
				m_handle	   = other.m_handle;
				m_destroy	   = other.m_destroy;
				other.m_handle = {};
			}

			return *this;
		}

		~unique()
		{
			reset();
		}

		[[nodiscard]] HandleT get() const AZO_NOEXCEPT
		{
			return m_handle;
		}

		[[nodiscard]] HandleT operator*() const AZO_NOEXCEPT
		{
			return m_handle;
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_handle.is_valid();
		}

		explicit operator bool() const AZO_NOEXCEPT
		{
			return is_valid();
		}

		[[nodiscard]] device owner() const AZO_NOEXCEPT
		{
			return m_device;
		}

		void set_destroy_desc(const destroy_desc & destroy) AZO_NOEXCEPT
		{
			m_destroy = destroy;
		}

		[[nodiscard]] const destroy_desc & get_destroy_desc() const AZO_NOEXCEPT
		{
			return m_destroy;
		}

		[[nodiscard]] HandleT release() AZO_NOEXCEPT
		{
			const HandleT released = m_handle;
			m_handle			   = {};

			return released;
		}

		void reset() AZO_NOEXCEPT
		{
			if (m_handle.is_valid() && m_device.is_valid())
			{
				AZO_DISCARD(m_device.destroy(m_handle, m_destroy));
			}

			m_handle = {};
		}

		bool reset(rhi::error & error) AZO_NOEXCEPT
		{
			error = {};

			if (!m_handle.is_valid() || !m_device.is_valid())
			{
				m_handle = {};
				return true;
			}

			const bool destroyed = m_device.destroy(m_handle, m_destroy, &error);
			m_handle			 = {};

			return destroyed;
		}

	private:
		device m_device;
		HandleT m_handle{};
		destroy_desc m_destroy{};
	};

	using unique_buffer					= unique<buffer_handle>;
	using unique_texture				= unique<texture_handle>;
	using unique_texture_view			= unique<texture_view_handle>;
	using unique_sampler				= unique<sampler_handle>;
	using unique_heap					= unique<heap_handle>;
	using unique_descriptor_set_layout	= unique<descriptor_set_layout_handle>;
	using unique_pipeline_layout		= unique<pipeline_layout_handle>;
	using unique_graphics_pipeline		= unique<graphics_pipeline_handle>;
	using unique_compute_pipeline		= unique<compute_pipeline_handle>;
	using unique_ray_tracing_pipeline	= unique<ray_tracing_pipeline_handle>;
	using unique_pipeline_cache			= unique<pipeline_cache_handle>;
	using unique_acceleration_structure = unique<acceleration_structure_handle>;
	using unique_query_pool				= unique<query_pool_handle>;
	using unique_timeline				= unique<timeline_handle>;
	using unique_binary_semaphore		= unique<binary_semaphore_handle>;

} // namespace azo::rhi

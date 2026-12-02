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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include "conformance/samples.hpp"

namespace azo::rhi::test
{

	class recording final
	{
	public:
		explicit recording(rhi::device device, const queue_type queueType = queue_type::eGraphics)
		{
			m_pool = device.create_command_pool(samples::command_pool(queueType), m_error);
			if (!m_pool.is_valid())
			{
				return;
			}

			m_list = m_pool.allocate("azoth.rhi.test.commandList", m_error);
			if (!m_list.is_valid())
			{
				return;
			}

			m_recording = m_list.begin(m_error);
		}

		recording(const recording &)			 = delete;
		recording & operator=(const recording &) = delete;
		recording(recording &&)					 = delete;
		recording & operator=(recording &&)		 = delete;

		~recording()
		{
			if (m_recording)
			{
				rhi::error ignored{};
				AZO_DISCARD(m_list.end(ignored));
			}
		}

		[[nodiscard]] bool is_recording() const AZO_NOEXCEPT
		{
			return m_recording;
		}

		[[nodiscard]] rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

		[[nodiscard]] command_list & list() AZO_NOEXCEPT
		{
			return m_list;
		}

		[[nodiscard]] command_pool & pool() AZO_NOEXCEPT
		{
			return m_pool;
		}

		[[nodiscard]] bool end()
		{
			if (!m_recording)
			{
				return false;
			}

			m_recording = false;

			return m_list.end(m_error);
		}

	private:
		command_pool m_pool;
		command_list m_list;
		rhi::error m_error{};
		bool m_recording = false;
	};

} // namespace azo::rhi::test

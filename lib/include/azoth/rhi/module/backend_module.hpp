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
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/vector.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace azo::rhi
{

	class backend_module final
	{
	public:
		backend_module() = default;

		backend_module(const backend_module &)			   = delete;
		backend_module & operator=(const backend_module &) = delete;

		AZO_RHI_API backend_module(backend_module && other) AZO_NOEXCEPT;
		AZO_RHI_API backend_module & operator=(backend_module && other) AZO_NOEXCEPT;

		AZO_RHI_API ~backend_module();

		[[nodiscard]] AZO_RHI_API static rhi::result<backend_module> load(std::string_view path);

		[[nodiscard]] AZO_RHI_API std::span<const backend_entry> entries() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API std::size_t live_objects() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API bool is_loaded() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API std::string_view path() const AZO_NOEXCEPT;

		AZO_RHI_API rhi::result<void> unload();

	private:
		AZO_RHI_API void adopt(backend_module && other) AZO_NOEXCEPT;

		void * m_handle = nullptr;

		azo::vector<azo::string> m_names;
		azo::vector<backend_entry> m_entries;

		azo::string m_path;
		std::size_t (*m_liveObjectCount)() AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

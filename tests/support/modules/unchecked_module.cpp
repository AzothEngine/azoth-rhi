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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/entry_point.hpp"

#include <cstdlib>

// Each define builds a module for one module check arm or one host refusal. None writes an ABI stamp.

// Writable data the module compiled itself. Its azo names alone must not make it engine data.
#ifdef AZOTH_RHI_TEST_AZO_NAMED_DATA
namespace azo::fixture
{
	[[nodiscard]] const void *& module_host_slot() AZO_NOEXCEPT;

	const void *& module_host_slot() AZO_NOEXCEPT
	{
		static constinit const void * s_Host = nullptr;

		return s_Host;
	}
} // namespace azo::fixture

extern "C"
{
	[[gnu::used]] [[gnu::section("__DATA,__azoth")]] int azoth_engine_counter = 1;
}
#endif

#ifdef AZOTH_RHI_TEST_ENGINE_LIBRARY_DATA
// NOLINTNEXTLINE(azoth-prefer-noexcept-macros): Matches the definition in fake_engine_state.cpp which cannot see the macro.
int fake_engine_bump() noexcept;
#endif

namespace
{
	[[maybe_unused]] [[nodiscard]] bool touch_what_this_variant_needs() AZO_NOEXCEPT
	{
#if defined(AZOTH_RHI_TEST_ENGINE_IMPORT)
		return azo::rhi::get_profiler() == nullptr;
#elif defined(AZOTH_RHI_TEST_AZO_NAMED_DATA)
		azo::fixture::module_host_slot() = &azoth_engine_counter;
		return true;
#elif defined(AZOTH_RHI_TEST_ENGINE_LIBRARY_DATA)
		return fake_engine_bump() > 0;
#else
		return true;
#endif
	}
} // namespace

#if defined(AZOTH_RHI_TEST_NO_ENTRY)
extern "C" AZO_RHI_MODULE_EXPORT bool azoRhiNotTheEntry(const azo::rhi::module_host * host, azo::rhi::module_description * description) AZO_NOEXCEPT
{
	return host != nullptr && description != nullptr && touch_what_this_variant_needs();
}
#elif defined(AZOTH_RHI_TEST_UNVERSIONED_ENTRY)
// The module ABI 2 entry name. The host does not know its signature and must not call it.
extern "C" AZO_RHI_MODULE_EXPORT bool azoRhiDescribeModule(const void * /*description*/) AZO_NOEXCEPT
{
	std::abort();
}
#elif defined(AZOTH_RHI_TEST_EXPORTED_FORWARDERS)
namespace
{
	[[nodiscard]] bool describe(azo::rhi::module_description & /*description*/) AZO_NOEXCEPT
	{
		return touch_what_this_variant_needs();
	}
} // namespace

AZO_RHI_DEFINE_MODULE(describe)
#else
extern "C" AZO_RHI_MODULE_EXPORT bool AZO_RHI_MODULE_ENTRY_SYMBOL(const azo::rhi::module_host * host, azo::rhi::module_description * description) AZO_NOEXCEPT
{
	return host != nullptr && description != nullptr && touch_what_this_variant_needs();
}
#endif

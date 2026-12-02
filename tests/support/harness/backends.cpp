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

#include "harness/backends.hpp"

#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace azo::rhi::test
{

	std::string backend_param_name(const testing::TestParamInfo<test::backend> & info)
	{
		return info.param.shortName;
	}

	device_harness::device_harness(const test::backend & backend, const device_desc & desc) : m_backend(backend)
	{
		if (backend.RegisterInto == nullptr)
		{
			m_error = rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "backend has no registration entry point",
			};

			return;
		}

		if (const rhi::result<void> registered = backend.RegisterInto(m_registry); !registered)
		{
			m_error = registered.get_error();
			return;
		}

		const azo::array preferred{ backend.id };
		rhi::result<unique_device> device = create_device(m_registry, preferred, desc);
		if (!device)
		{
			m_error = device.get_error();
			return;
		}

		m_device = std::move(device).value();
	}

	void backend_test::SetUp()
	{
		if (!backend_is_selected(GetParam().shortName))
		{
			GTEST_SKIP() << GetParam().displayName << " is not among the backends AZOTH_RHI_TEST_BACKENDS asked for";
		}

		clear_validation_message_log();

		m_harness = std::make_unique<device_harness>(GetParam(), make_device_desc());
		if (m_harness->is_valid())
		{
			return;
		}

		const rhi::error error = m_harness->get_error();
		const char * why	   = error.message != nullptr ? error.message : "no diagnostic";
		const bool mustBeThere = backend_is_required(GetParam().shortName);

		if (mustBeThere)
		{
			if (test::no_adapter_here(error))
			{
				GTEST_SKIP() << GetParam().displayName << " is required by AZOTH_RHI_TEST_REQUIRE_BACKENDS but no adapter on this machine can back it: " << why;
			}

			FAIL() << GetParam().displayName << " is required by AZOTH_RHI_TEST_REQUIRE_BACKENDS but produced no device on this machine: " << why;
		}

		GTEST_SKIP() << GetParam().displayName << " is compiled in but produced no device on this machine: " << why;
	}

} // namespace azo::rhi::test

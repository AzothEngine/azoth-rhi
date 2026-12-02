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
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>

namespace azo::rhi::test
{

	inline constexpr azo::array<const char *, 4> LocalBackendNames{ "null", "metal", "metal4", "vulkan" };

	class local_device final
	{
	public:
		explicit local_device(const char * backend, device_desc desc = {})
			: m_backends(backend_preference{
				  .requested		  = backend,
				  .consultEnvironment = false,
			  })
		{
			if (!m_backends.honored_request())
			{
				return;
			}

			desc.requireSwapchain = false;
			if (rhi::result<unique_device> made = m_backends.create_device(desc); made)
			{
				m_device = std::move(made.value());
			}
			else
			{
				m_error = made.get_error();
			}
		}

		[[nodiscard]] bool is_built() const AZO_NOEXCEPT
		{
			return m_backends.honored_request();
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_device.is_valid();
		}

		[[nodiscard]] rhi::error get_error() const AZO_NOEXCEPT
		{
			return m_error;
		}

		[[nodiscard]] device get() const AZO_NOEXCEPT
		{
			return m_device.get();
		}

	private:
		backend_selection m_backends;
		unique_device m_device;
		rhi::error m_error{};
	};

	class local_backend_test : public testing::TestWithParam<const char *>
	{
	protected:
		[[nodiscard]] virtual device_desc make_device_desc() const
		{
			return {};
		}

		[[nodiscard]] device dev() const AZO_NOEXCEPT
		{
			return m_local->get();
		}

		[[nodiscard]] const device_caps & caps() const AZO_NOEXCEPT
		{
			return m_local->get().get_caps();
		}

		[[nodiscard]] std::string backend_name() const
		{
			return GetParam();
		}

		void SetUp() override
		{
			m_local = std::make_unique<local_device>(GetParam(), make_device_desc());
			if (!m_local->is_built())
			{
				GTEST_SKIP() << "this build has no " << GetParam() << " backend";
			}

			if (!m_local->is_valid())
			{
				const char * const message = m_local->get_error().message;
				GTEST_SKIP() << GetParam() << " made no device here: " << (message != nullptr ? message : "no message");
			}
		}

	private:
		std::unique_ptr<local_device> m_local;
	};

} // namespace azo::rhi::test

#define AZO_RHI_LOCAL_BACKEND_SUITE(suite)                                                                                                                     \
	INSTANTIATE_TEST_SUITE_P(Local,                                                                                                                            \
		suite,                                                                                                                                                 \
		::testing::ValuesIn(::azo::rhi::test::LocalBackendNames),                                                                                              \
		[](const ::testing::TestParamInfo<const char *> & info)                                                                                                \
		{                                                                                                                                                      \
			return std::string(info.param);                                                                                                                    \
		})

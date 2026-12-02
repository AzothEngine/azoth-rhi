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
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include "conformance/backend_contract.hpp"
#include "conformance/matchers.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <memory>
#include <ostream>
#include <span>
#include <string>

namespace azo::rhi::test
{

	struct backend final
	{
		graphics_api_id id{};

		c_string canonicalName = nullptr;

		c_string shortName = nullptr;

		c_string displayName = nullptr;

		rhi::result<void> (*RegisterInto)(graphics_api_registry &) = nullptr;

		operator oracle::backend_identity() const AZO_NOEXCEPT
		{
			return { id, displayName };
		}
	};

	inline void PrintTo(const test::backend & backend, std::ostream * out)
	{
		*out << (backend.shortName != nullptr ? backend.shortName : "unknown");
	}

	[[nodiscard]] std::span<const test::backend> available_backends() AZO_NOEXCEPT;

	[[nodiscard]] std::span<const test::backend> selected_backends();

	[[nodiscard]] std::string validate_backend_selection();

	[[nodiscard]] bool backend_is_required(std::string_view shortName);

	[[nodiscard]] bool backend_is_selected(std::string_view shortName);

	[[nodiscard]] const test::backend * find_backend(graphics_api_id id) AZO_NOEXCEPT;

	[[nodiscard]] std::string backend_param_name(const testing::TestParamInfo<test::backend> & info);

	[[nodiscard]] device_desc default_device_desc() AZO_NOEXCEPT;

	void record_validation_message(validation_message_severity severity, const char * message, void * userData) AZO_NOEXCEPT;

	[[nodiscard]] std::string validation_message_log();

	void clear_validation_message_log();

	class device_harness final
	{
	public:
		device_harness(const test::backend & backend, const device_desc & desc);

		explicit device_harness(const test::backend & backend) : device_harness(backend, default_device_desc()) {}

		device_harness(const device_harness &)			   = delete;
		device_harness & operator=(const device_harness &) = delete;
		device_harness(device_harness &&)				   = delete;
		device_harness & operator=(device_harness &&)	   = delete;
		~device_harness()								   = default;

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

		[[nodiscard]] const test::backend & get_backend() const AZO_NOEXCEPT
		{
			return m_backend;
		}

		[[nodiscard]] graphics_api_registry & registry() AZO_NOEXCEPT
		{
			return m_registry;
		}

	private:
		test::backend m_backend{};
		graphics_api_registry m_registry;
		unique_device m_device;
		rhi::error m_error{};
	};

	enum class support_verdict : std::uint8_t
	{
		eProceed,
		eSkip,
		eFail,
	};

	[[nodiscard]] constexpr support_verdict judge_support(const bool succeeded, const error_code code) AZO_NOEXCEPT
	{
		if (succeeded)
		{
			return support_verdict::eProceed;
		}

		return code == error_code::eUnsupportedFeature ? support_verdict::eSkip : support_verdict::eFail;
	}

	static_assert(judge_support(true, error_code::eInvalidArgument) == support_verdict::eProceed);
	static_assert(judge_support(false, error_code::eUnsupportedFeature) == support_verdict::eSkip);
	static_assert(judge_support(false, error_code::eUnsupportedFormat) == support_verdict::eFail);
	static_assert(judge_support(false, error_code::eInvalidArgument) == support_verdict::eFail);
	static_assert(judge_support(false, error_code::eOk) == support_verdict::eFail);

	class backend_test : public testing::TestWithParam<test::backend>
	{
	protected:
		void SetUp() override;

		[[nodiscard]] virtual device_desc make_device_desc() const
		{
			return default_device_desc();
		}

		[[nodiscard]] device dev() const AZO_NOEXCEPT
		{
			return m_harness->get();
		}

		[[nodiscard]] const device_caps & caps() const AZO_NOEXCEPT
		{
			return m_harness->get().get_caps();
		}

		[[nodiscard]] const test::backend & current_backend() const AZO_NOEXCEPT
		{
			return GetParam();
		}

		[[nodiscard]] bool is_null_backend() const AZO_NOEXCEPT
		{
			return GetParam().id == null_api::Id;
		}

		[[nodiscard]] device_harness & harness() const AZO_NOEXCEPT
		{
			return *m_harness;
		}

	private:
		std::unique_ptr<device_harness> m_harness;
	};

} // namespace azo::rhi::test

#define AZO_RHI_BACKEND_SUITE(suite)                                                                                                                           \
	INSTANTIATE_TEST_SUITE_P(Backends,                                                                                                                         \
		suite,                                                                                                                                                 \
		::testing::ValuesIn(::azo::rhi::test::available_backends().begin(), ::azo::rhi::test::available_backends().end()),                                     \
		::azo::rhi::test::backend_param_name)

#define AZO_RHI_REQUIRE_CAP(supported, capability)                                                                                                             \
	do                                                                                                                                                         \
	{                                                                                                                                                          \
		if (!(supported))                                                                                                                                      \
		{                                                                                                                                                      \
			GTEST_SKIP() << current_backend().displayName << " does not support " << (capability);                                                             \
		}                                                                                                                                                      \
	} while (false)

#define AZO_RHI_REQUIRE_SUPPORTED(succeeded, refusal, what)                                                                                                    \
	do                                                                                                                                                         \
	{                                                                                                                                                          \
		const ::azo::rhi::error azoRefusal = (refusal);                                                                                                        \
		switch (::azo::rhi::test::judge_support((succeeded), azoRefusal.code))                                                                                 \
		{                                                                                                                                                      \
		case ::azo::rhi::test::support_verdict::eProceed: break;                                                                                               \
		case ::azo::rhi::test::support_verdict::eSkip:                                                                                                         \
			GTEST_SKIP() << current_backend().displayName << " does not support " << (what) << ": " << ::azo::rhi::test::describe(azoRefusal);                 \
		case ::azo::rhi::test::support_verdict::eFail:                                                                                                         \
			FAIL() << (what) << " was refused for a reason other than a missing capability: " << ::azo::rhi::test::describe(azoRefusal);                       \
		}                                                                                                                                                      \
	} while (false)

#define AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(device, what)                                                                                                      \
	do                                                                                                                                                         \
	{                                                                                                                                                          \
		if ((device).get_caps().reportsValidationMessageCounts)                                                                                                \
		{                                                                                                                                                      \
			EXPECT_EQ((device).get_validation_message_counts().errors, 0u) << what << ::azo::rhi::test::validation_message_log();                              \
		}                                                                                                                                                      \
	} while (false)

#define AZO_RHI_REQUIRE_HANDLE_VALIDATION()                                                                                                                    \
	do                                                                                                                                                         \
	{                                                                                                                                                          \
		if (!::azo::rhi::test::ValidatesHandles)                                                                                                               \
		{                                                                                                                                                      \
			GTEST_SKIP() << "handle liveness is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;                                                      \
		}                                                                                                                                                      \
	} while (false)

#define AZO_RHI_REQUIRE_FULL_VALIDATION()                                                                                                                      \
	do                                                                                                                                                         \
	{                                                                                                                                                          \
		if (!::azo::rhi::test::ValidatesFully)                                                                                                                 \
		{                                                                                                                                                      \
			GTEST_SKIP() << "resource state is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;                                                       \
		}                                                                                                                                                      \
	} while (false)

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
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include <gtest/gtest.h>

#include <format>
#include <ostream>
#include <string_view>

namespace azo::rhi::test
{

	[[nodiscard]] constexpr std::string_view error_code_name(const error_code code) AZO_NOEXCEPT
	{
		switch (code)
		{
		case error_code::eOk:						 return "eOk";
		case error_code::eUnknown:					 return "eUnknown";
		case error_code::eUnsupportedApi:			 return "eUnsupportedApi";
		case error_code::eUnsupportedFeature:		 return "eUnsupportedFeature";
		case error_code::eUnsupportedFormat:		 return "eUnsupportedFormat";
		case error_code::eInvalidArgument:			 return "eInvalidArgument";
		case error_code::eInvalidHandle:			 return "eInvalidHandle";
		case error_code::eOutOfMemory:				 return "eOutOfMemory";
		case error_code::eOutOfHostMemory:			 return "eOutOfHostMemory";
		case error_code::eOutOfDeviceMemory:		 return "eOutOfDeviceMemory";
		case error_code::eMemoryBudgetExceeded:		 return "eMemoryBudgetExceeded";
		case error_code::eResidencyFailed:			 return "eResidencyFailed";
		case error_code::eDeviceLost:				 return "eDeviceLost";
		case error_code::eSurfaceLost:				 return "eSurfaceLost";
		case error_code::eSwapchainOutOfDate:		 return "eSwapchainOutOfDate";
		case error_code::eTimeout:					 return "eTimeout";
		case error_code::eInvalidState:				 return "eInvalidState";
		case error_code::eValidationFailed:			 return "eValidationFailed";
		case error_code::ePipelineCacheIncompatible: return "ePipelineCacheIncompatible";
		case error_code::eNativeApiError:			 return "eNativeApiError";
		case error_code::eIncompatibleAbi:			 return "eIncompatibleAbi";
		case error_code::eNoCompatibleAdapter:		 return "eNoCompatibleAdapter";
		}

		return "<unnamed error_code>";
	}

	[[nodiscard]] inline std::string describe(const rhi::error & error)
	{
		std::string text{ error_code_name(error.code) };
		text += " (";
		text += error.message != nullptr ? error.message : "no diagnostic";
		if (error.nativeCode != 0)
		{
			// Print both forms. An HRESULT reads as hex and a VkResult as a small signed integer.
			text += std::format(", native 0x{:08x} / {}", static_cast<unsigned>(error.nativeCode), error.nativeCode);
		}

		text += ')';

		return text;
	}

	template <class T>
	[[nodiscard]] testing::AssertionResult ok(const rhi::result<T> & result)
	{
		if (result.has_value())
		{
			return testing::AssertionSuccess();
		}

		return testing::AssertionFailure() << "expected success, got " << describe(result.get_error());
	}

	template <class T>
	[[nodiscard]] testing::AssertionResult failed(const rhi::result<T> & result, const error_code expected)
	{
		if (result.has_value())
		{
			return testing::AssertionFailure() << "expected " << error_code_name(expected) << ", got success";
		}

		if (result.get_error().code != expected)
		{
			return testing::AssertionFailure() << "expected " << error_code_name(expected) << ", got " << describe(result.get_error());
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] inline testing::AssertionResult ok(const bool succeeded, const rhi::error & error)
	{
		if (succeeded)
		{
			return testing::AssertionSuccess();
		}

		return testing::AssertionFailure() << "expected success, got " << describe(error);
	}

	[[nodiscard]] inline testing::AssertionResult failed(const bool succeeded, const rhi::error & error, const error_code expected)
	{
		if (succeeded)
		{
			return testing::AssertionFailure() << "expected " << error_code_name(expected) << ", the call reported success";
		}

		if (error.code != expected)
		{
			return testing::AssertionFailure() << "expected " << error_code_name(expected) << ", got " << describe(error);
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] inline testing::AssertionResult error_is_populated(const rhi::error & error)
	{
		if (error.code == error_code::eOk)
		{
			return testing::AssertionFailure() << "a failed call left error_code::eOk behind";
		}

		if (error.message == nullptr)
		{
			return testing::AssertionFailure() << "a failed call reported " << error_code_name(error.code) << " with no diagnostic message";
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] constexpr bool no_adapter_here(const rhi::error & error) AZO_NOEXCEPT
	{
		return error.code == error_code::eNoCompatibleAdapter;
	}

	template <class T>
	[[nodiscard]] testing::AssertionResult is_reset_on_failure(const T & value, const T & fresh)
	{
		if (value == fresh)
		{
			return testing::AssertionSuccess();
		}

		return testing::AssertionFailure() << "a failed call left its output modified";
	}

} // namespace azo::rhi::test

namespace azo::rhi
{

	inline void PrintTo(const error_code code, std::ostream * out)
	{
		*out << test::error_code_name(code);
	}

	inline void PrintTo(const rhi::error & error, std::ostream * out)
	{
		*out << test::describe(error);
	}

	inline void PrintTo(const graphics_api_id id, std::ostream * out)
	{
		*out << "graphics_api_id{0x" << std::hex << id.value << std::dec << '}';
	}

	template <class Tag>
	void PrintTo(const azo::handle<Tag> handle, std::ostream * out)
	{
		if (!handle.is_valid())
		{
			*out << "Handle{invalid}";
			return;
		}

		*out << "Handle{index=" << handle.index << ", generation=" << handle.generation << '}';
	}

} // namespace azo::rhi

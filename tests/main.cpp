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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/platform/env.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/rhi/core/version.hpp"
#include "azoth/rhi/device/device.hpp"

#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "tracy_lifetime.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <print>
#include <string>
#include <typeinfo>

#if defined(_WIN32) && defined(_DEBUG)
	#include <crtdbg.h>
#endif

namespace azo::rhi::test
{

	device_desc default_device_desc() AZO_NOEXCEPT
	{
		device_desc desc{};
		desc.validation					= ValidationMode;
		desc.nativeValidation.onMessage = &record_validation_message;

		desc.requireSwapchain = false;

		desc.allowSoftwareAdapter = true;

		static constexpr azo::array exercised
		{
			device_feature::eTimestampQueries,
			device_feature::eSamplerAnisotropy,
			device_feature::eIndependentBlend,
			device_feature::eDepthBounds,
			device_feature::ePipelineStatisticsQueries,
			device_feature::eMultiDrawIndirect,
			device_feature::eDrawIndirectFirstInstance,
			device_feature::eShaderDrawParameters,
			device_feature::eSparseResources,
			device_feature::eSparseBuffers,
			device_feature::eSparseTextures,
			device_feature::eSparseVolumes,
			device_feature::eTextureViewSwizzle,
			device_feature::eMultiPlanarFormats,
			device_feature::eSamplerYcbcrConversion,
			device_feature::eTextureCubeArray,
		};
		desc.preferredFeatures = exercised;

		desc.debugName = "azoth.rhi.test.device";

		return desc;
	}

} // namespace azo::rhi::test

namespace
{

	void print_configuration()
	{
		namespace rhi  = azo::rhi;
		namespace test = azo::rhi::test;

		constexpr rhi::build_info build = rhi::get_build_info();

		std::println("AzothRHI {}.{}.{} test suite", build.versionMajor, build.versionMinor, build.versionPatch);

		std::println("  validation mode: {}", AZOTH_RHI_TEST_CONFIGURATION_NAME);
		std::println("  profiling: {}{}", build.profilingEnabled ? "compiled in" : "compiled out", build.tracyEnabled ? ", Tracy sink built" : "");

		std::print("  backends under test:");
		for (const test::backend & backend : test::selected_backends())
		{
			std::print(" {}", backend.shortName);
		}

		if (test::selected_backends().empty())
		{
			std::print(" none");
		}

		std::print("\n");

		if (const std::uint32_t scale = test::stress_scale(); scale != 1)
		{
			std::println("  stress scale: {}", scale);
		}

		std::fflush(stdout);
	}

	[[noreturn]] void report_terminate()
	{
		if (std::current_exception())
		{
			try
			{
				std::rethrow_exception(std::current_exception());
			}
			catch (const std::exception & failure)
			{
				std::cerr << "terminate: " << typeid(failure).name() << ": " << failure.what() << '\n';
			}
			catch (...)
			{
				std::cerr << "terminate: an exception that does not derive from std::exception\n";
			}
		}
		else
		{
			std::cerr << "terminate: no active exception, so a joinable thread was destroyed or a noexcept function threw\n";
		}

		std::cerr << std::flush;
		std::abort();
	}
} // namespace

int main(int argc, char ** argv)
try
{
	AZO_DISCARD(std::set_terminate(&report_terminate));

#if defined(_WIN32) && defined(_DEBUG)
	for (const int report : { _CRT_ASSERT, _CRT_ERROR })
	{
		AZO_DISCARD(::_CrtSetReportMode(report, _CRTDBG_MODE_FILE));
		AZO_DISCARD(::_CrtSetReportFile(report, _CRTDBG_FILE_STDERR));
	}
#endif

	azo::unsetdevenv("AZOTH_RHI_BACKEND");
	azo::unsetdevenv("AZOTH_RHI_BACKEND_FORCE");

	testing::InitGoogleMock(&argc, argv);
	const azo::rhi::support::TracyLifetime tracyLifetime;

	if (const std::string problem = azo::rhi::test::validate_backend_selection(); !problem.empty())
	{
		std::cerr << problem << '\n';
		return 1;
	}

	print_configuration();

	return RUN_ALL_TESTS();
}
catch (const std::exception & failure)
{
	std::cerr << failure.what() << '\n';
	return EXIT_FAILURE;
}

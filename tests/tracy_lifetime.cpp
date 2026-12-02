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

#include "tracy_lifetime.hpp"

#include "azoth/rhi/host/profiler.hpp"

#ifdef TRACY_ENABLE
	#include "azoth/rhi/host/tracy_profiler.hpp"

	#include <tracy/Tracy.hpp>

	#include <thread>
#endif

#include <iostream>

namespace
{
	bool run_profiled_work()
	{
		const azo::rhi::support::TracyLifetime tracyLifetime;
#ifdef TRACY_ENABLE
		if (!TracyIsStarted)
		{
			return false;
		}

		{
			const azo::rhi::support::TracyLifetime borrowedLifetime;
		}

		if (!TracyIsStarted)
		{
			return false;
		}

		azo::rhi::tracy_profiler sink;
		const azo::rhi::scoped_profiler installedProfiler{ &sink };
		const azo::rhi::zone_location location{ .name = "lifetime" };
		const azo::rhi::detail_rhi::scoped_zone zone{ location };
		ZoneScopedN("lifetime");
		std::jthread worker(
			[]
			{
				ZoneScopedN("worker");
				FrameMark;
			});
#endif
		return true;
	}
} // namespace

int main()
{
#ifdef TRACY_ENABLE
	const bool wasStarted = TracyIsStarted;
#endif
#ifdef AZOTH_RHI_TEST_MANUAL_TRACY
	if (TracyIsStarted)
	{
		std::cerr << "Tracy started before main\n";
		return 1;
	}
#endif
	if (!run_profiled_work())
	{
		std::cerr << "Tracy stopped while executable resources were alive\n";
		return 1;
	}

	if (azo::rhi::get_profiler() != nullptr)
	{
		std::cerr << "Profiler sink remains installed after shutdown\n";
		return 1;
	}
#ifdef TRACY_ENABLE
	if (TracyIsStarted != wasStarted)
	{
		std::cerr << "Tracy lifetime was not restored\n";
		return 1;
	}
#endif
	return 0;
}

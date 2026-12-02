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

#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/host/presentation_backend.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/host/surface_source.hpp"

#ifdef TRACY_ENABLE
	#include "azoth/rhi/host/tracy_profiler.hpp"
#endif

#include <iostream>
#include <typeinfo>

int main()
{
	const std::type_info * const types[] = {
		&typeid(azo::rhi::profiler),
		&typeid(azo::rhi::broadcast_profiler),
		&typeid(azo::rhi::device_memory_allocator),
		&typeid(azo::rhi::presentation_backend),
		&typeid(azo::rhi::surface_source),
#ifdef TRACY_ENABLE
		&typeid(azo::rhi::tracy_profiler),
#endif
	};

	for (const std::type_info * const type : types)
	{
		if (type->name() == nullptr)
		{
			std::cerr << "a public rhi class has no type name\n";
			return 1;
		}
	}

	return 0;
}

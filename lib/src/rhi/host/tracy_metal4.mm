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

#include "host/tracy_metal.hpp"

#include "azoth/base/pp/noexcept.hpp"

#import <Metal/Metal.h>

#include <tracy/Tracy.hpp>

#include <atomic>
#include <cstdint>
#include <new>
#include <tracy/TracyMetal4.hmm>

namespace azo::rhi::detail_rhi
{
	namespace
	{
		struct metal4_context final
		{
			tracy::Metal4Ctx * tracy = nullptr;
			std::atomic<std::uint32_t> holders{ 1 };
		};

		void end_zone(tracy_metal_zone & zone) AZO_NOEXCEPT
		{
			if (@available(macOS 26.0, iOS 26.0, *))
			{
				std::launder(reinterpret_cast<tracy::Metal4ZoneScope *>(zone.storage.data()))->~Metal4ZoneScope();
			}
		}
	} // namespace

	void * tracy_metal4_create(void * device, void * queue) AZO_NOEXCEPT
	{
		if (@available(macOS 26.0, iOS 26.0, *))
		{
			@autoreleasepool
			{
				const id<MTLDevice> metalDevice		  = (__bridge id<MTLDevice>)device;
				const id<MTL4CommandQueue> metalQueue = (__bridge id<MTL4CommandQueue>)queue;
				if (metalDevice == nil || metalQueue == nil)
				{
					return nullptr;
				}

				static constexpr char Name[] = "Azoth RHI Metal 4";
				auto * context				 = new (std::nothrow) metal4_context{};
				if (context == nullptr)
				{
					return nullptr;
				}

				context->tracy = tracy::Metal4Ctx::Create(metalDevice, metalQueue);
				context->tracy->Name(Name, sizeof(Name) - 1);

				return context;
			}
		}

		return nullptr;
	}

	void tracy_metal4_retain(void * context) AZO_NOEXCEPT
	{
		static_cast<metal4_context *>(context)->holders.fetch_add(1, std::memory_order_relaxed);
	}

	void tracy_metal4_release(void * context) AZO_NOEXCEPT
	{
		auto * held = static_cast<metal4_context *>(context);
		if (held == nullptr || held->holders.fetch_sub(1, std::memory_order_acq_rel) != 1)
		{
			return;
		}

		if (@available(macOS 26.0, iOS 26.0, *))
		{
			@autoreleasepool
			{
				tracy::Metal4Ctx::Destroy(held->tracy);
			}
		}
		delete held;
	}

	void tracy_metal4_collect(void * context) AZO_NOEXCEPT
	{
		if (context == nullptr)
		{
			return;
		}

		if (@available(macOS 26.0, iOS 26.0, *))
		{
			static_cast<metal4_context *>(context)->tracy->Collect();
		}
	}

	void tracy_metal4_begin(void * context, void * commandBuffer, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT
	{
		if (context == nullptr || commandBuffer == nullptr || location == nullptr || zone.open())
		{
			return;
		}

		if (@available(macOS 26.0, iOS 26.0, *))
		{
			static_assert(sizeof(tracy::Metal4ZoneScope) <= sizeof(tracy_metal_zone::storage));
			static_assert(alignof(tracy::Metal4ZoneScope) <= alignof(std::max_align_t));

			new (zone.storage.data()) tracy::Metal4ZoneScope(static_cast<metal4_context *>(context)->tracy,
				(__bridge id<MTL4CommandBuffer>)commandBuffer,
				static_cast<const tracy::SourceLocationData *>(location),
				true);
			zone.finish = &end_zone;
		}
	}

} // namespace azo::rhi::detail_rhi

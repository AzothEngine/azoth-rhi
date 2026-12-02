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
#include <tracy/TracyMetal.hmm>

namespace azo::rhi::detail_rhi
{
	namespace
	{
		static_assert(sizeof(tracy::MetalZoneScope) <= sizeof(tracy_metal_zone::storage));
		static_assert(alignof(tracy::MetalZoneScope) <= alignof(std::max_align_t));

		struct metal_context final
		{
			tracy::MetalCtx * tracy = nullptr;
			std::atomic<std::uint32_t> holders{ 1 };
		};

		void end_zone(tracy_metal_zone & zone) AZO_NOEXCEPT
		{
			std::launder(reinterpret_cast<tracy::MetalZoneScope *>(zone.storage.data()))->~MetalZoneScope();
		}

		template <typename Pass>
		void begin_zone(void * context, void * pass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT
		{
			if (context == nullptr || pass == nullptr || location == nullptr || zone.open())
			{
				return;
			}

			new (zone.storage.data()) tracy::MetalZoneScope(
				static_cast<metal_context *>(context)->tracy, (__bridge Pass *)pass, static_cast<const tracy::SourceLocationData *>(location), true);

		    zone.finish = &end_zone;
		}
	} // namespace

	void * tracy_metal_create(void * device) AZO_NOEXCEPT
	{
		@autoreleasepool
		{
			const id<MTLDevice> metalDevice = (__bridge id<MTLDevice>)device;
			if (metalDevice == nil || ![metalDevice supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
			{
				return nullptr;
			}

			bool timestamps = false;
			for (id<MTLCounterSet> counterSet in metalDevice.counterSets)
			{
				timestamps = timestamps || [counterSet.name isEqualToString:MTLCommonCounterSetTimestamp];
			}

			if (!timestamps)
			{
				return nullptr;
			}

			static constexpr char Name[] = "Azoth RHI Metal";
			auto * context				 = new (std::nothrow) metal_context{};
			if (context == nullptr)
			{
				return nullptr;
			}

			context->tracy = tracy::MetalCtx::Create(metalDevice);
			context->tracy->Name(Name, sizeof(Name) - 1);

			return context;
		}
	}

	void tracy_metal_retain(void * context) AZO_NOEXCEPT
	{
		static_cast<metal_context *>(context)->holders.fetch_add(1, std::memory_order_relaxed);
	}

	void tracy_metal_release(void * context) AZO_NOEXCEPT
	{
		auto * held = static_cast<metal_context *>(context);
		if (held == nullptr || held->holders.fetch_sub(1, std::memory_order_acq_rel) != 1)
		{
			return;
		}

		@autoreleasepool
		{
			tracy::MetalCtx::Destroy(held->tracy);
		}

		delete held;
	}

	void tracy_metal_collect(void * context) AZO_NOEXCEPT
	{
		if (context == nullptr)
		{
			return;
		}

		@autoreleasepool
		{
			static_cast<metal_context *>(context)->tracy->Collect();
		}
	}

	void tracy_metal_begin_render(void * context, void * renderPass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT
	{
		begin_zone<MTLRenderPassDescriptor>(context, renderPass, location, zone);
	}

	void tracy_metal_begin_compute(void * context, void * computePass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT
	{
		begin_zone<MTLComputePassDescriptor>(context, computePass, location, zone);
	}

	void tracy_metal_begin_blit(void * context, void * blitPass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT
	{
		begin_zone<MTLBlitPassDescriptor>(context, blitPass, location, zone);
	}

} // namespace azo::rhi::detail_rhi

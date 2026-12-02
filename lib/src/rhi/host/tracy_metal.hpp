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

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/core/stl/array.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi::detail_rhi
{

	// Holds one Tracy zone scope in place.
	struct tracy_metal_zone final
	{
		using end_fn = void (*)(tracy_metal_zone &) AZO_NOEXCEPT;

		alignas(std::max_align_t) azo::array<std::byte, 96> storage{};
		end_fn finish = nullptr;

		tracy_metal_zone()									   = default;
		tracy_metal_zone(const tracy_metal_zone &)			   = delete;
		tracy_metal_zone & operator=(const tracy_metal_zone &) = delete;

		~tracy_metal_zone()
		{
			end();
		}

		[[nodiscard]] bool open() const AZO_NOEXCEPT
		{
			return finish != nullptr;
		}

		void end() AZO_NOEXCEPT
		{
			if (finish != nullptr)
			{
				std::exchange(finish, nullptr)(*this);
			}
		}
	};

	struct profile_zone_stack final
	{
		using context_fn = void (*)(void *) AZO_NOEXCEPT;

		void * context = nullptr;
		context_fn release = nullptr;
		azo::array<const void *, 16> locations{};
		std::uint32_t depth = 0;

		profile_zone_stack()									   = default;
		profile_zone_stack(const profile_zone_stack &)			   = delete;
		profile_zone_stack & operator=(const profile_zone_stack &) = delete;

		~profile_zone_stack()
		{
			reset();
		}

		void reset() AZO_NOEXCEPT
		{
			if (context != nullptr)
			{
				release(context);
			}

			context = nullptr;
			depth	= 0;
		}

		// The list keeps its first context alive until it stops recording.
		const void * push(void * zoneContext, const void * location, const context_fn retain, const context_fn releaseContext) AZO_NOEXCEPT
		{
			if (context == nullptr && zoneContext != nullptr)
			{
				retain(zoneContext);
				context = zoneContext;
				release = releaseContext;
			}

			const void * stored = nullptr;

			// Depth counts past the last slot so pops can stay balanced.
			if (depth < locations.size())
			{
				stored				 = zoneContext != nullptr && zoneContext == context ? location : nullptr;
				at(locations, depth) = stored;
			}

			++depth;

			return stored;
		}

		const void * pop() AZO_NOEXCEPT
		{
			if (depth == 0)
			{
				return nullptr;
			}

			--depth;

			return depth < locations.size() ? at(locations, depth) : nullptr;
		}

		[[nodiscard]] const void * top() const AZO_NOEXCEPT
		{
			return depth != 0 ? at(locations, std::min<std::size_t>(depth, locations.size()) - 1) : nullptr;
		}
	};

	// Outside a render pass this ends open encoders so the next one opens in the new zone.
	template <typename EndEncoders>
	void push_profile_zone(profile_zone_stack & zones, const bool rendering, void * context, const void * location, const profile_zone_stack::context_fn retain,
		const profile_zone_stack::context_fn release, EndEncoders && endEncoders) AZO_NOEXCEPT
	{
		if (zones.push(context, location, retain, release) != nullptr && !rendering)
		{
			AZO_FWD(endEncoders)();
		}
	}

	template <typename EndEncoders>
	void pop_profile_zone(profile_zone_stack & zones, const bool rendering, EndEncoders && endEncoders) AZO_NOEXCEPT
	{
		if (zones.pop() != nullptr && !rendering)
		{
			AZO_FWD(endEncoders)();
		}
	}

#ifdef AZOTH_RHI_TRACY_METAL

	[[nodiscard]] void * tracy_metal_create(void * device) AZO_NOEXCEPT;
	void tracy_metal_retain(void * context) AZO_NOEXCEPT;
	void tracy_metal_release(void * context) AZO_NOEXCEPT;
	void tracy_metal_collect(void * context) AZO_NOEXCEPT;
	void tracy_metal_begin_render(void * context, void * renderPass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT;
	void tracy_metal_begin_compute(void * context, void * computePass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT;
	void tracy_metal_begin_blit(void * context, void * blitPass, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT;

#else

	[[nodiscard]] inline void * tracy_metal_create(void * /*device*/) AZO_NOEXCEPT
	{
		return nullptr;
	}

	inline void tracy_metal_retain(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal_release(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal_collect(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal_begin_render(void * /*context*/, void * /*renderPass*/, const void * /*location*/, tracy_metal_zone & /*zone*/) AZO_NOEXCEPT {}

	inline void tracy_metal_begin_compute(void * /*context*/, void * /*computePass*/, const void * /*location*/, tracy_metal_zone & /*zone*/) AZO_NOEXCEPT {}

	inline void tracy_metal_begin_blit(void * /*context*/, void * /*blitPass*/, const void * /*location*/, tracy_metal_zone & /*zone*/) AZO_NOEXCEPT {}

#endif

#ifdef AZOTH_RHI_TRACY_METAL4

	[[nodiscard]] void * tracy_metal4_create(void * device, void * queue) AZO_NOEXCEPT;
	void tracy_metal4_retain(void * context) AZO_NOEXCEPT;
	void tracy_metal4_release(void * context) AZO_NOEXCEPT;
	void tracy_metal4_collect(void * context) AZO_NOEXCEPT;
	void tracy_metal4_begin(void * context, void * commandBuffer, const void * location, tracy_metal_zone & zone) AZO_NOEXCEPT;

#else

	[[nodiscard]] inline void * tracy_metal4_create(void * /*device*/, void * /*queue*/) AZO_NOEXCEPT
	{
		return nullptr;
	}

	inline void tracy_metal4_retain(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal4_release(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal4_collect(void * /*context*/) AZO_NOEXCEPT {}

	inline void tracy_metal4_begin(void * /*context*/, void * /*commandBuffer*/, const void * /*location*/, tracy_metal_zone & /*zone*/) AZO_NOEXCEPT {}

#endif

} // namespace azo::rhi::detail_rhi

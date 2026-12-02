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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/device/device.hpp"

#include "host/tracy_metal.hpp"

#ifdef AZOTH_RHI_BACKEND_METAL
	#include "__backends/metal/internal.hpp"
#endif
#ifdef AZOTH_RHI_BACKEND_METAL4
	#include "__backends/metal4/internal.hpp"
#endif
#if defined(AZOTH_RHI_BACKEND_METAL) || defined(AZOTH_RHI_BACKEND_METAL4)
	#include "azoth/rhi/native/metal_native.hpp"
#endif
#ifdef TRACY_ENABLE
	#include <tracy/TracyC.h>
#endif

#include <cstdint>
#include <string_view>

namespace azo::rhi::test
{

	[[nodiscard]] inline const void * native_zone_location() AZO_NOEXCEPT
	{
#ifdef TRACY_ENABLE
		static constexpr ___tracy_source_location_data Location{ "azoth.rhi.test.nativeZone", "native_zone_location", __FILE__, __LINE__, 0 };

		return &Location;
#else
		static constexpr int Location = 0;

		return &Location;
#endif
	}

	class native_zone_context final
	{
	public:
		native_zone_context(const rhi::device device, const std::string_view backend) AZO_NOEXCEPT : m_metal4(backend == "metal4")
		{
#ifdef AZOTH_RHI_BACKEND_METAL4
			if (const auto native = get_metal4_native_device(device); m_metal4 && native)
			{
				m_context = detail_rhi::tracy_metal4_create(native.value().device, native.value().queue);
			}
#endif
#ifdef AZOTH_RHI_BACKEND_METAL
			if (const auto native = get_metal_native_device(device); backend == "metal" && native)
			{
				m_context = detail_rhi::tracy_metal_create(native.value().device);
			}
#endif
			AZO_DISCARD(device);
		}

		native_zone_context(const native_zone_context &)			 = delete;
		native_zone_context & operator=(const native_zone_context &) = delete;

		~native_zone_context()
		{
			if (m_metal4)
			{
				detail_rhi::tracy_metal4_release(m_context);
			}
			else
			{
				detail_rhi::tracy_metal_release(m_context);
			}
		}

		[[nodiscard]] void * get() const AZO_NOEXCEPT
		{
			return m_context;
		}

	private:
		void * m_context = nullptr;
		bool m_metal4	 = false;
	};

	struct native_zone_state final
	{
		bool known				   = false;
		void * context			   = nullptr;
		std::uint32_t depth		   = 0;
		const void * top		   = nullptr;
		std::uint64_t encoderEpoch = 0;
		bool encoderZoneOpen	   = false;
		bool computeEncoderOpen	   = false;
	};

	[[nodiscard]] inline native_zone_state read_native_zones(const rhi::command_list & list, const std::string_view backend) AZO_NOEXCEPT
	{
		native_zone_state state{};
		void * const native = detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(list));
		if (native == nullptr)
		{
			return state;
		}
#ifdef AZOTH_RHI_BACKEND_METAL4
		if (backend == "metal4")
		{
			if (const metal4::cmd_list * const record = metal4::list_of(static_cast<metal4::metal4_object *>(native)); record != nullptr)
			{
				state = {
					.known				= true,
					.context			= record->profileZones.context,
					.depth				= record->profileZones.depth,
					.top				= record->profileZones.top(),
					.encoderEpoch		= record->encoderEpoch,
					.encoderZoneOpen	= record->encoderZone.open(),
					.computeEncoderOpen = record->computeEncoder.get() != nullptr,
				};
			}
		}
#endif
#ifdef AZOTH_RHI_BACKEND_METAL
		if (backend == "metal")
		{
			if (const metal::metal_cmd_list * const record = static_cast<metal::metal_object *>(native)->list; record != nullptr)
			{
				state = {
					.known				= true,
					.context			= record->profileZones.context,
					.depth				= record->profileZones.depth,
					.top				= record->profileZones.top(),
					.encoderEpoch		= record->encoderEpoch,
					.computeEncoderOpen = record->computeEncoder.get() != nullptr,
				};
			}
		}
#endif
		AZO_DISCARD(backend);

		return state;
	}

} // namespace azo::rhi::test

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

#ifdef _WIN32

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/core/stl/small_vector.hpp"
	#include "azoth/core/stl/string.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	bool d3d12_refuse_unexportable(
		const flags<external_handle_type> declared, const flags<external_handle_type> allowed, const char * what, rhi::error * error) AZO_NOEXCEPT
	{
		const flags<external_handle_type> unsupported = declared & ~allowed;

		return unsupported.empty() ? true : fail(error, error_code::eUnsupportedFeature, what);
	}

	[[nodiscard]] azo::string narrow_adapter_name(const wchar_t * wide)
	{
		azo::string out;
		for (const wchar_t * c = wide; c != nullptr && *c != L'\0'; ++c)
		{
			out.push_back(*c < 0x80 ? static_cast<char>(*c) : '?');
		}

		return out;
	}

	bool succeed(rhi::error * error) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = {};
		}

		return true;
	}

	bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = rhi::error{
				.code	 = code,
				.message = message,
			};
		}

		return false;
	}

	bool fail_native(rhi::error * error, HRESULT hr, const char * message) AZO_NOEXCEPT
	{
		if (error != nullptr)
		{
			*error = rhi::error{
				.code		= error_code::eNativeApiError,
				.nativeCode = static_cast<std::int32_t>(hr),
				.message	= message,
			};
		}

		return false;
	}

	void name_d3d12_object(ID3D12Object * object, c_string name, bool enabled) AZO_NOEXCEPT
	{
		if (!enabled || object == nullptr || name == nullptr || *name == '\0')
		{
			return;
		}

		const int length = static_cast<int>(std::char_traits<char>::length(name));
		const int needed = MultiByteToWideChar(CP_UTF8, 0, name, length, nullptr, 0);
		azo::small_vector<wchar_t, 128> wide(static_cast<std::size_t>(needed) + 1, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, name, length, wide.data(), needed);
		object->SetName(wide.data());
	}

	[[nodiscard]] api_version feature_level_to_api_version(D3D_FEATURE_LEVEL level) AZO_NOEXCEPT
	{
		switch (level)
		{
		case D3D_FEATURE_LEVEL_12_2: return { 12, 2 };
		case D3D_FEATURE_LEVEL_12_1: return { 12, 1 };
		default:					 return { 12, 0 };
		}
	}

	[[nodiscard]] sparse_tier sparse_tier_from_tiled_resources_tier(D3D12_TILED_RESOURCES_TIER tier) AZO_NOEXCEPT
	{
		if (tier >= D3D12_TILED_RESOURCES_TIER_3)
		{
			return sparse_tier::eResidentVolumes;
		}

		if (tier >= D3D12_TILED_RESOURCES_TIER_2)
		{
			return sparse_tier::eResidentTextures;
		}

		return tier >= D3D12_TILED_RESOURCES_TIER_1 ? sparse_tier::eBuffers : sparse_tier::eNone;
	}

	[[nodiscard]] conservative_raster_tier conservative_raster_tier_from(D3D12_CONSERVATIVE_RASTERIZATION_TIER tier) AZO_NOEXCEPT
	{
		switch (tier)
		{
		case D3D12_CONSERVATIVE_RASTERIZATION_TIER_3: return conservative_raster_tier::eInnerCoverage;
		case D3D12_CONSERVATIVE_RASTERIZATION_TIER_2: return conservative_raster_tier::eDegenerateCulling;
		case D3D12_CONSERVATIVE_RASTERIZATION_TIER_1: return conservative_raster_tier::eBasic;
		default:									  return conservative_raster_tier::eNone;
		}
	}

	[[nodiscard]] binding_tier binding_tier_from_resource_binding_tier(D3D12_RESOURCE_BINDING_TIER tier) AZO_NOEXCEPT
	{
		if (tier >= D3D12_RESOURCE_BINDING_TIER_3)
		{
			return binding_tier::eUnbounded;
		}

		return tier >= D3D12_RESOURCE_BINDING_TIER_2 ? binding_tier::eDynamicIndexing : binding_tier::eBasic;
	}

	[[nodiscard]] D3D_FEATURE_LEVEL api_version_to_floor(api_version requested) AZO_NOEXCEPT
	{
		if (requested.major >= 12)
		{
			return requested.minor >= 2 ? D3D_FEATURE_LEVEL_12_2 : (requested.minor >= 1 ? D3D_FEATURE_LEVEL_12_1 : D3D_FEATURE_LEVEL_12_0);
		}

		return D3D_FEATURE_LEVEL_12_0;
	}

	[[nodiscard]] d3d12_backend_owner & owner()
	{
		static d3d12_backend_owner s_Owner;

		return s_Owner;
	}

} // namespace azo::rhi::d3d12

#endif

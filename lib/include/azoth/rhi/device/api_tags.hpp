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
#include "azoth/core/stl/hash.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace azo::rhi
{

	struct graphics_api_id final
	{
		std::uint64_t value = 0;

		[[nodiscard]] friend constexpr bool operator==(graphics_api_id lhs, graphics_api_id rhs) AZO_NOEXCEPT = default;
	};

	[[nodiscard]] consteval graphics_api_id make_graphics_api_id(const std::string_view name) AZO_NOEXCEPT
	{
		return graphics_api_id{ hash::fnv1a64_hash(name) };
	}

	[[nodiscard]] constexpr std::string_view short_api_name(const std::string_view canonicalName) AZO_NOEXCEPT
	{
		const std::size_t dot = canonicalName.rfind('.');
		if (dot == std::string_view::npos)
		{
			return canonicalName;
		}

		std::string_view tail = canonicalName;
		tail.remove_prefix(dot + 1);

		return tail;
	}

	struct graphics_api_tag_root
	{
	};

	template <class T>
	concept graphics_api_tag = std::derived_from<T, graphics_api_tag_root> && std::is_empty_v<T> && std::is_final_v<T> && requires
	{
		{ T::Id } -> std::convertible_to<graphics_api_id>;
		{ T::CanonicalName } -> std::convertible_to<std::string_view>;
		{ T::DisplayName } -> std::convertible_to<std::string_view>;
	};

	struct vulkan_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.vulkan";
		static constexpr std::string_view DisplayName	= "Vulkan";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<vulkan_api>);

	struct d3d12_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.d3d12";
		static constexpr std::string_view DisplayName	= "Direct3D 12";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<d3d12_api>);

	struct metal_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.metal";
		static constexpr std::string_view DisplayName	= "Metal 3";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<metal_api>);

	struct metal4_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.metal4";
		static constexpr std::string_view DisplayName	= "Metal 4";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<metal4_api>);

	[[nodiscard]] constexpr bool is_metal_family(const graphics_api_id api) AZO_NOEXCEPT
	{
		return api == metal_api::Id || api == metal4_api::Id;
	}

	struct null_api final : graphics_api_tag_root
	{
		static constexpr std::string_view CanonicalName = "azoth.rhi.null";
		static constexpr std::string_view DisplayName	= "Null RHI";
		static constexpr graphics_api_id Id				= make_graphics_api_id(CanonicalName);
	};

	static_assert(graphics_api_tag<null_api>);

} // namespace azo::rhi

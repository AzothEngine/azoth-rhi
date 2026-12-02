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

#include <cstdint>

namespace azo::rhi
{

	struct shader_abi_version final
	{
		std::uint32_t value = 0;

		[[nodiscard]] friend constexpr bool operator==(shader_abi_version lhs, shader_abi_version rhs) AZO_NOEXCEPT = default;
	};

	inline constexpr shader_abi_version ShaderAbiVersion{ 2 };

	inline constexpr std::uint32_t PushConstantRegisterSpace = 0;

	[[nodiscard]] constexpr std::uint32_t d3d12_register_space_for_set(const std::uint32_t set) AZO_NOEXCEPT
	{
		return set + 1;
	}

	inline constexpr std::uint32_t MetalPushConstantBufferIndex = 0;

	[[nodiscard]] constexpr std::uint32_t metal_argument_buffer_index_for_set(const std::uint32_t set) AZO_NOEXCEPT
	{
		return set + 1;
	}

	inline constexpr const char * VertexSemanticName = "TEXCOORD";

	enum class native_slot_class : std::uint8_t
	{
		eBinding,

		eConstantBuffer,

		eShaderResource,

		eUnorderedAccess,

		eSampler,

		eBuffer,

		eTexture,

		eArgumentBufferMember,
	};

	struct native_slot final
	{
		std::uint32_t space		= 0;
		std::uint32_t index		= 0;
		native_slot_class klass = native_slot_class::eBinding;

		[[nodiscard]] friend constexpr bool operator==(native_slot lhs, native_slot rhs) AZO_NOEXCEPT = default;
	};

	struct native_binding final
	{
		native_slot resource{};

		native_slot sampler{};
		bool hasSampler = false;

		bool exists = false;
	};

} // namespace azo::rhi

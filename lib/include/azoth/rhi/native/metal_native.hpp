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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"

// NOLINTBEGIN(readability-identifier-naming): metal-cpp spells these.
namespace MTL
{
	class Device;
	class CommandQueue;
	class Buffer;
	class Texture;
	class CommandBuffer;
	class RenderCommandEncoder;
	class SamplerState;
	class SharedEvent;
} // namespace MTL

namespace MTL4
{
	class CommandQueue;
	class CommandBuffer;
	class RenderCommandEncoder;
	class ComputeCommandEncoder;
	class ArgumentTable;
} // namespace MTL4

// NOLINTEND(readability-identifier-naming)

namespace azo::rhi::native
{

	struct metal_queue_view final
	{
		MTL::CommandQueue * queue = nullptr;
	};

	struct metal_command_list_view final
	{
		MTL::CommandBuffer * commandBuffer = nullptr;
	};

	template <>
	struct native_access<metal_api> final
	{
		using queue_view		= metal_queue_view;
		using command_list_view = metal_command_list_view;

		[[nodiscard]] static AZO_RHI_API metal_command_list_view make_command_list_view(void * commandListImpl) AZO_NOEXCEPT;
	};

	struct metal4_queue_view final
	{
		MTL4::CommandQueue * queue = nullptr;
	};

	struct metal4_command_list_view final
	{
		MTL4::CommandBuffer * commandBuffer = nullptr;
	};

	template <>
	struct native_access<metal4_api> final
	{
		using queue_view		= metal4_queue_view;
		using command_list_view = metal4_command_list_view;

		[[nodiscard]] static AZO_RHI_API metal4_command_list_view make_command_list_view(void * commandListImpl) AZO_NOEXCEPT;
	};

} // namespace azo::rhi::native

namespace azo::rhi
{

	class command_list;

	template <>
	struct native_buffer<metal_api> final
	{
		MTL::Buffer * buffer = nullptr;
	};

	template <>
	struct native_texture<metal_api> final
	{
		MTL::Texture * texture = nullptr;
	};

	struct metal_native_device final
	{
		MTL::Device * device	  = nullptr;
		MTL::CommandQueue * queue = nullptr;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<metal_native_device> get_metal_native_device(rhi::device device);

	[[nodiscard]] AZO_RHI_API rhi::result<native::metal_queue_view> get_metal_queue_view(rhi::queue queue);

	struct metal4_native_device final
	{
		MTL::Device * device	   = nullptr;
		MTL4::CommandQueue * queue = nullptr;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<metal4_native_device> get_metal4_native_device(rhi::device device);

	[[nodiscard]] AZO_RHI_API rhi::result<native::metal4_queue_view> get_metal4_queue_view(rhi::queue queue);

	[[nodiscard]] AZO_RHI_API MTL::CommandBuffer * get_metal_command_buffer(command_list commandList);

	[[nodiscard]] AZO_RHI_API MTL::RenderCommandEncoder * get_metal_render_command_encoder(command_list commandList);

	[[nodiscard]] AZO_RHI_API MTL4::CommandBuffer * get_metal4_command_buffer(command_list commandList);

	[[nodiscard]] AZO_RHI_API MTL4::RenderCommandEncoder * get_metal4_render_command_encoder(command_list commandList);

	[[nodiscard]] AZO_RHI_API MTL4::ComputeCommandEncoder * get_metal4_compute_command_encoder(command_list commandList);

	[[nodiscard]] AZO_RHI_API MTL4::ArgumentTable * get_metal4_argument_table(command_list commandList);

	template <>
	struct native_texture_view<metal_api> final
	{
		MTL::Texture * texture = nullptr;
	};

	template <>
	struct native_sampler<metal_api> final
	{
		MTL::SamplerState * sampler = nullptr;
	};

	template <>
	struct native_timeline<metal_api> final
	{
		MTL::SharedEvent * event = nullptr;
	};

	template <>
	struct native_binary_semaphore<metal_api> final
	{
		MTL::SharedEvent * event = nullptr;
	};

	template <>
	struct native_buffer<metal4_api> final
	{
		MTL::Buffer * buffer = nullptr;
	};

	template <>
	struct native_texture<metal4_api> final
	{
		MTL::Texture * texture = nullptr;
	};

	template <>
	struct native_texture_view<metal4_api> final
	{
		MTL::Texture * texture = nullptr;
	};

	template <>
	struct native_sampler<metal4_api> final
	{
		MTL::SamplerState * sampler = nullptr;
	};

	template <>
	struct native_timeline<metal4_api> final
	{
		MTL::SharedEvent * event = nullptr;
	};

	template <>
	struct native_binary_semaphore<metal4_api> final
	{
		MTL::SharedEvent * event = nullptr;
	};

} // namespace azo::rhi

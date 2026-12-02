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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/present/swapchain.hpp"

#include <cstdint>

// NOLINTBEGIN(readability-identifier-naming): the D3D12 and DXGI headers spell these.
struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;
struct ID3D12CommandAllocator;
struct ID3D12Resource;
struct ID3D12Fence;
struct IDXGIAdapter4;
struct IDXGIFactory6;
struct IDXGISwapChain3;

namespace D3D12MA
{
	class Allocator;
} // namespace D3D12MA

// NOLINTEND(readability-identifier-naming)

namespace azo::rhi
{

	template <>
	struct native_buffer<d3d12_api> final
	{
		ID3D12Resource * resource = nullptr;
	};

	template <>
	struct native_texture<d3d12_api> final
	{
		ID3D12Resource * resource = nullptr;
	};

	struct d3d12_native_device final
	{
		ID3D12Device * device			   = nullptr;
		IDXGIAdapter4 * adapter			   = nullptr;
		IDXGIFactory6 * factory			   = nullptr;
		ID3D12CommandQueue * graphicsQueue = nullptr;
		ID3D12CommandQueue * computeQueue  = nullptr;
		ID3D12CommandQueue * copyQueue	   = nullptr;
		D3D12MA::Allocator * allocator	   = nullptr;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<d3d12_native_device> get_d3d12_native_device(rhi::device device);

	struct d3d12_native_swapchain final
	{
		IDXGISwapChain3 * swapchain = nullptr;
		rhi::format format			= format::eUndefined;
		std::uint32_t width			= 0;
		std::uint32_t height		= 0;
		std::uint32_t imageCount	= 0;
	};

	[[nodiscard]] AZO_RHI_API rhi::result<d3d12_native_swapchain> get_d3d12_native_swapchain(rhi::swapchain swapchain);

	/**
	 * \brief Fetch the native list after begin, which replaces it if a previous submission is still running.
	 */
	[[nodiscard]] AZO_RHI_API ID3D12GraphicsCommandList * get_d3d12_command_list(command_list commandList);

	/**
	 * \brief Fetch the allocator after begin, which can replace it along with the native list.
	 */
	[[nodiscard]] AZO_RHI_API ID3D12CommandAllocator * get_d3d12_command_allocator(command_list commandList);

	template <>
	struct native_timeline<d3d12_api> final
	{
		ID3D12Fence * fence = nullptr;
	};

	template <>
	struct native_binary_semaphore<d3d12_api> final
	{
		ID3D12Fence * fence = nullptr;
	};

} // namespace azo::rhi

namespace azo::rhi::native
{

	struct d3d12_queue_view final
	{
		ID3D12CommandQueue * queue = nullptr;
	};

	struct d3d12_command_list_view final
	{
		ID3D12GraphicsCommandList * commandList = nullptr;
	};

	template <>
	struct native_access<d3d12_api> final
	{
		using queue_view		= d3d12_queue_view;
		using command_list_view = d3d12_command_list_view;

		[[nodiscard]] static AZO_RHI_API d3d12_command_list_view make_command_list_view(void * commandListImpl) AZO_NOEXCEPT;
	};

} // namespace azo::rhi::native

namespace azo::rhi
{

	[[nodiscard]] AZO_RHI_API rhi::result<native::d3d12_queue_view> get_d3d12_queue_view(rhi::queue queue);

} // namespace azo::rhi

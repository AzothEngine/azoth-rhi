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

	#include "azoth/base/pp/discard.hpp"
	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <memory>

namespace azo::rhi::d3d12
{
	[[nodiscard]] DXGI_FORMAT strip_srgb_format(DXGI_FORMAT format) AZO_NOEXCEPT
	{
		switch (format)
		{
		case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
		case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
		default:							  return format;
		}
	}

	[[nodiscard]] swapchain_status map_present_status(HRESULT hr) AZO_NOEXCEPT
	{
		if (hr == S_OK)
		{
			return swapchain_status::eOk;
		}

		if (hr == DXGI_STATUS_OCCLUDED)
		{
			return swapchain_status::eSuboptimal;
		}

		if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
		{
			return swapchain_status::eDeviceLost;
		}

		return swapchain_status::eError;
	}

	bool build_swapchain_back_buffers(d3d12_swapchain * sc, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.buildSwapchainBackBuffers");
		d3d12_device * device = sc->owner;
		const bool firstBuild = sc->backBuffers.empty();

		for (std::uint32_t i = 0; i < sc->imageCount; ++i)
		{
			ComPtr<ID3D12Resource> resource;
			const HRESULT hr = sc->swapchain->GetBuffer(i, IID_PPV_ARGS(resource.GetAddressOf()));
			if (FAILED(hr))
			{
				return fail_native(error, hr, "IDXGISwapChain::GetBuffer failed");
			}

			D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
			rtvDesc.Format		  = sc->viewFormat;
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

			if (firstBuild)
			{
				const std::uint32_t rtvIndex = device->rtvHeap.allocate();
				if (rtvIndex == InvalidIndex)
				{
					return fail(error, error_code::eOutOfMemory, "out of RTV descriptors for the swapchain back buffers");
				}

				device->device->CreateRenderTargetView(resource.Get(), &rtvDesc, device->rtvHeap.handle(rtvIndex));

				const texture_handle texture   = device->textureSlots.store(texture_slot{
					.resource	 = resource,
					.format		 = sc->viewFormat,
					.type		 = texture_type::eTex2D,
					.mipLevels	 = 1,
					.arrayLayers = 1,
					.usage		 = rhi::flags<texture_usage>(texture_usage::eColorAttachment),
					.lifetime	 = slot_lifetime::eSwapchainBorrowed,
				});

				const texture_view_handle view = device->textureViewSlots.store(texture_view_slot{
					.texture  = texture,
					.format	  = sc->viewFormat,
					.type	  = texture_view_type::eTex2D,
					.rtvIndex = rtvIndex,
					.lifetime = slot_lifetime::eSwapchainBorrowed,
				});

				sc->backBuffers.push_back(texture);
				sc->backBufferViews.push_back(view);
			}
			else
			{
				AZO_DISCARD(device->textureSlots.retire(sc->backBuffers[i], true));
				sc->backBuffers[i] = device->textureSlots.store(texture_slot{
					.resource	 = resource,
					.format		 = sc->viewFormat,
					.type		 = texture_type::eTex2D,
					.mipLevels	 = 1,
					.arrayLayers = 1,
					.usage		 = rhi::flags<texture_usage>(texture_usage::eColorAttachment),
					.lifetime	 = slot_lifetime::eSwapchainBorrowed,
				});

				const texture_view_slot * const oldView = device->textureViewSlots.resolve(sc->backBufferViews[i], true);
				const std::uint32_t rtvIndex			= oldView != nullptr ? oldView->rtvIndex : InvalidIndex;
				device->device->CreateRenderTargetView(resource.Get(), &rtvDesc, device->rtvHeap.handle(rtvIndex));
				AZO_DISCARD(device->textureViewSlots.retire(sc->backBufferViews[i], true));
				sc->backBufferViews[i] = device->textureViewSlots.store(texture_view_slot{
					.texture  = sc->backBuffers[i],
					.format	  = sc->viewFormat,
					.type	  = texture_view_type::eTex2D,
					.rtvIndex = rtvIndex,
					.lifetime = slot_lifetime::eSwapchainBorrowed,
				});
			}
		}

		return succeed(error);
	}

	void * d3d12_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createSwapchain");

		auto * device = static_cast<d3d12_device *>(impl);
		if (!device->factory)
		{
			return fail_value<void *>(error, error_code::eNativeApiError, "the device has no DXGI factory for swapchain creation");
		}

		auto sc				= std::make_unique<d3d12_swapchain>();
		sc->object			= publishing_object<published<swapchain_api, &swapchain_block>>();
		sc->owner			= device;
		sc->hwnd			= reinterpret_cast<HWND>(static_cast<std::uintptr_t>(desc.surface.value)); // NOLINT(performance-no-int-to-ptr)
		sc->width			= std::max<std::uint32_t>(desc.width, 1);
		sc->height			= std::max<std::uint32_t>(desc.height, 1);
		sc->imageCount		= std::max<std::uint32_t>(desc.imageCount, 2);
		sc->format			= desc.preferredFormat;
		sc->viewFormat		= map_format(desc.preferredFormat);
		sc->swapchainFormat = strip_srgb_format(sc->viewFormat);

		BOOL tearingSupported = FALSE;
		if (FAILED(device->factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearingSupported, sizeof(tearingSupported))))
		{
			tearingSupported = FALSE;
		}

		sc->allowTearing		= desc.allowTearing && tearingSupported != FALSE;
		sc->presentSyncInterval = desc.presentMode == present_mode::eImmediate ? 0 : 1;
		sc->presentFlags		= (sc->allowTearing && sc->presentSyncInterval == 0) ? DXGI_PRESENT_ALLOW_TEARING : 0;

		DXGI_SWAP_CHAIN_DESC1 scDesc{};
		scDesc.Width			= sc->width;
		scDesc.Height			= sc->height;
		scDesc.Format			= sc->swapchainFormat;
		scDesc.SampleDesc.Count = 1;
		scDesc.BufferUsage		= DXGI_USAGE_RENDER_TARGET_OUTPUT;
		scDesc.BufferCount		= sc->imageCount;
		scDesc.SwapEffect		= DXGI_SWAP_EFFECT_FLIP_DISCARD;
		scDesc.AlphaMode		= DXGI_ALPHA_MODE_UNSPECIFIED;
		scDesc.Scaling			= DXGI_SCALING_STRETCH;
		scDesc.Flags			= sc->allowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;

		if (device->graphicsQueues.empty())
		{
			return fail_value<void *>(error, error_code::eInvalidState, "swapchain creation requires a graphics queue");
		}

		ComPtr<IDXGISwapChain1> swapchain1;
		const HRESULT created =
			device->factory->CreateSwapChainForHwnd(device->graphicsQueues.front().queue.Get(), sc->hwnd, &scDesc, nullptr, nullptr, swapchain1.GetAddressOf());
		if (FAILED(created))
		{
			return fail_value_native<void *>(error, created, "IDXGIFactory::CreateSwapChainForHwnd failed");
		}

		device->factory->MakeWindowAssociation(sc->hwnd, DXGI_MWA_NO_ALT_ENTER);
		const HRESULT queried = swapchain1.As(&sc->swapchain);
		if (FAILED(queried))
		{
			return fail_value_native<void *>(error, queried, "IDXGISwapChain3 is unavailable");
		}

		if (!build_swapchain_back_buffers(sc.get(), error))
		{
			return nullptr;
		}

		d3d12_swapchain * raw = sc.get();
		device->swapchains.push_back(std::move(sc));
		succeed(error);

		return raw;
	}

	acquire_result d3d12_swapchain_acquire(void * impl, [[maybe_unused]] std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.acquire");

		auto * sc = static_cast<d3d12_swapchain *>(impl);
		succeed(error);

		return acquire_result{
			.status			= swapchain_status::eOk,
			.imageIndex		= sc->swapchain->GetCurrentBackBufferIndex(),
			.imageAvailable = {},
		};
	}

	present_result d3d12_swapchain_present(void * impl, [[maybe_unused]] std::uint32_t imageIndex, [[maybe_unused]] binary_semaphore_handle renderFinished,
		[[maybe_unused]] void * queueImpl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.present");

		auto * sc					  = static_cast<d3d12_swapchain *>(impl);
		const HRESULT hr			  = sc->swapchain->Present(sc->presentSyncInterval, sc->presentFlags);
		const swapchain_status status = map_present_status(hr);
		if (status == swapchain_status::eDeviceLost || status == swapchain_status::eError)
		{
			fail_native(error, hr, "IDXGISwapChain::Present failed");
		}
		else
		{
			succeed(error);
		}

		return present_result{ .status = status };
	}

	bool d3d12_swapchain_supports_readback([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return true;
	}

	bool d3d12_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.swapchain.resize");

		auto * sc			  = static_cast<d3d12_swapchain *>(impl);
		d3d12_device * device = sc->owner;

		{
			for (const texture_handle handle : sc->backBuffers)
			{
				if (texture_slot * const slot = device->textureSlots.resolve(handle, false); slot != nullptr)
				{
					slot->resource.Reset();
				}
			}
		}

		sc->width		 = std::max<std::uint32_t>(width, 1);
		sc->height		 = std::max<std::uint32_t>(height, 1);
		const UINT flags = sc->allowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;
		const HRESULT hr = sc->swapchain->ResizeBuffers(sc->imageCount, sc->width, sc->height, sc->swapchainFormat, flags);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "IDXGISwapChain::ResizeBuffers failed");
		}

		return build_swapchain_back_buffers(sc, error);
	}

	bool d3d12_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT
	{
		auto * sc				= static_cast<d3d12_swapchain *>(impl);
		sc->presentSyncInterval = mode == present_mode::eImmediate ? 0 : 1;
		sc->presentFlags		= (sc->allowTearing && sc->presentSyncInterval == 0) ? DXGI_PRESENT_ALLOW_TEARING : 0;

		return succeed(error);
	}

	texture_handle d3d12_swapchain_get_back_buffer(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		auto * sc = static_cast<d3d12_swapchain *>(impl);

		return imageIndex < sc->backBuffers.size() ? sc->backBuffers[imageIndex] : texture_handle{};
	}

	texture_view_handle d3d12_swapchain_get_back_buffer_view(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		auto * sc = static_cast<d3d12_swapchain *>(impl);

		return imageIndex < sc->backBufferViews.size() ? sc->backBufferViews[imageIndex] : texture_view_handle{};
	}

	binary_semaphore_handle d3d12_swapchain_get_present_semaphore([[maybe_unused]] void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT
	{
		return {};
	}

	rhi::format d3d12_swapchain_get_format(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_swapchain *>(impl)->format;
	}

	present_mode d3d12_swapchain_get_present_mode(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_swapchain *>(impl)->presentSyncInterval == 0 ? present_mode::eImmediate : present_mode::eFifo;
	}

	std::uint32_t d3d12_swapchain_get_image_count(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_swapchain *>(impl)->imageCount;
	}

	std::uint32_t d3d12_swapchain_get_width(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_swapchain *>(impl)->width;
	}

	std::uint32_t d3d12_swapchain_get_height(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_swapchain *>(impl)->height;
	}

} // namespace azo::rhi::d3d12

#endif

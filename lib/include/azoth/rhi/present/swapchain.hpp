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
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include <cstdint>
#include <limits>
#include <span>

namespace azo::rhi
{
	class queue;

	namespace detail_rhi
	{
		struct facade_builder;
	} // namespace detail_rhi

	struct swapchain_api;

	struct surface_handle final
	{
		std::uint64_t value = 0;
	};

	struct swapchain_desc final
	{
		surface_handle surface{};
		std::uint32_t width	 = 1;
		std::uint32_t height = 1;

		rhi::format preferredFormat = format::eBGRA8Srgb;
		present_mode presentMode	= present_mode::eFifo;
		std::uint32_t imageCount	= 3;

		std::span<const rhi::format> formatFallbacks;

		std::span<const present_mode> presentModeFallbacks;

		bool allowTearing = false;

		const char * debugName = nullptr;
	};

	enum class swapchain_status : std::uint8_t
	{
		eOk,

		eSuboptimal, //!< An acquired image is still usable.

		eOutOfDate, //!< Recreate the swapchain before acquiring another image.

		eSurfaceLost,

		eDeviceLost,

		eTimeout,
		eError,
	};

	struct acquire_result final
	{
		swapchain_status status	 = swapchain_status::eOk;
		std::uint32_t imageIndex = 0;
		binary_semaphore_handle imageAvailable{};

		texture_handle texture{};
		texture_view_handle view{};
		binary_semaphore_handle renderFinished{};
	};

	struct present_result final
	{
		swapchain_status status = swapchain_status::eOk;
	};

	class AZO_RHI_API swapchain final
	{
	public:
		swapchain() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_dispatch != nullptr;
		}

		[[nodiscard]] acquire_result acquire_next_image(std::uint64_t timeoutNanoseconds = (std::numeric_limits<std::uint64_t>::max)()) AZO_NOEXCEPT;
		[[nodiscard]] acquire_result acquire_next_image(std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<acquire_result> acquire_next_image_with_result(
			std::uint64_t timeoutNanoseconds = (std::numeric_limits<std::uint64_t>::max)()) AZO_NOEXCEPT;
		[[nodiscard]] present_result present(rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished) AZO_NOEXCEPT;
		[[nodiscard]] present_result present(rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<present_result> present_with_result(
			rhi::queue & queue, std::uint32_t imageIndex, binary_semaphore_handle renderFinished) AZO_NOEXCEPT;

		[[nodiscard]] texture_handle get_back_buffer(std::uint32_t imageIndex) const AZO_NOEXCEPT;
		[[nodiscard]] texture_view_handle get_back_buffer_view(std::uint32_t imageIndex) const AZO_NOEXCEPT;

		[[nodiscard]] binary_semaphore_handle get_per_image_present_semaphore(std::uint32_t imageIndex) const AZO_NOEXCEPT;

		[[nodiscard]] rhi::format get_format() const AZO_NOEXCEPT;
		[[nodiscard]] std::uint32_t get_image_count() const AZO_NOEXCEPT;
		[[nodiscard]] std::uint32_t get_width() const AZO_NOEXCEPT;
		[[nodiscard]] std::uint32_t get_height() const AZO_NOEXCEPT;

		[[nodiscard]] bool resize(std::uint32_t width, std::uint32_t height) AZO_NOEXCEPT;
		[[nodiscard]] bool resize(std::uint32_t width, std::uint32_t height, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool set_present_mode(present_mode mode) AZO_NOEXCEPT;

		[[nodiscard]] present_mode get_present_mode() const AZO_NOEXCEPT;

		[[nodiscard]] bool supports_readback() const AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;

		swapchain(void * impl, const swapchain_api * dispatch) AZO_NOEXCEPT : m_impl(impl), m_dispatch(dispatch) {}

		void * m_impl					 = nullptr;
		const swapchain_api * m_dispatch = nullptr;
	};

} // namespace azo::rhi

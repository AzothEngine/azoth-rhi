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
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/interface.hpp"

#include <cstdint>

namespace azo::rhi
{

	/**
	 * \brief Dimensions are in pixels. Unavailable back buffers return invalid handles.
	 */
	struct swapchain_api final
	{
		interface_header header
		{
			.byteSize = sizeof(swapchain_api),
			.version  = 1,
		};

		/**
		 * \brief Acquisition synchronization and timeout support depend on the backend.
		 */
		acquire_result (*acquireNextImage)(void * impl, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Presents an acquired image on the queueImpl backend queue. renderFinished is signaled after rendering.
		 */
		present_result (*present)(
			void * impl, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, void * queueImpl, rhi::error * error) AZO_NOEXCEPT = nullptr;

		texture_handle (*getBackBuffer)(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT = nullptr;

		texture_view_handle (*getBackBufferView)(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Returns the semaphore to signal before presenting. Returns an invalid handle if there is none.
		 */
		binary_semaphore_handle (*getPerImagePresentSemaphore)(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT = nullptr;

		rhi::format (*getFormat)(void * impl) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Returns the effective presentation mode.
		 */
		present_mode (*getPresentMode)(void * impl) AZO_NOEXCEPT = nullptr;

		std::uint32_t (*getImageCount)(void * impl) AZO_NOEXCEPT = nullptr;

		std::uint32_t (*getWidth)(void * impl) AZO_NOEXCEPT = nullptr;

		std::uint32_t (*getHeight)(void * impl) AZO_NOEXCEPT = nullptr;

		bool (*resize)(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setPresentMode)(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*supportsReadback)(void * impl) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi

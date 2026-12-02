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
#include "azoth/core/stl/allocator.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/native/device_config.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	class AZO_RHI_API device_builder final
	{
	public:
		static constexpr std::size_t MaxQueueRequests	= 8;
		static constexpr std::size_t MaxFeatureRequests = 16;

		device_builder() AZO_NOEXCEPT = default;

		device_builder & debug_name(std::string_view name);

		device_builder & validation(validation_mode mode) AZO_NOEXCEPT;

		template <graphics_api_tag Api, class ConfigureFn>
		device_builder & configure(ConfigureFn && configure)
		{
			configureBlock<Api, typename native::device_config_for<Api>::config>(m_deviceConfigs, AZO_FWD(configure));

			return *this;
		}

		template <graphics_api_tag Api, class ConfigureFn>
		device_builder & configure_instance(ConfigureFn && configure)
		{
			configureBlock<Api, typename native::instance_config_for<Api>::config>(m_instanceConfigs, AZO_FWD(configure));

			return *this;
		}

		device_builder & debug_names(bool enabled = true) AZO_NOEXCEPT;

		device_builder & debug_labels(bool enabled = true) AZO_NOEXCEPT;

		device_builder & prefer_discrete_gpu(bool enabled = true) AZO_NOEXCEPT;

		device_builder & require_swapchain(bool enabled = true) AZO_NOEXCEPT;

		device_builder & headless(bool enabled = true) AZO_NOEXCEPT;

		device_builder & threading(threading_mode mode) AZO_NOEXCEPT;

		device_builder & cooperative(const sync_ops & ops) AZO_NOEXCEPT;

		device_builder & allow_software_adapter(bool enabled = true) AZO_NOEXCEPT;

		device_builder & allowed_linked_adapters(bool enabled = true) AZO_NOEXCEPT;

		device_builder & preferred_adapter(std::uint32_t adapterIndex) AZO_NOEXCEPT;

		device_builder & default_graphics_queue(bool enabled = true) AZO_NOEXCEPT;

		device_builder & clear_queues() AZO_NOEXCEPT;

		device_builder & queue(queue_type type, std::uint32_t minCount = 1, bool requireDedicatedQueue = false) AZO_NOEXCEPT;

		device_builder & graphics_queue(std::uint32_t minCount = 1, bool requireDedicatedQueue = false) AZO_NOEXCEPT;

		device_builder & compute_queue(std::uint32_t minCount = 1, bool requireDedicatedQueue = false) AZO_NOEXCEPT;

		device_builder & copy_queue(std::uint32_t minCount = 1, bool requireDedicatedQueue = false) AZO_NOEXCEPT;

		device_builder & dedicated_compute_queue(std::uint32_t minCount = 1) AZO_NOEXCEPT;

		device_builder & dedicated_copy_queue(std::uint32_t minCount = 1) AZO_NOEXCEPT;

		device_builder & require_feature(device_feature feature) AZO_NOEXCEPT;

		device_builder & prefer_feature(device_feature feature) AZO_NOEXCEPT;

		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<unique_device> build() const
		{
			azo::array<queue_request, MaxQueueRequests> queues{};
			const std::size_t queueCount = makeQueueRequests(queues);

			const rhi::result<void> validation = validate(std::span<const queue_request>{ queues.data(), queueCount });
			if (!validation)
			{
				return validation.get_error();
			}

			const auto deviceConfigs   = makeConfigEntries(m_deviceConfigs);
			const auto instanceConfigs = makeConfigEntries(m_instanceConfigs);
			device_desc desc		   = m_desc;
			desc.queues				   = std::span<const queue_request>{ queues.data(), queueCount };
			desc.debugName			   = m_debugName.empty() ? nullptr : m_debugName.c_str();
			desc.requiredFeatures	   = std::span<const device_feature>{ m_requiredFeatures.data(), m_requiredFeatureCount };
			desc.preferredFeatures	   = std::span<const device_feature>{ m_preferredFeatures.data(), m_preferredFeatureCount };
			desc.backendConfigs		   = deviceConfigs;
			desc.instanceConfigs	   = instanceConfigs;

			return create_device<Api>(desc);
		}

		[[nodiscard]] rhi::result<unique_device> build(graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis) const;

	private:
		struct configured_block final
		{
			graphics_api_id api{};
			std::shared_ptr<const void> config;
		};

		template <graphics_api_tag Api, class Config, class ConfigureFn>
		static void configureBlock(azo::small_vector<configured_block, 4> & blocks, ConfigureFn && configure)
		{
			const auto previous = std::ranges::find(blocks, Api::Id, &configured_block::api);
			Config block		= previous != blocks.end() ? *static_cast<const Config *>(previous->config.get()) : Config{};
			std::invoke(AZO_FWD(configure), block);
			auto owned			= std::allocate_shared<Config>(azo::std_allocator<Config>{}, std::move(block));
			const auto existing = std::ranges::find(blocks, Api::Id, &configured_block::api);
			if (existing != blocks.end())
			{
				existing->config = std::move(owned);
			}
			else
			{
				blocks.push_back(configured_block{
					.api	= Api::Id,
					.config = std::move(owned),
				});
			}
		}

		[[nodiscard]] static azo::small_vector<device_config_entry, 4> makeConfigEntries(const azo::small_vector<configured_block, 4> & blocks);

		static constexpr std::size_t InvalidQueueIndex = static_cast<std::size_t>(-1);

		static void addFeature(azo::array<device_feature, MaxFeatureRequests> & features, std::size_t & count, device_feature feature) AZO_NOEXCEPT;

		[[nodiscard]] std::size_t makeQueueRequests(azo::array<queue_request, MaxQueueRequests> & outQueues) const AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<void> validate(std::span<const queue_request> queues) const AZO_NOEXCEPT;

		[[nodiscard]] static bool containsQueue(std::span<const queue_request> queues, queue_type type) AZO_NOEXCEPT;

		[[nodiscard]] std::size_t findQueue(queue_type type) const AZO_NOEXCEPT;

		device_desc m_desc{};
		azo::small_vector<configured_block, 4> m_deviceConfigs;
		azo::small_vector<configured_block, 4> m_instanceConfigs;
		azo::array<queue_request, MaxQueueRequests> m_queues{};
		std::size_t m_queueCount	   = 0;
		bool m_queueOverflowed		   = false;
		bool m_useDefaultGraphicsQueue = true;
		azo::array<device_feature, MaxFeatureRequests> m_requiredFeatures{};
		std::size_t m_requiredFeatureCount = 0;
		azo::array<device_feature, MaxFeatureRequests> m_preferredFeatures{};
		std::size_t m_preferredFeatureCount = 0;
		azo::string m_debugName;
	};
} // namespace azo::rhi

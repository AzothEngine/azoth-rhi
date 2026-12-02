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

#include "azoth/rhi/builders/device_builder.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	device_builder & device_builder::debug_name(const std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	device_builder & device_builder::validation(const validation_mode mode) AZO_NOEXCEPT
	{
		m_desc.validation = mode;

		return *this;
	}

	device_builder & device_builder::debug_names(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.enableDebugNames = enabled;

		return *this;
	}

	device_builder & device_builder::debug_labels(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.enableDebugLabels = enabled;

		return *this;
	}

	device_builder & device_builder::prefer_discrete_gpu(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.preferDiscreteGpu = enabled;

		return *this;
	}

	device_builder & device_builder::require_swapchain(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.requireSwapchain = enabled;

		return *this;
	}

	device_builder & device_builder::headless(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.requireSwapchain = !enabled;

		return *this;
	}

	device_builder & device_builder::threading(const threading_mode mode) AZO_NOEXCEPT
	{
		m_desc.threading = mode;

		return *this;
	}

	device_builder & device_builder::cooperative(const sync_ops & ops) AZO_NOEXCEPT
	{
		m_desc.threading = threading_mode::eCooperative;
		m_desc.sync		 = ops;

		return *this;
	}

	device_builder & device_builder::allow_software_adapter(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowSoftwareAdapter = enabled;

		return *this;
	}

	device_builder & device_builder::allowed_linked_adapters(const bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowLinkedAdapters = enabled;

		return *this;
	}

	device_builder & device_builder::preferred_adapter(const std::uint32_t adapterIndex) AZO_NOEXCEPT
	{
		m_desc.preferredAdapterIndex = adapterIndex;

		return *this;
	}

	device_builder & device_builder::default_graphics_queue(const bool enabled) AZO_NOEXCEPT
	{
		m_useDefaultGraphicsQueue = enabled;

		return *this;
	}

	device_builder & device_builder::clear_queues() AZO_NOEXCEPT
	{
		m_queueCount	  = 0;
		m_queueOverflowed = false;

		return *this;
	}

	device_builder & device_builder::queue(const queue_type type, const std::uint32_t minCount, const bool requireDedicatedQueue) AZO_NOEXCEPT
	{
		const queue_request request
		{
			.type				   = type,
			.minCount			   = minCount,
			.requireDedicatedQueue = requireDedicatedQueue,
		};

		const std::size_t existing = findQueue(type);
		if (existing != InvalidQueueIndex)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			m_queues[existing] = request;
			return *this;
		}

		if (m_queueCount >= m_queues.size())
		{
			m_queueOverflowed = true;
			return *this;
		}

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		m_queues[m_queueCount] = request;
		++m_queueCount;

		return *this;
	}

	device_builder & device_builder::graphics_queue(const std::uint32_t minCount, const bool requireDedicatedQueue) AZO_NOEXCEPT
	{
		return queue(queue_type::eGraphics, minCount, requireDedicatedQueue);
	}

	device_builder & device_builder::compute_queue(const std::uint32_t minCount, const bool requireDedicatedQueue) AZO_NOEXCEPT
	{
		return queue(queue_type::eCompute, minCount, requireDedicatedQueue);
	}

	device_builder & device_builder::copy_queue(const std::uint32_t minCount, const bool requireDedicatedQueue) AZO_NOEXCEPT
	{
		return queue(queue_type::eCopy, minCount, requireDedicatedQueue);
	}

	device_builder & device_builder::dedicated_compute_queue(const std::uint32_t minCount) AZO_NOEXCEPT
	{
		return compute_queue(minCount, true);
	}

	device_builder & device_builder::dedicated_copy_queue(const std::uint32_t minCount) AZO_NOEXCEPT
	{
		return copy_queue(minCount, true);
	}

	device_builder & device_builder::require_feature(const device_feature feature) AZO_NOEXCEPT
	{
		addFeature(m_requiredFeatures, m_requiredFeatureCount, feature);

		return *this;
	}

	device_builder & device_builder::prefer_feature(const device_feature feature) AZO_NOEXCEPT
	{
		addFeature(m_preferredFeatures, m_preferredFeatureCount, feature);

		return *this;
	}

	rhi::result<unique_device> device_builder::build(graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis) const
	{
		if (preferredApis.empty())
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "device_builder requires at least one preferred graphics API",
			};
		}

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

		return create_device(registry, preferredApis, desc);
	}

	azo::small_vector<device_config_entry, 4> device_builder::makeConfigEntries(const azo::small_vector<configured_block, 4> & blocks)
	{
		azo::small_vector<device_config_entry, 4> entries;
		entries.reserve(blocks.size());
		for (const configured_block & block : blocks)
		{
			entries.push_back(device_config_entry{
				.api	= block.api,
				.config = block.config.get(),
			});
		}

		return entries;
	}

	void device_builder::addFeature(azo::array<device_feature, MaxFeatureRequests> & features, std::size_t & count, const device_feature feature) AZO_NOEXCEPT
	{
		for (std::size_t index = 0; index < count; ++index)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			if (features[index] == feature)
			{
				return;
			}
		}

		if (count < features.size())
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			features[count] = feature;
			++count;
		}
	}

	std::size_t device_builder::makeQueueRequests(azo::array<queue_request, MaxQueueRequests> & outQueues) const AZO_NOEXCEPT
	{
		for (std::size_t index = 0; index < m_queueCount; ++index)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			outQueues[index] = m_queues[index];
		}

		if (m_queueCount == 0 && m_useDefaultGraphicsQueue)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			outQueues[0] = queue_request{
				.type				   = queue_type::eGraphics,
				.minCount			   = 1,
				.requireDedicatedQueue = false,
			};

			return 1;
		}

		return m_queueCount;
	}

	rhi::result<void> device_builder::validate(const std::span<const queue_request> queues) const AZO_NOEXCEPT
	{
		if (m_queueOverflowed)
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "device_builder exceeded the maximum queue request count",
			};
		}

		if (queues.empty())
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "device_builder requires at least one queue request",
			};
		}

		for (const queue_request & queue : queues)
		{
			if (queue.minCount == 0)
			{
				return rhi::error{
					.code	 = error_code::eInvalidArgument,
					.message = "device_builder queue minCount must be greater than zero",
				};
			}
		}

		if (m_desc.requireSwapchain && !containsQueue(queues, queue_type::eGraphics))
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "device_builder requires a graphics queue when swapchain support is required",
			};
		}

		return {};
	}

	bool device_builder::containsQueue(std::span<const queue_request> queues, queue_type type) AZO_NOEXCEPT
	{
		return std::ranges::any_of(queues,
			[type](const queue_type queueType) AZO_NOEXCEPT
			{
				return queueType == type;
			},
			&queue_request::type);
	}

	std::size_t device_builder::findQueue(const queue_type type) const AZO_NOEXCEPT
	{
		for (std::size_t index = 0; index < m_queueCount; ++index)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			if (m_queues[index].type == type)
			{
				return index;
			}
		}

		return InvalidQueueIndex;
	}
} // namespace azo::rhi

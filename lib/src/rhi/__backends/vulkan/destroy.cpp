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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include "__backends/vulkan/internal.hpp"
#include "vulkan/vulkan.hpp"

#include <vulkan/vulkan_core.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi::vulkan
{
	bool retire_native(vulkan_device * device, resource_type type, const destroy_desc & desc, const pending_free & pending, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.retireNative");
		const auto kind = static_cast<std::size_t>(std::to_underlying(type));
		if (kind >= device->garbage.size())
		{
			return fail(error, error_code::eInvalidArgument, "destroy names a resource kind this device has no queue for");
		}

		if (desc.policy == destroy_policy::eDeferUntilSafe && desc.safeAfter.timeline.is_valid())
		{
			if (!detail_rhi::try_push_back(azo::rhi::detail_rhi::at(device->garbage, kind), pending))
			{
				return fail(error, error_code::eOutOfHostMemory, "Vulkan deferred destroy queue allocation failed");
			}

			const std::uint64_t count = device->pendingRetire.fetch_add(1, std::memory_order_relaxed) + 1;
			AZO_RHI_PROFILE_PLOT("rhi.vulkan.pendingRetire", static_cast<std::int64_t>(count));
			return true;
		}

		free_pending(device->device, device->dispatch, device->allocator, pending);

		return true;
	}

	bool vulkan_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.collectGarbage");
		auto * device	= static_cast<vulkan_device *>(impl);
		const auto kind = static_cast<std::size_t>(std::to_underlying(type));
		if (kind >= device->garbage.size())
		{
			return fail(error, error_code::eInvalidArgument, "collectGarbage names a resource kind this device has no queue for");
		}

		azo::vector<pending_free> & collecting = azo::rhi::detail_rhi::at(device->garbage, kind);

		for (const pending_free & pending : collecting)
		{
			free_pending(device->device, device->dispatch, device->allocator, pending);
		}

		const std::uint64_t freed = collecting.size();
		collecting.clear();

		[[maybe_unused]] const std::uint64_t pending = device->pendingRetire.fetch_sub(freed, std::memory_order_relaxed) - freed;
		AZO_RHI_PROFILE_PLOT("rhi.vulkan.pendingRetire", static_cast<std::int64_t>(pending));

		return succeed(error);
	}

	bool vulkan_collect_garbage_timeline(void * impl, resource_type type, timeline_handle timeline, std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.collectGarbage");
		auto * device	= static_cast<vulkan_device *>(impl);
		const auto kind = static_cast<std::size_t>(std::to_underlying(type));
		if (kind >= device->garbage.size())
		{
			return fail(error, error_code::eInvalidArgument, "collectGarbage names a resource kind this device has no queue for");
		}

		azo::vector<pending_free> & collecting = azo::rhi::detail_rhi::at(device->garbage, kind);

		const std::uint64_t freed = azo::erase_if(collecting,
			[&](const pending_free & pending)
			{
				const bool ready = pending.safeAfter.timeline == timeline && pending.safeAfter.value <= completedValue;
				if (ready)
				{
					free_pending(device->device, device->dispatch, device->allocator, pending);
				}

				return ready;
			});

		[[maybe_unused]] const std::uint64_t pending = device->pendingRetire.fetch_sub(freed, std::memory_order_relaxed) - freed;
		AZO_RHI_PROFILE_PLOT("rhi.vulkan.pendingRetire", static_cast<std::int64_t>(pending));

		return succeed(error);
	}

	// NOLINTNEXTLINE(readability-function-cognitive-complexity)
	bool vulkan_destroy(void * impl, resource_type type, raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.destroy");
		auto * device = static_cast<vulkan_device *>(impl);

		if (type == resource_type::eBuffer)
		{
			const buffer_handle bufferHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			buffer_slot * slot = device->bufferSlots.resolve(bufferHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed buffer");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->bufferSlots.retire(bufferHandle, true));
				return succeed(error);
			}

			if (slot->buffer != VK_NULL_HANDLE)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter	= desc.safeAfter,
							.buffer		= slot->buffer,
							.allocation = slot->allocation,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->bufferSlots.retire(bufferHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eTexture)
		{
			const texture_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			texture_slot * slot = device->textureSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed texture");
			}

			if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a borrowed swapchain back buffer texture is not allowed");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->textureSlots.retire(slotHandle, true));
				return succeed(error);
			}

			if (!retire_native(device,
					type,
					desc,
					pending_free{
						.safeAfter	= desc.safeAfter,
						.image		= slot->image,
						.allocation = slot->allocation,
					},
					error))
			{
				return false;
			}

			AZO_DISCARD(device->textureSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eTextureView)
		{
			const texture_view_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			texture_view_slot * slot = device->textureViewSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed texture view");
			}

			if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a borrowed swapchain back buffer view is not allowed");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->textureViewSlots.retire(slotHandle, true));
				return succeed(error);
			}

			if (slot->view)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.view	   = slot->view,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->textureViewSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::ePipelineLayout)
		{
			const pipeline_layout_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			pipeline_layout_slot * slot = device->pipelineLayoutSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed pipeline layout");
			}

			if (slot->layout)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter		= desc.safeAfter,
							.pipelineLayout = slot->layout,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->pipelineLayoutSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eGraphicsPipeline)
		{
			const graphics_pipeline_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			graphics_pipeline_slot * slot = device->graphicsPipelineSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed graphics pipeline");
			}

			if (slot->pipeline)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.pipeline  = slot->pipeline,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->graphicsPipelineSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eTimeline)
		{
			const timeline_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			timeline_slot * slot = device->timelineSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed timeline");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->timelineSlots.retire(slotHandle, true));
				return succeed(error);
			}

			if (slot->semaphore)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.semaphore = slot->semaphore,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->timelineSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eQueryPool)
		{
			const query_pool_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			query_pool_slot * slot = device->queryPoolSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed query pool");
			}

			if (slot->pool)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.queryPool = slot->pool,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->queryPoolSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eSampler)
		{
			const sampler_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			sampler_slot * slot = device->samplerSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed sampler");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->samplerSlots.retire(slotHandle, true));
				return succeed(error);
			}

			if (slot->sampler)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.sampler   = slot->sampler,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->samplerSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eComputePipeline)
		{
			const compute_pipeline_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			compute_pipeline_slot * slot = device->computePipelineSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed compute pipeline");
			}

			if (slot->pipeline)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter = desc.safeAfter,
							.pipeline  = slot->pipeline,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->computePipelineSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::ePipelineCache)
		{
			const pipeline_cache_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			pipeline_cache_slot * slot = device->pipelineCacheSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed pipeline cache");
			}

			if (slot->cache)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter	   = desc.safeAfter,
							.pipelineCache = slot->cache,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->pipelineCacheSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eBinarySemaphore)
		{
			const std::uint32_t index = handle.index & ~DeviceBinarySemaphoreBit;
			const binary_semaphore_handle slotHandle
			{
				.index		= index,
				.generation = handle.generation,
			};
			binary_semaphore_slot * slot = device->binarySemaphoreSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed binary semaphore");
			}

			if (slot->lifetime == slot_lifetime::eAdopted)
			{
				AZO_DISCARD(device->binarySemaphoreSlots.retire(slotHandle, true));
				return succeed(error);
			}

			if (slot->semaphore)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter		 = desc.safeAfter,
							.binarySemaphore = slot->semaphore,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->binarySemaphoreSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eDescriptorSet)
		{
			const descriptor_set_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			if (device->descriptorSetSlots.resolve(slotHandle, true) == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed descriptor set");
			}

			AZO_DISCARD(device->descriptorSetSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eDescriptorSetLayout)
		{
			const descriptor_set_layout_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			descriptor_set_layout_slot * slot = device->descriptorSetLayoutSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed descriptor set layout");
			}

			if (slot->layout)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter			 = desc.safeAfter,
							.descriptorSetLayout = slot->layout,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->descriptorSetLayoutSlots.retire(slotHandle, true));
			return succeed(error);
		}

		if (type == resource_type::eHeap)
		{
			const heap_handle slotHandle
			{
				.index		= handle.index,
				.generation = handle.generation,
			};
			heap_slot * slot = device->heapSlots.resolve(slotHandle, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed heap");
			}

			if (slot->memory)
			{
				if (!retire_native(device,
						type,
						desc,
						pending_free{
							.safeAfter	  = desc.safeAfter,
							.deviceMemory = slot->memory,
						},
						error))
				{
					return false;
				}
			}

			AZO_DISCARD(device->heapSlots.retire(slotHandle, true));
			return succeed(error);
		}

		return fail(error, error_code::eUnsupportedFeature, "Vulkan RHI backend: destroy of this resource type not implemented yet");
	}

} // namespace azo::rhi::vulkan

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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstring>
#include <span>
#include <string_view>

namespace azo::rhi::validation
{
	[[nodiscard]] AZO_RHI_API void * wrap_device(void * deviceImpl, const device_desc & desc) AZO_NOEXCEPT;

} // namespace azo::rhi::validation

namespace azo::rhi::detail_rhi
{
	using any_dispatch_entry = void (*)();

	inline constexpr std::size_t BlockHeaderWords = sizeof(interface_header) / sizeof(any_dispatch_entry);

	static_assert(sizeof(interface_header) == sizeof(any_dispatch_entry),
		"interface_header must be exactly one word");

	template <typename Block>
	struct block_entries;

	template <>
	struct block_entries<instance_api> final
	{
		static constexpr azo::array<std::string_view, 4> Names
		{
			"instance_api::getGraphicsApiId is null",
			"instance_api::enumerateAdapters is null",
			"instance_api::createDevice is null",
			"instance_api::destroyInstance is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend instance publishes no instance_api, or a shorter one than this build reads" };

		static_assert(sizeof(instance_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from instance_api without updating this list");
	};

	template <>
	struct block_entries<core_device_api> final
	{
		static constexpr azo::array<std::string_view, 30> Names
		{
			"core_device_api::getGraphicsApiId is null",
			"core_device_api::getGraphicsApiName is null",
			"core_device_api::createBuffer is null",
			"core_device_api::createTexture is null",
			"core_device_api::createTextureView is null",
			"core_device_api::createSampler is null",
			"core_device_api::createDescriptorSetLayout is null",
			"core_device_api::createPipelineLayout is null",
			"core_device_api::createGraphicsPipeline is null",
			"core_device_api::createComputePipeline is null",
			"core_device_api::createTimeline is null",
			"core_device_api::createBinarySemaphore is null",
			"core_device_api::createDescriptorArena is null",
			"core_device_api::createCommandPool is null",
			"core_device_api::getQueue is null",
			"core_device_api::map is null",
			"core_device_api::unmap is null",
			"core_device_api::flushMappedRange is null",
			"core_device_api::invalidateMappedRange is null",
			"core_device_api::updateDescriptorsBuffer is null",
			"core_device_api::updateDescriptorsTexture is null",
			"core_device_api::updateDescriptorsSampler is null",
			"core_device_api::getCaps is null",
			"core_device_api::getFormatSupport is null",
			"core_device_api::getAdapterInfo is null",
			"core_device_api::getValidationMessageCounts is null",
			"core_device_api::destroy is null",
			"core_device_api::collectGarbage is null",
			"core_device_api::collectGarbageTimeline is null",
			"core_device_api::destroyDevice is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend device publishes no core_device_api, or a shorter one than this build reads" };

		static_assert(sizeof(core_device_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from core_device_api without updating this list");
	};

	template <>
	struct block_entries<present_api> final
	{
		static constexpr azo::array<std::string_view, 1> Names{ "present_api::createSwapchain is null" };

		static constexpr std::string_view BlockMissing{ "the backend object publishes no present_api, or a shorter one than this build reads" };

		static_assert(sizeof(present_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from present_api without updating this list");
	};

	template <>
	struct block_entries<placed_memory_api> final
	{
		static constexpr azo::array<std::string_view, 5> Names
		{
			"placed_memory_api::createHeap is null",
			"placed_memory_api::createPlacedBuffer is null",
			"placed_memory_api::createPlacedTexture is null",
			"placed_memory_api::getTextureMemoryInfo is null",
			"placed_memory_api::getBufferMemoryInfo is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no placed_memory_api, or a shorter one than this build reads" };

		static_assert(sizeof(placed_memory_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from placed_memory_api without updating this list");
	};

	template <>
	struct block_entries<ray_tracing_api> final
	{
		static constexpr azo::array<std::string_view, 3> Names
		{
			"ray_tracing_api::createRayTracingPipeline is null",
			"ray_tracing_api::createAccelerationStructure is null",
			"ray_tracing_api::updateDescriptorsAccelerationStructure is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no ray_tracing_api, or a shorter one than this build reads" };

		static_assert(sizeof(ray_tracing_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from ray_tracing_api without updating this list");
	};

	template <>
	struct block_entries<query_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"query_api::createQueryPool is null",
			"query_api::calibrateTimestamp is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no query_api, or a shorter one than this build reads" };

		static_assert(sizeof(query_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from query_api without updating this list");
	};

	template <>
	struct block_entries<external_sharing_api> final
	{
		static constexpr azo::array<std::string_view, 11> Names
		{
			"external_sharing_api::exportBuffer is null",
			"external_sharing_api::exportHeap is null",
			"external_sharing_api::exportTexture is null",
			"external_sharing_api::exportTimeline is null",
			"external_sharing_api::exportBinarySemaphore is null",
			"external_sharing_api::importBuffer is null",
			"external_sharing_api::importHeap is null",
			"external_sharing_api::importTexture is null",
			"external_sharing_api::importTimeline is null",
			"external_sharing_api::importBinarySemaphore is null",
			"external_sharing_api::closeExportedHandle is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no external_sharing_api, or a shorter one than this build reads" };

		static_assert(sizeof(external_sharing_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from external_sharing_api without updating this list");
	};

	template <>
	struct block_entries<external_capability_api> final
	{
		static constexpr azo::array<std::string_view, 1> Names{ "external_capability_api::queryExternalHandleSupport is null" };

		static constexpr std::string_view BlockMissing{ "the backend object publishes no external_capability_api, or a shorter one than this build reads" };

		static_assert(sizeof(external_capability_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from external_capability_api without updating this list");
	};

	template <>
	struct block_entries<pipeline_cache_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"pipeline_cache_api::createPipelineCache is null",
			"pipeline_cache_api::getPipelineCacheData is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no pipeline_cache_api, or a shorter one than this build reads" };

		static_assert(sizeof(pipeline_cache_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from pipeline_cache_api without updating this list");
	};

	template <>
	struct block_entries<resource_introspection_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"resource_introspection_api::getTextureInfo is null",
			"resource_introspection_api::getBufferInfo is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend device publishes no resource_introspection_api, or a shorter one than this build reads" };

		static_assert(sizeof(resource_introspection_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from resource_introspection_api without updating this list");
	};

	template <>
	struct block_entries<residency_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"residency_api::queryMemoryBudget is null",
			"residency_api::setResidencyPriority is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no residency_api, or a shorter one than this build reads" };

		static_assert(sizeof(residency_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from residency_api without updating this list");
	};

	template <>
	struct block_entries<deferred_release_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"deferred_release_api::hasPendingReleases is null",
			"deferred_release_api::releaseCompleted is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no deferred_release_api, or a shorter one than this build reads" };

		static_assert(sizeof(deferred_release_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from deferred_release_api without updating this list");
	};

	template <>
	struct block_entries<adoption_api> final
	{
		static constexpr azo::array<std::string_view, 12> Names
		{
			"adoption_api::adoptBuffer is null",
			"adoption_api::adoptTexture is null",
			"adoption_api::getNativeBuffer is null",
			"adoption_api::getNativeTexture is null",
			"adoption_api::adoptTextureView is null",
			"adoption_api::adoptSampler is null",
			"adoption_api::getNativeTextureView is null",
			"adoption_api::getNativeSampler is null",
			"adoption_api::adoptTimeline is null",
			"adoption_api::adoptBinarySemaphore is null",
			"adoption_api::getNativeTimeline is null",
			"adoption_api::getNativeBinarySemaphore is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no adoption_api, or a shorter one than this build reads" };

		static_assert(sizeof(adoption_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from adoption_api without updating this list");
	};

	template <>
	struct block_entries<queue_api> final
	{
		static constexpr azo::array<std::string_view, 8> Names
		{
			"queue_api::getType is null",
			"queue_api::submit is null",
			"queue_api::waitIdle is null",
			"queue_api::getCompletedValue is null",
			"queue_api::wait is null",
			"queue_api::signal is null",
			"queue_api::beginDebugLabel is null",
			"queue_api::endDebugLabel is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend queue publishes no queue_api, or a shorter one than this build reads" };

		static_assert(sizeof(queue_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from queue_api without updating this list");
	};

	template <>
	struct block_entries<sparse_api> final
	{
		static constexpr azo::array<std::string_view, 1> Names
		{
			"sparse_api::bindSparse is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no sparse_api, or a shorter one than this build reads" };

		static_assert(sizeof(sparse_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from sparse_api without updating this list");
	};

	template <>
	struct block_entries<command_pool_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"command_pool_api::allocate is null",
			"command_pool_api::reset is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend command pool publishes no command_pool_api, or a shorter one than this build reads" };

		static_assert(sizeof(command_pool_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from command_pool_api without updating this list");
	};

	template <>
	struct block_entries<descriptor_arena_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"descriptor_arena_api::allocate is null",
			"descriptor_arena_api::reset is null",
		};

		static constexpr std::string_view BlockMissing{
			"the backend descriptor arena publishes no descriptor_arena_api, or a shorter one than this build reads"
		};

		static_assert(sizeof(descriptor_arena_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from descriptor_arena_api without updating this list");
	};

	template <>
	struct block_entries<render_command_api> final
	{
		static constexpr azo::array<std::string_view, 30> Names
		{
			"render_command_api::begin is null",
			"render_command_api::end is null",
			"render_command_api::barriers is null",
			"render_command_api::beginRendering is null",
			"render_command_api::endRendering is null",
			"render_command_api::setGraphicsPipeline is null",
			"render_command_api::setComputePipeline is null",
			"render_command_api::bindDescriptorSet is null",
			"render_command_api::pushConstants is null",
			"render_command_api::setViewport is null",
			"render_command_api::setScissor is null",
			"render_command_api::setBlendConstants is null",
			"render_command_api::setStencilReference is null",
			"render_command_api::setDepthBias is null",
			"render_command_api::setVertexBuffer is null",
			"render_command_api::setIndexBuffer is null",
			"render_command_api::draw is null",
			"render_command_api::drawIndexed is null",
			"render_command_api::dispatch is null",
			"render_command_api::copyBuffer is null",
			"render_command_api::copyBufferToTexture is null",
			"render_command_api::copyTextureToBuffer is null",
			"render_command_api::copyTexture is null",
			"render_command_api::clearBuffer is null",
			"render_command_api::clearTexture is null",
			"render_command_api::resolveTexture is null",
			"render_command_api::blit is null",
			"render_command_api::generateMips is null",
			"render_command_api::beginDebugLabel is null",
			"render_command_api::endDebugLabel is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend command list publishes no render_command_api, or a shorter one than this build reads" };

		static_assert(sizeof(render_command_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from render_command_api without updating this list");
	};

	template <>
	struct block_entries<aliasing_command_api> final
	{
		static constexpr azo::array<std::string_view, 1> Names
		{
			"aliasing_command_api::aliasBarriers is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no aliasing_command_api, or a shorter one than this build reads" };

		static_assert(sizeof(aliasing_command_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from aliasing_command_api without updating this list");
	};

	template <>
	struct block_entries<ray_tracing_command_api> final
	{
		static constexpr azo::array<std::string_view, 5> Names
		{
			"ray_tracing_command_api::setRayTracingPipeline is null",
			"ray_tracing_command_api::buildAccelerationStructures is null",
			"ray_tracing_command_api::copyAccelerationStructure is null",
			"ray_tracing_command_api::compactAccelerationStructure is null",
			"ray_tracing_command_api::traceRays is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no ray_tracing_command_api, or a shorter one than this build reads" };

		static_assert(sizeof(ray_tracing_command_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from ray_tracing_command_api without updating this list");
	};

	template <>
	struct block_entries<query_command_api> final
	{
		static constexpr azo::array<std::string_view, 5> Names
		{
			"query_command_api::resetQueryPool is null",
			"query_command_api::writeTimestamp is null",
			"query_command_api::beginQuery is null",
			"query_command_api::endQuery is null",
			"query_command_api::resolveQueryData is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no query_command_api, or a shorter one than this build reads" };

		static_assert(sizeof(query_command_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from query_command_api without updating this list");
	};

	template <>
	struct block_entries<pass_timestamp_api> final
	{
		static constexpr azo::array<std::string_view, 1> Names
		{
			"pass_timestamp_api::setPassTimestamps is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no pass_timestamp_api, or a shorter one than this build reads" };

		static_assert(sizeof(pass_timestamp_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from pass_timestamp_api without updating this list");
	};

	template <>
	struct block_entries<profile_zone_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"profile_zone_api::pushProfileZone is null",
			"profile_zone_api::popProfileZone is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no profile_zone_api, or a shorter one than this build reads" };

		static_assert(sizeof(profile_zone_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from profile_zone_api without updating this list");
	};

	template <>
	struct block_entries<indirect_api> final
	{
		static constexpr azo::array<std::string_view, 3> Names
		{
			"indirect_api::drawIndirect is null",
			"indirect_api::drawIndexedIndirect is null",
			"indirect_api::dispatchIndirect is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no indirect_api, or a shorter one than this build reads" };

		static_assert(sizeof(indirect_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from indirect_api without updating this list");
	};

	template <>
	struct block_entries<indirect_count_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"indirect_count_api::drawIndirectCount is null",
			"indirect_count_api::drawIndexedIndirectCount is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no indirect_count_api, or a shorter one than this build reads" };

		static_assert(sizeof(indirect_count_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from indirect_count_api without updating this list");
	};

	template <>
	struct block_entries<native_escape_api> final
	{
		static constexpr azo::array<std::string_view, 2> Names
		{
			"native_escape_api::beginNativeMutation is null",
			"native_escape_api::endNativeMutation is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend object publishes no native_escape_api, or a shorter one than this build reads" };

		static_assert(sizeof(native_escape_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from native_escape_api without updating this list");
	};

	template <>
	struct block_entries<swapchain_api> final
	{
		static constexpr azo::array<std::string_view, 13> Names
		{
			"swapchain_api::acquireNextImage is null",
			"swapchain_api::present is null",
			"swapchain_api::getBackBuffer is null",
			"swapchain_api::getBackBufferView is null",
			"swapchain_api::getPerImagePresentSemaphore is null",
			"swapchain_api::getFormat is null",
			"swapchain_api::getPresentMode is null",
			"swapchain_api::getImageCount is null",
			"swapchain_api::getWidth is null",
			"swapchain_api::getHeight is null",
			"swapchain_api::resize is null",
			"swapchain_api::setPresentMode is null",
			"swapchain_api::supportsReadback is null",
		};

		static constexpr std::string_view BlockMissing{ "the backend swapchain publishes no swapchain_api, or a shorter one than this build reads" };

		static_assert(sizeof(swapchain_api) == (BlockHeaderWords + Names.size()) * sizeof(any_dispatch_entry),
			"An entry was added to or removed from swapchain_api without updating this list");
	};

	template <typename Block>
	[[nodiscard]] std::size_t declared_entry_count(const Block & block) AZO_NOEXCEPT
	{
		constexpr std::size_t known = block_entries<Block>::Names.size();

		if (block.header.byteSize < sizeof(interface_header))
		{
			return 0;
		}

		const std::size_t declared = (block.header.byteSize - sizeof(interface_header)) / sizeof(any_dispatch_entry);

		return declared < known ? declared : known;
	}

	template <typename Block>
	[[nodiscard]] std::size_t first_missing_entry(const Block & block) AZO_NOEXCEPT
	{
		const std::size_t count = declared_entry_count(block);

		const std::span<const std::byte> words = std::as_bytes(std::span(&block, 1)).subspan(sizeof(interface_header));
		for (std::size_t index = 0; index < count; ++index)
		{
			any_dispatch_entry entry = nullptr;
			std::memcpy(static_cast<void *>(&entry), words.subspan(index * sizeof(any_dispatch_entry), sizeof(entry)).data(), sizeof(entry));
			if (entry == nullptr)
			{
				return index;
			}
		}

		return count;
	}

	template <typename Block>
	[[nodiscard]] bool require_complete_block(const Block * block, rhi::error * error) AZO_NOEXCEPT
	{
		constexpr std::size_t known = block_entries<Block>::Names.size();

		const std::size_t missing = first_missing_entry(*block);
		if (missing == known)
		{
			return true;
		}

		if (error != nullptr)
		{
			*error = rhi::error{
				.code = error_code::eValidationFailed,
				// NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
				.message = azo::rhi::detail_rhi::at(block_entries<Block>::Names, missing).data(),
			};
		}

		return false;
	}

	template <typename Block>
	[[nodiscard]] const Block * checked_block(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		if (impl == nullptr)
		{
			return nullptr;
		}

		const auto * block = query_block<Block>(impl);
		if (block == nullptr)
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code = error_code::eValidationFailed,
					// NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
					.message = block_entries<Block>::BlockMissing.data(),
				};
			}

			return nullptr;
		}

		return require_complete_block(block, error) ? block : nullptr;
	}

	template <typename Block>
	[[nodiscard]] bool checked_child(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		return checked_block<Block>(impl, error) != nullptr;
	}

	template <typename Block>
	[[nodiscard]] bool complete_if_published(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		const auto * block = query_block<Block>(impl);

		return block == nullptr || require_complete_block(block, error);
	}

	// A backend declines a block by not publishing it. A published block fills every entry.
	template <typename... Blocks>
	struct declinable_blocks final
	{
		static constexpr std::size_t Count = sizeof...(Blocks);

		[[nodiscard]] static bool complete(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			return (complete_if_published<Blocks>(impl, error) && ...);
		}
	};

	using declinable_device_blocks = declinable_blocks<present_api, placed_memory_api, ray_tracing_api, query_api, pipeline_cache_api, residency_api,
		deferred_release_api, resource_introspection_api, adoption_api, external_sharing_api>;

	using declinable_queue_blocks = declinable_blocks<sparse_api>;

	using declinable_command_list_blocks = declinable_blocks<aliasing_command_api, ray_tracing_command_api, query_command_api, pass_timestamp_api,
		profile_zone_api, indirect_api, indirect_count_api, native_escape_api>;

	static_assert(offsetof(command_list_blocks, caps) == (1 + declinable_command_list_blocks::Count) * sizeof(void *),
		"A block was added to or removed from command_list_blocks without updating declinable_command_list_blocks. A published block left off that "
		"list is called through without its entries ever being checked.");

	static_assert(sizeof(device_blocks) == (1 + declinable_device_blocks::Count) * sizeof(void *),
		"A block was added to or removed from device_blocks without updating declinable_device_blocks. A published block left off that list is "
		"called through without its entries ever being checked.");

	static_assert(offsetof(queue_blocks, deviceBlocks) == (1 + declinable_queue_blocks::Count) * sizeof(void *) &&
				  sizeof(queue_blocks) == offsetof(queue_blocks, deviceImpl) + sizeof(void *),
		"A block was added to or removed from queue_blocks without updating declinable_queue_blocks. A published block left off that list is "
		"called through without its entries ever being checked.");

	static_assert(offsetof(command_list_blocks, caps) == (1 + declinable_command_list_blocks::Count) * sizeof(void *) &&
				  sizeof(command_list_blocks) == offsetof(command_list_blocks, queueType) + alignof(command_list_blocks),
		"A block was added to or removed from command_list_blocks without updating declinable_command_list_blocks. A published block left off "
		"that list is called through without its entries ever being checked.");

	[[nodiscard]] inline bool checked_queue(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		return checked_child<queue_api>(impl, error) && declinable_queue_blocks::complete(impl, error);
	}

	[[nodiscard]] inline bool checked_command_list(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		return checked_child<render_command_api>(impl, error) && declinable_command_list_blocks::complete(impl, error);
	}

	[[nodiscard]] AZO_RHI_API const char * missing_required_feature_message(device_feature feature) AZO_NOEXCEPT;

	[[nodiscard]] AZO_RHI_API backend_block_set * resolve_device_blocks(void *& deviceImpl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT;

	AZO_RHI_API void release_device_blocks(backend_block_set * blocks) AZO_NOEXCEPT;

	[[nodiscard]] inline rhi::result<void> check_threading(const device_desc & desc) AZO_NOEXCEPT
	{
		if (desc.threading != threading_mode::eCooperative || desc.sync.is_complete())
		{
			return {};
		}

		return rhi::error{
			.code	 = error_code::eInvalidArgument,
			.message = "a cooperative device needs a complete sync_ops: create, destroy, acquire, tryAcquire, and release",
		};
	}

	[[nodiscard]] inline rhi::result<void> check_device_desc(const device_desc & desc) AZO_NOEXCEPT
	{
		if (rhi::result<void> threading = check_threading(desc); !threading)
		{
			return threading;
		}

		if (desc.maxOpenCommandListsPerQueue == 0)
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "maxOpenCommandListsPerQueue must allow at least one open command list",
			};
		}

		return {};
	}

	[[nodiscard]] inline rhi::result<void> check_sampler_desc(const sampler_desc & desc, const device_caps & caps) AZO_NOEXCEPT
	{
		if (desc.mipLodBias != 0.0f && !caps.supportsSamplerLodBias)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedFeature,
				.message = "this device does not apply a sampler LOD bias, so pass the bias to the shader's sample call instead",
			};
		}

		if (!(desc.mipLodBias >= caps.minSamplerLodBias && desc.mipLodBias <= caps.maxSamplerLodBias))
		{
			return rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the sampler LOD bias is outside device_caps::minSamplerLodBias to device_caps::maxSamplerLodBias",
			};
		}

		return {};
	}

	AZO_RHI_API void release_undrivable_device(void * deviceImpl) AZO_NOEXCEPT;

} // namespace azo::rhi::detail_rhi

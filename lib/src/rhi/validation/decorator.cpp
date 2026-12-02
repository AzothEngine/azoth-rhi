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

#include "validation/decorator.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/blocks/command_list.hpp"
#include "azoth/rhi/backend/blocks/command_pool.hpp"
#include "azoth/rhi/backend/blocks/descriptor_arena.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/blocks/native_object.hpp"
#include "azoth/rhi/backend/blocks/queue.hpp"
#include "azoth/rhi/backend/blocks/swapchain.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/allocator.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/rhi/validation/registry.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <thread>
#include <utility>

namespace azo::rhi::validation
{

	template <>
	[[nodiscard]] const core_device_api * inner_block<core_device_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.core;
	}

	template <>
	[[nodiscard]] const present_api * inner_block<present_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.present;
	}

	template <>
	[[nodiscard]] const placed_memory_api * inner_block<placed_memory_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.placedMemory;
	}

	template <>
	[[nodiscard]] const ray_tracing_api * inner_block<ray_tracing_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.rayTracing;
	}

	template <>
	[[nodiscard]] const query_api * inner_block<query_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.query;
	}

	template <>
	[[nodiscard]] const pipeline_cache_api * inner_block<pipeline_cache_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.pipelineCache;
	}

	template <>
	[[nodiscard]] const residency_api * inner_block<residency_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.residency;
	}

	template <>
	[[nodiscard]] const deferred_release_api * inner_block<deferred_release_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.deferredRelease;
	}

	template <>
	[[nodiscard]] const resource_introspection_api * inner_block<resource_introspection_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.introspection;
	}

	template <>
	[[nodiscard]] const adoption_api * inner_block<adoption_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.adoption;
	}

	template <>
	[[nodiscard]] const external_sharing_api * inner_block<external_sharing_api>(wrapped_device * self) AZO_NOEXCEPT
	{
		return self->blocks.externalSharing;
	}

	template <>
	[[nodiscard]] const queue_api * inner_block<queue_api>(wrapped_queue * self) AZO_NOEXCEPT
	{
		return self->blocks.core;
	}

	template <>
	[[nodiscard]] const sparse_api * inner_block<sparse_api>(wrapped_queue * self) AZO_NOEXCEPT
	{
		return self->blocks.sparse;
	}

	template <>
	[[nodiscard]] const command_pool_api * inner_block<command_pool_api>(wrapped_command_pool * self) AZO_NOEXCEPT
	{
		return self->blocks;
	}

	template <>
	[[nodiscard]] const descriptor_arena_api * inner_block<descriptor_arena_api>(wrapped_descriptor_arena * self) AZO_NOEXCEPT
	{
		return self->blocks;
	}

	template <>
	[[nodiscard]] const render_command_api * inner_block<render_command_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.render;
	}

	template <>
	[[nodiscard]] const aliasing_command_api * inner_block<aliasing_command_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.aliasing;
	}

	template <>
	[[nodiscard]] const ray_tracing_command_api * inner_block<ray_tracing_command_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.rayTracing;
	}

	template <>
	[[nodiscard]] const query_command_api * inner_block<query_command_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.query;
	}

	template <>
	[[nodiscard]] const pass_timestamp_api * inner_block<pass_timestamp_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.passTimestamps;
	}

	template <>
	[[nodiscard]] const profile_zone_api * inner_block<profile_zone_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.profileZones;
	}

	template <>
	[[nodiscard]] const indirect_api * inner_block<indirect_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.indirect;
	}

	template <>
	[[nodiscard]] const indirect_count_api * inner_block<indirect_count_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.indirectCount;
	}

	template <>
	[[nodiscard]] const native_escape_api * inner_block<native_escape_api>(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return self->blocks.nativeEscape;
	}

	template <>
	[[nodiscard]] const swapchain_api * inner_block<swapchain_api>(wrapped_swapchain * self) AZO_NOEXCEPT
	{
		return self->blocks;
	}

	namespace
	{

		void * validated_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT;
		void * validated_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		void * validated_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		void * validated_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		void * validated_allocate_command_list(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT;
		bool validated_command_pool_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
		void validated_destroy_device(void * impl) AZO_NOEXCEPT;
		bool validated_destroy(void * impl, resource_type type, raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool validated_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		void apply_pending_ownership(device_validator & validator, const wrapped_command_list & list) AZO_NOEXCEPT;
		bool submitted_ownership_is_legal(device_validator & validator, std::span<const command_list * const> lists, rhi::error * error) AZO_NOEXCEPT;
		bool submitted_states_are_legal(device_validator & validator, std::span<const command_list * const> lists, rhi::error * error) AZO_NOEXCEPT;
		bool validated_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool validated_arena_reset(void * impl, retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
		bool validated_barriers(void * impl, const barrier_batch & batch, rhi::error * error) AZO_NOEXCEPT;
		bool validated_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT;
		bool validated_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT;
		bool validated_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error * error) AZO_NOEXCEPT;
		bool validated_clear_buffer(
			void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT;
		bool validated_clear_texture(
			void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT;
		bool validated_build_acceleration_structures(void * impl, std::span<const acceleration_structure_build_desc> builds, rhi::error * error) AZO_NOEXCEPT;
		const char * copy_buffer_usage(device_validator & validator, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset,
			std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
		const char * copy_buffer_to_texture_usage(
			device_validator & validator, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
		const char * copy_texture_to_buffer_usage(
			device_validator & validator, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
		const char * copy_texture_usage(
			device_validator & validator, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
		const char * resolve_texture_usage(
			device_validator & validator, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT;
		const char * blit_usage(device_validator & validator, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter,
			rhi::error * error) AZO_NOEXCEPT;
		const char * resolve_query_data_usage(device_validator & validator, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount,
			buffer_handle dst, std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT;
		texture_view_handle validated_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		graphics_pipeline_handle validated_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		descriptor_set_layout_handle validated_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		query_pool_handle validated_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		descriptor_set_handle validated_allocate_descriptor_set(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		validation_message_counts validated_validation_message_counts(void * impl) AZO_NOEXCEPT;
		bool clear_buffer_names_no_work(wrapped_command_list * self, buffer_handle buffer, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT;
		bool clear_texture_names_no_work(wrapped_command_list * self, texture_handle texture, std::span<const texture_subresource_range> ranges) AZO_NOEXCEPT;
		bool validated_begin(void * impl, rhi::error * error) AZO_NOEXCEPT;
		bool validated_end(void * impl, rhi::error * error) AZO_NOEXCEPT;
		bool validated_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool validated_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT;
		bool validated_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
		bool validated_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
		bool validated_set_ray_tracing_pipeline(void * impl, ray_tracing_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
		bool validated_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
			rhi::error * error) AZO_NOEXCEPT;
		bool validated_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
			std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT;
		bool validated_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT;
		bool validated_end_native_mutation(void * impl, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		present_result validated_present(
			void * impl, std::uint32_t imageIndex, binary_semaphore_handle renderFinished, void * queueImpl, rhi::error * error) AZO_NOEXCEPT;

		constexpr std::uint32_t PackedBindings	= 16;
		constexpr std::uint64_t BindingTypeMask = 0xFu;

		[[nodiscard]] std::uint64_t pack_binding_types(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT
		{
			std::uint64_t packed = 0;
			for (const descriptor_binding & binding : desc.bindings)
			{
				if (binding.binding >= PackedBindings)
				{
					continue;
				}

				packed |= (static_cast<std::uint64_t>(std::to_underlying(binding.type)) + 1u) << (binding.binding * 4u);
			}

			return packed;
		}

		[[nodiscard]] std::uint64_t pack_layout(const descriptor_set_layout_handle layout) AZO_NOEXCEPT
		{
			return static_cast<std::uint64_t>(layout.index) | (static_cast<std::uint64_t>(layout.generation) << 32u);
		}

		graphics_pipeline_handle validated_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			if (self->validator->checks_state())
			{
				const std::uint32_t attachments = std::min<std::uint32_t>(desc.blend.attachmentCount, desc.blend.attachments.size());
				for (std::uint32_t slot = 0; slot < attachments; ++slot)
				{
					if (!azo::rhi::detail_rhi::at(desc.blend.attachments, slot).blendEnable || slot >= desc.renderTarget.colorFormatCount)
					{
						continue;
					}

					const rhi::format format = azo::rhi::detail_rhi::at(desc.renderTarget.colorFormats, slot);
					if (format == format::eUndefined || self->blocks.core->getFormatSupport(self->inner, format).blendable)
					{
						continue;
					}

					return self->validator->fail_value<graphics_pipeline_handle>(
						error, "a blend enabled on an attachment in a format this device does not advertise as blendable");
				}
			}

			return recording<resource_type::eGraphicsPipeline, &core_device_api::createGraphicsPipeline>::call(impl, desc, error);
		}

		texture_view_handle validated_create_texture_view(
			void * impl, const texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			if (!all_usable(*self->validator, texture))
			{
				return self->validator->fail_value<texture_view_handle>(error, "a texture view of a texture this device has already taken back");
			}

			rhi::format format = desc.format;
			if (format == format::eUndefined)
			{
				const resource_record * parent = self->validator->handles().lookup(registered_handle{
					.type		= resource_type::eTexture,
					.index		= texture.index,
					.generation = texture.generation,
				});

				if (parent != nullptr)
				{
					format = static_cast<rhi::format>(parent->format.load(std::memory_order_relaxed));
				}
			}

			const texture_view_handle view = self->blocks.core->createTextureView(self->inner, texture, desc, error);
			if (view.is_valid())
			{
				const registered_handle registered
				{
					.type		= resource_type::eTextureView,
					.index		= view.index,
					.generation = view.generation,
				};

				if (self->validator->handles().record(registered) && format != format::eUndefined)
				{
					self->validator->handles().lookup(registered)->format.store(std::to_underlying(format), std::memory_order_relaxed);
				}
			}

			return view;
		}

		descriptor_set_layout_handle validated_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			if (!argument_is_usable(*self->validator, desc))
			{
				return self->validator->fail_value<descriptor_set_layout_handle>(
					error, "a descriptor set layout bakes in an immutable sampler this device has already taken back");
			}

			const descriptor_set_layout_handle layout = self->blocks.core->createDescriptorSetLayout(self->inner, desc, error);
			if (!layout.is_valid())
			{
				return layout;
			}

			const registered_handle registered
			{
				.type		= resource_type::eDescriptorSetLayout,
				.index		= layout.index,
				.generation = layout.generation,
			};

			if (self->validator->handles().record(registered))
			{
				self->validator->handles().lookup(registered)->detail.store(pack_binding_types(desc), std::memory_order_relaxed);
			}

			return layout;
		}

		query_pool_handle validated_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			if (desc.queryCount == 0)
			{
				return self->validator->fail_value<query_pool_handle>(error, "query pool creation asked for no queries");
			}

			const query_pool_handle pool = self->blocks.query->createQueryPool(self->inner, desc, error);
			if (pool.is_valid())
			{
				AZO_DISCARD(self->validator->handles().record(registered_handle{
					.type		= resource_type::eQueryPool,
					.index		= pool.index,
					.generation = pool.generation,
				}));
			}

			return pool;
		}

		descriptor_set_handle validated_allocate_descriptor_set(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_descriptor_arena *>(impl);

			if (!all_usable(*self->validator, desc.layout))
			{
				return self->validator->fail_value<descriptor_set_handle>(
					error, "a descriptor set allocated against a layout this device has already taken back");
			}

			const descriptor_set_handle set = self->blocks->allocate(self->inner, desc, error);
			if (!set.is_valid())
			{
				return set;
			}

			const registered_handle registered
			{
				.type		= resource_type::eDescriptorSet,
				.index		= set.index,
				.generation = set.generation,
			};

			if (self->validator->handles().record(registered))
			{
				resource_record * record = self->validator->handles().lookup(registered);
				record->detail.store(pack_layout(desc.layout), std::memory_order_relaxed);

				record->origin.store(self->id, std::memory_order_relaxed);
			}

			return set;
		}

		[[nodiscard]] bool write_matches_layout(
			wrapped_device * self, const descriptor_set_handle set, const std::uint32_t binding, const descriptor_type type, rhi::error * error) AZO_NOEXCEPT
		{
			const resource_record * setRecord = self->validator->handles().lookup(registered_handle{
				.type		= resource_type::eDescriptorSet,
				.index		= set.index,
				.generation = set.generation,
			});

			if (setRecord == nullptr)
			{
				return true;
			}

			const std::uint64_t packedLayout = setRecord->detail.load(std::memory_order_relaxed);
			const resource_record * layout	 = self->validator->handles().lookup(registered_handle{
				.type		= resource_type::eDescriptorSetLayout,
				.index		= static_cast<std::uint32_t>(packedLayout & 0xFFFFFFFFu),
				.generation = static_cast<std::uint32_t>(packedLayout >> 32u),
			});

			if (layout == nullptr || binding >= PackedBindings)
			{
				return true;
			}

			const std::uint64_t declared = (layout->detail.load(std::memory_order_relaxed) >> (binding * 4u)) & BindingTypeMask;
			if (declared == 0)
			{
				return self->validator->fail(error, "a descriptor write names a binding its set's layout never declared");
			}

			if (declared - 1u != static_cast<std::uint64_t>(std::to_underlying(type)))
			{
				return self->validator->fail(error, "a descriptor write names a binding its set's layout declared as a different descriptor type");
			}

			return true;
		}

		[[nodiscard]] descriptor_type write_type(const descriptor_write_buffer & write) AZO_NOEXCEPT
		{
			return write.type;
		}

		[[nodiscard]] descriptor_type write_type(const descriptor_write_texture & write) AZO_NOEXCEPT
		{
			return write.type;
		}

		[[nodiscard]] descriptor_type write_type(const descriptor_write_sampler & /*unused*/) AZO_NOEXCEPT
		{
			return descriptor_type::eSampler;
		}

		[[nodiscard]] descriptor_type write_type(const descriptor_write_acceleration_structure & /*unused*/) AZO_NOEXCEPT
		{
			return descriptor_type::eAccelerationStructure;
		}

		template <class Write, auto Member>
		struct validated_writes;

		template <class Write, class Block, bool (*Block::*Member)(void *, std::span<const Write>, rhi::error *) AZO_NOEXCEPT>
		struct validated_writes<Write, Member>
		{
			static bool call(void * impl, std::span<const Write> writes, rhi::error * error) AZO_NOEXCEPT
			{
				auto * self = static_cast<wrapped_device *>(impl);

				if (!argument_is_usable(*self->validator, writes))
				{
					return self->validator->fail(error, "a descriptor write names a resource this device has already taken back");
				}

				if (self->validator->checks_state())
				{
					for (const Write & write : writes)
					{
						if (!write_matches_layout(self, write.set, write.binding, write_type(write), error))
						{
							return false;
						}
					}
				}

				return (inner_block<Block>(self)->*Member)(self->inner, writes, error);
			}
		};

		const core_device_api & validating_core_device_api() AZO_NOEXCEPT
		{
			static const core_device_api block
			{
				.getGraphicsApiId			= &forward<&core_device_api::getGraphicsApiId>::call,
				.getGraphicsApiName			= &forward<&core_device_api::getGraphicsApiName>::call,
				.createBuffer				= &recording<resource_type::eBuffer, &core_device_api::createBuffer>::call,
				.createTexture				= &recording<resource_type::eTexture, &core_device_api::createTexture>::call,
				.createTextureView			= &validated_create_texture_view,
				.createSampler				= &recording<resource_type::eSampler, &core_device_api::createSampler>::call,
				.createDescriptorSetLayout	= &validated_create_descriptor_set_layout,
				.createPipelineLayout		= &recording<resource_type::ePipelineLayout, &core_device_api::createPipelineLayout>::call,
				.createGraphicsPipeline		= &validated_create_graphics_pipeline,
				.createComputePipeline		= &recording<resource_type::eComputePipeline, &core_device_api::createComputePipeline>::call,
				.createTimeline				= &recording<resource_type::eTimeline, &core_device_api::createTimeline>::call,
				.createBinarySemaphore		= &recording<resource_type::eBinarySemaphore, &core_device_api::createBinarySemaphore>::call,
				.createDescriptorArena		= &validated_create_descriptor_arena,
				.createCommandPool			= &validated_create_command_pool,
				.getQueue					= &validated_get_queue,
				.map						= &checked<&core_device_api::map>::call,
				.unmap						= &checked<&core_device_api::unmap>::call,
				.flushMappedRange			= &checked<&core_device_api::flushMappedRange>::call,
				.invalidateMappedRange		= &checked<&core_device_api::invalidateMappedRange>::call,
				.updateDescriptorsBuffer	= &validated_writes<descriptor_write_buffer, &core_device_api::updateDescriptorsBuffer>::call,
				.updateDescriptorsTexture	= &validated_writes<descriptor_write_texture, &core_device_api::updateDescriptorsTexture>::call,
				.updateDescriptorsSampler	= &validated_writes<descriptor_write_sampler, &core_device_api::updateDescriptorsSampler>::call,
				.getCaps					= &forward<&core_device_api::getCaps>::call,
				.getFormatSupport			= &forward<&core_device_api::getFormatSupport>::call,
				.getAdapterInfo				= &forward<&core_device_api::getAdapterInfo>::call,
				.getValidationMessageCounts = &validated_validation_message_counts,
				.destroy					= &validated_destroy,
				.collectGarbage				= &forward<&core_device_api::collectGarbage>::call,
				.collectGarbageTimeline		= &checked<&core_device_api::collectGarbageTimeline>::call,
				.destroyDevice				= &validated_destroy_device,
			};

			return block;
		}

		const present_api & validating_present_api() AZO_NOEXCEPT
		{
			static const present_api block
			{
				.createSwapchain = &validated_create_swapchain,
			};

			return block;
		}

		const placed_memory_api & validating_placed_memory_api() AZO_NOEXCEPT
		{
			static const placed_memory_api block
			{
				.createHeap			  = &recording<resource_type::eHeap, &placed_memory_api::createHeap>::call,
				.createPlacedBuffer	  = &recording<resource_type::eBuffer, &placed_memory_api::createPlacedBuffer>::call,
				.createPlacedTexture  = &recording<resource_type::eTexture, &placed_memory_api::createPlacedTexture>::call,
				.getTextureMemoryInfo = &forward<&placed_memory_api::getTextureMemoryInfo>::call,
				.getBufferMemoryInfo  = &forward<&placed_memory_api::getBufferMemoryInfo>::call,
			};

			return block;
		}

		const ray_tracing_api & validating_ray_tracing_api() AZO_NOEXCEPT
		{
			static const ray_tracing_api block
			{
				.createRayTracingPipeline	 = &recording<resource_type::eRayTracingPipeline, &ray_tracing_api::createRayTracingPipeline>::call,
				.createAccelerationStructure = &recording<resource_type::eAccelerationStructure, &ray_tracing_api::createAccelerationStructure>::call,
				.updateDescriptorsAccelerationStructure =
					&validated_writes<descriptor_write_acceleration_structure, &ray_tracing_api::updateDescriptorsAccelerationStructure>::call,
			};

			return block;
		}

		const query_api & validating_query_api() AZO_NOEXCEPT
		{
			static const query_api block
			{
				.createQueryPool	= &validated_create_query_pool,
				.calibrateTimestamp = &forward<&query_api::calibrateTimestamp>::call,
			};

			return block;
		}

		const pipeline_cache_api & validating_pipeline_cache_api() AZO_NOEXCEPT
		{
			static const pipeline_cache_api block
			{
				.createPipelineCache  = &recording<resource_type::ePipelineCache, &pipeline_cache_api::createPipelineCache>::call,
				.getPipelineCacheData = &checked<&pipeline_cache_api::getPipelineCacheData>::call,
			};

			return block;
		}

		const resource_introspection_api & validating_resource_introspection_api() AZO_NOEXCEPT
		{
			static const resource_introspection_api block
			{
				.getTextureInfo = &checked<&resource_introspection_api::getTextureInfo>::call,
				.getBufferInfo	= &checked<&resource_introspection_api::getBufferInfo>::call,
			};

			return block;
		}

		const residency_api & validating_residency_api() AZO_NOEXCEPT
		{
			static const residency_api block
			{
				.queryMemoryBudget	  = &forward<&residency_api::queryMemoryBudget>::call,
				.setResidencyPriority = &checked<&residency_api::setResidencyPriority>::call,
			};

			return block;
		}

		const deferred_release_api & validating_deferred_release_api() AZO_NOEXCEPT
		{
			static const deferred_release_api block
			{
				.hasPendingReleases = &forward<&deferred_release_api::hasPendingReleases>::call,
				.releaseCompleted	= &forward<&deferred_release_api::releaseCompleted>::call,
			};

			return block;
		}

		const adoption_api & validating_adoption_api() AZO_NOEXCEPT
		{
			static const adoption_api block
			{
				.adoptBuffer			  = &recording_adopted<resource_type::eBuffer, &adoption_api::adoptBuffer>::call,
				.adoptTexture			  = &recording_adopted<resource_type::eTexture, &adoption_api::adoptTexture>::call,
				.getNativeBuffer		  = &checked<&adoption_api::getNativeBuffer>::call,
				.getNativeTexture		  = &checked<&adoption_api::getNativeTexture>::call,
				.adoptTextureView		  = &recording_adopted<resource_type::eTextureView, &adoption_api::adoptTextureView>::call,
				.adoptSampler			  = &recording_adopted<resource_type::eSampler, &adoption_api::adoptSampler>::call,
				.getNativeTextureView	  = &checked<&adoption_api::getNativeTextureView>::call,
				.getNativeSampler		  = &checked<&adoption_api::getNativeSampler>::call,
				.adoptTimeline			  = &recording<resource_type::eTimeline, &adoption_api::adoptTimeline>::call,
				.adoptBinarySemaphore	  = &recording<resource_type::eBinarySemaphore, &adoption_api::adoptBinarySemaphore>::call,
				.getNativeTimeline		  = &checked<&adoption_api::getNativeTimeline>::call,
				.getNativeBinarySemaphore = &checked<&adoption_api::getNativeBinarySemaphore>::call,
			};

			return block;
		}

		const external_sharing_api & validating_external_sharing_api() AZO_NOEXCEPT
		{
			static const external_sharing_api block
			{
				.exportBuffer		   = &checked<&external_sharing_api::exportBuffer>::call,
				.exportHeap			   = &checked<&external_sharing_api::exportHeap>::call,
				.exportTexture		   = &checked<&external_sharing_api::exportTexture>::call,
				.exportTimeline		   = &checked<&external_sharing_api::exportTimeline>::call,
				.exportBinarySemaphore = &checked<&external_sharing_api::exportBinarySemaphore>::call,
				.importBuffer		   = &recording<resource_type::eBuffer, &external_sharing_api::importBuffer>::call,
				.importHeap			   = &recording<resource_type::eHeap, &external_sharing_api::importHeap>::call,
				.importTexture		   = &recording<resource_type::eTexture, &external_sharing_api::importTexture>::call,
				.importTimeline		   = &recording<resource_type::eTimeline, &external_sharing_api::importTimeline>::call,
				.importBinarySemaphore = &recording<resource_type::eBinarySemaphore, &external_sharing_api::importBinarySemaphore>::call,
				.closeExportedHandle   = &forward<&external_sharing_api::closeExportedHandle>::call,
			};

			return block;
		}

		const queue_api & validating_queue_api() AZO_NOEXCEPT
		{
			static const queue_api block
			{
				.getType		   = &forward<&queue_api::getType>::call,
				.submit			   = &validated_submit,
				.waitIdle		   = &forward<&queue_api::waitIdle>::call,
				.getCompletedValue = &checked<&queue_api::getCompletedValue>::call,
				.wait			   = &checked<&queue_api::wait>::call,
				.signal			   = &checked<&queue_api::signal>::call,
				.beginDebugLabel   = &forward<&queue_api::beginDebugLabel>::call,
				.endDebugLabel	   = &forward<&queue_api::endDebugLabel>::call,
			};

			return block;
		}

		const sparse_api & validating_sparse_api() AZO_NOEXCEPT
		{
			static const sparse_api block
			{
				.bindSparse = &validated_bind_sparse,
			};

			return block;
		}

		const command_pool_api & validating_command_pool_api() AZO_NOEXCEPT
		{
			static const command_pool_api block
			{
				.allocate = &validated_allocate_command_list,
				.reset	  = &validated_command_pool_reset,
			};

			return block;
		}

		const descriptor_arena_api & validating_descriptor_arena_api() AZO_NOEXCEPT
		{
			static const descriptor_arena_api block
			{
				.allocate = &validated_allocate_descriptor_set,
				.reset	  = &validated_arena_reset,
			};

			return block;
		}

		template <bool ChecksThread>
		const render_command_api & validating_render_command_api() AZO_NOEXCEPT
		{
			static const render_command_api block
			{
				.begin				 = &validated_begin,
				.end				 = &validated_end,
				.barriers			 = &validated_barriers,
				.beginRendering		 = &validated_begin_rendering,
				.endRendering		 = &validated_end_rendering,
				.setGraphicsPipeline = &validated_set_graphics_pipeline,
				.setComputePipeline	 = &validated_set_compute_pipeline,
				.bindDescriptorSet	 = &recorded_checked_entry<ChecksThread, &render_command_api::bindDescriptorSet>::call,
				.pushConstants		 = &recorded_checked_entry<ChecksThread, &render_command_api::pushConstants>::call,
				.setViewport		 = &recorded_entry<ChecksThread, &render_command_api::setViewport>::call,
				.setScissor			 = &recorded_entry<ChecksThread, &render_command_api::setScissor>::call,
				.setBlendConstants	 = &recorded_entry<ChecksThread, &render_command_api::setBlendConstants>::call,
				.setStencilReference = &recorded_entry<ChecksThread, &render_command_api::setStencilReference>::call,
				.setDepthBias		 = &recorded_entry<ChecksThread, &render_command_api::setDepthBias>::call,
				.setVertexBuffer	 = &recorded_checked_entry<ChecksThread, &render_command_api::setVertexBuffer>::call,
				.setIndexBuffer		 = &recorded_checked_entry<ChecksThread, &render_command_api::setIndexBuffer>::call,
				.draw				 = &validated_draw,
				.drawIndexed		 = &validated_draw_indexed,
				.dispatch			 = &validated_dispatch,
				.copyBuffer			 = &outside_rendering<ChecksThread, &render_command_api::copyBuffer, &copy_buffer_usage>::call,
				.copyBufferToTexture = &outside_rendering<ChecksThread, &render_command_api::copyBufferToTexture, &copy_buffer_to_texture_usage>::call,
				.copyTextureToBuffer = &outside_rendering<ChecksThread, &render_command_api::copyTextureToBuffer, &copy_texture_to_buffer_usage>::call,
				.copyTexture		 = &outside_rendering<ChecksThread, &render_command_api::copyTexture, &copy_texture_usage>::call,
				.clearBuffer		 = &validated_clear_buffer,
				.clearTexture		 = &validated_clear_texture,
				.resolveTexture		 = &outside_rendering<ChecksThread, &render_command_api::resolveTexture, &resolve_texture_usage>::call,
				.blit				 = &outside_rendering<ChecksThread, &render_command_api::blit, &blit_usage>::call,
				.generateMips		 = &validated_generate_mips,
				.beginDebugLabel	 = &recorded_entry<ChecksThread, &render_command_api::beginDebugLabel>::call,
				.endDebugLabel		 = &recorded_entry<ChecksThread, &render_command_api::endDebugLabel>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const aliasing_command_api & validating_aliasing_command_api() AZO_NOEXCEPT
		{
			static const aliasing_command_api block
			{
				.aliasBarriers = &validated_alias_barriers,
			};

			return block;
		}

		template <bool ChecksThread>
		const ray_tracing_command_api & validating_ray_tracing_command_api() AZO_NOEXCEPT
		{
			static const ray_tracing_command_api block
			{
				.setRayTracingPipeline		  = &validated_set_ray_tracing_pipeline,
				.buildAccelerationStructures  = &validated_build_acceleration_structures,
				.copyAccelerationStructure	  = &recorded_checked_entry<ChecksThread, &ray_tracing_command_api::copyAccelerationStructure>::call,
				.compactAccelerationStructure = &recorded_checked_entry<ChecksThread, &ray_tracing_command_api::compactAccelerationStructure>::call,
				.traceRays					  = &outside_rendering_with_ray_tracing<ChecksThread, &ray_tracing_command_api::traceRays>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const query_command_api & validating_query_command_api() AZO_NOEXCEPT
		{
			static const query_command_api block
			{
				.resetQueryPool	  = &recorded_checked_entry<ChecksThread, &query_command_api::resetQueryPool>::call,
				.writeTimestamp	  = &validated_write_timestamp,
				.beginQuery		  = &recorded_checked_entry<ChecksThread, &query_command_api::beginQuery>::call,
				.endQuery		  = &recorded_checked_entry<ChecksThread, &query_command_api::endQuery>::call,
				.resolveQueryData = &outside_rendering<ChecksThread, &query_command_api::resolveQueryData, &resolve_query_data_usage>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const pass_timestamp_api & validating_pass_timestamp_api() AZO_NOEXCEPT
		{
			static const pass_timestamp_api block
			{
				.setPassTimestamps = &outside_rendering<ChecksThread, &pass_timestamp_api::setPassTimestamps>::call,
			};

			return block;
		}

		const profile_zone_api & validating_profile_zone_api() AZO_NOEXCEPT
		{
			static const profile_zone_api block
			{
				.pushProfileZone = &on_recording_thread<&profile_zone_api::pushProfileZone>::call,
				.popProfileZone	 = &on_recording_thread<&profile_zone_api::popProfileZone>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const indirect_api & validating_indirect_api() AZO_NOEXCEPT
		{
			static const indirect_api block
			{
				.drawIndirect		 = &inside_rendering_with_graphics<ChecksThread, &indirect_api::drawIndirect>::call,
				.drawIndexedIndirect = &inside_rendering_with_graphics<ChecksThread, &indirect_api::drawIndexedIndirect>::call,
				.dispatchIndirect	 = &outside_rendering_with_compute<ChecksThread, &indirect_api::dispatchIndirect>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const indirect_count_api & validating_indirect_count_api() AZO_NOEXCEPT
		{
			static const indirect_count_api block
			{
				.drawIndirectCount		  = &inside_rendering_with_graphics<ChecksThread, &indirect_count_api::drawIndirectCount>::call,
				.drawIndexedIndirectCount = &inside_rendering_with_graphics<ChecksThread, &indirect_count_api::drawIndexedIndirectCount>::call,
			};

			return block;
		}

		template <bool ChecksThread>
		const native_escape_api & validating_native_escape_api() AZO_NOEXCEPT
		{
			static const native_escape_api block
			{
				.beginNativeMutation = &recorded_checked_entry<ChecksThread, &native_escape_api::beginNativeMutation>::call,
				.endNativeMutation	 = &validated_end_native_mutation,
			};

			return block;
		}

		void record_back_buffer(wrapped_swapchain * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			const registered_handle registered
			{
				.type		= type,
				.index		= index,
				.generation = generation,
			};

			if (self->validator->handles().lookup(registered) == nullptr && !self->validator->handles().record(registered))
			{
				return;
			}

			const rhi::format format = self->blocks->getFormat(self->inner);
			if (format != format::eUndefined)
			{
				self->validator->handles().lookup(registered)->format.store(std::to_underlying(format), std::memory_order_relaxed);
			}
		}

		texture_handle validated_get_back_buffer(void * impl, const std::uint32_t imageIndex) AZO_NOEXCEPT
		{
			auto * self					 = static_cast<wrapped_swapchain *>(impl);
			const texture_handle texture = self->blocks->getBackBuffer(self->inner, imageIndex);
			if (texture.is_valid())
			{
				record_back_buffer(self, resource_type::eTexture, texture.index, texture.generation);
			}

			return texture;
		}

		texture_view_handle validated_get_back_buffer_view(void * impl, const std::uint32_t imageIndex) AZO_NOEXCEPT
		{
			auto * self					   = static_cast<wrapped_swapchain *>(impl);
			const texture_view_handle view = self->blocks->getBackBufferView(self->inner, imageIndex);
			if (view.is_valid())
			{
				record_back_buffer(self, resource_type::eTextureView, view.index, view.generation);
			}

			return view;
		}

		const swapchain_api & validating_swapchain_api() AZO_NOEXCEPT
		{
			static const swapchain_api block
			{
				.acquireNextImage			 = &forward<&swapchain_api::acquireNextImage>::call,
				.present					 = &validated_present,
				.getBackBuffer				 = &validated_get_back_buffer,
				.getBackBufferView			 = &validated_get_back_buffer_view,
				.getPerImagePresentSemaphore = &vending<resource_type::eBinarySemaphore, &swapchain_api::getPerImagePresentSemaphore>::call,
				.getFormat					 = &forward<&swapchain_api::getFormat>::call,
				.getPresentMode				 = &forward<&swapchain_api::getPresentMode>::call,
				.getImageCount				 = &forward<&swapchain_api::getImageCount>::call,
				.getWidth					 = &forward<&swapchain_api::getWidth>::call,
				.getHeight					 = &forward<&swapchain_api::getHeight>::call,
				.resize						 = &forward<&swapchain_api::resize>::call,
				.setPresentMode				 = &forward<&swapchain_api::setPresentMode>::call,
				.supportsReadback			 = &forward<&swapchain_api::supportsReadback>::call,
			};

			return block;
		}

		template <class Block, const Block & (*Table)() AZO_NOEXCEPT>
		struct wrapped_block final
		{
			[[nodiscard]] static const void * match(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
			{
				auto * self = static_cast<block_wrapper_of<Block> *>(object);
				if (id != interface_traits<Block>::Id || minVersion > interface_traits<Block>::Version || inner_block<Block>(self) == nullptr)
				{
					return nullptr;
				}

				return &Table();
			}
		};

		void * inner_object(void * impl) AZO_NOEXCEPT
		{
			return static_cast<wrapped_object *>(impl)->inner;
		}

		const native_object_api & validating_native_object_api() AZO_NOEXCEPT
		{
			static const native_object_api block{ .inner = &inner_object };

			return block;
		}

		struct native_object_block final
		{
			[[nodiscard]] static const void * match(void * /*unused*/, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
			{
				if (id != interface_traits<native_object_api>::Id || minVersion > interface_traits<native_object_api>::Version)
				{
					return nullptr;
				}

				return &validating_native_object_api();
			}
		};

		template <class... Blocks>
		[[nodiscard]] const void * query_wrapped(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			const void * found = nullptr;
			((found = found != nullptr ? found : Blocks::match(object, id, minVersion)), ...);

			return found;
		}

		template <class... Blocks>
		[[nodiscard]] const backend_object * wrapping_object() AZO_NOEXCEPT
		{
			static constexpr backend_object object{ .queryInterface = &query_wrapped<Blocks...> };

			return &object;
		}

		[[nodiscard]] const backend_object * device_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block,
				wrapped_block<core_device_api, &validating_core_device_api>,
				wrapped_block<present_api, &validating_present_api>,
				wrapped_block<placed_memory_api, &validating_placed_memory_api>,
				wrapped_block<ray_tracing_api, &validating_ray_tracing_api>,
				wrapped_block<query_api, &validating_query_api>,
				wrapped_block<pipeline_cache_api, &validating_pipeline_cache_api>,
				wrapped_block<residency_api, &validating_residency_api>,
				wrapped_block<deferred_release_api, &validating_deferred_release_api>,
				wrapped_block<resource_introspection_api, &validating_resource_introspection_api>,
				wrapped_block<adoption_api, &validating_adoption_api>,
				wrapped_block<external_sharing_api, &validating_external_sharing_api>>();
		}

		[[nodiscard]] const backend_object * queue_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block, wrapped_block<queue_api, &validating_queue_api>, wrapped_block<sparse_api, &validating_sparse_api>>();
		}

		[[nodiscard]] const backend_object * command_pool_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block, wrapped_block<command_pool_api, &validating_command_pool_api>>();
		}

		template <bool ChecksThread>
		[[nodiscard]] const backend_object * command_list_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block,
				wrapped_block<render_command_api, &validating_render_command_api<ChecksThread>>,
				wrapped_block<aliasing_command_api, &validating_aliasing_command_api<ChecksThread>>,
				wrapped_block<ray_tracing_command_api, &validating_ray_tracing_command_api<ChecksThread>>,
				wrapped_block<query_command_api, &validating_query_command_api<ChecksThread>>,
				wrapped_block<pass_timestamp_api, &validating_pass_timestamp_api<ChecksThread>>,
				wrapped_block<profile_zone_api, &validating_profile_zone_api>,
				wrapped_block<indirect_api, &validating_indirect_api<ChecksThread>>,
				wrapped_block<indirect_count_api, &validating_indirect_count_api<ChecksThread>>,
				wrapped_block<native_escape_api, &validating_native_escape_api<ChecksThread>>>();
		}

		[[nodiscard]] const backend_object * descriptor_arena_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block, wrapped_block<descriptor_arena_api, &validating_descriptor_arena_api>>();
		}

		[[nodiscard]] const backend_object * swapchain_object() AZO_NOEXCEPT
		{
			return wrapping_object<native_object_block, wrapped_block<swapchain_api, &validating_swapchain_api>>();
		}

		template <class Wrapper>
		[[nodiscard]] Wrapper * adopt(wrapped_device * device, std::unique_ptr<Wrapper> child) AZO_NOEXCEPT
		{
			Wrapper * raw	  = child.get();
			raw->self		  = raw;
			raw->releaseChild = [](void * self) AZO_NOEXCEPT
			{
				delete static_cast<Wrapper *>(self);
			};

			wrapped_object * head = device->children.load(std::memory_order_relaxed);
			do
			{
				raw->nextChild = head;
			} while (!device->children.compare_exchange_weak(head, raw, std::memory_order_release, std::memory_order_relaxed));

			AZO_DISCARD(child.release());

			return raw;
		}

		void * validated_get_queue(void * impl, const queue_type type, const std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self		  = static_cast<wrapped_device *>(impl);
			void * innerQueue = self->blocks.core->getQueue(self->inner, type, index, error);
			// The facade checks only this wrapper's blocks. The inner ones are checked here.
			if (!detail_rhi::checked_queue(innerQueue, error))
			{
				return nullptr;
			}

			std::unique_ptr<wrapped_queue> wrapper{ new (std::nothrow) wrapped_queue() };
			if (wrapper == nullptr)
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused the storage a validated queue needs");
			}

			wrapper->object		   = queue_object();
			wrapper->inner		   = innerQueue;
			wrapper->device		   = self;
			wrapper->validator	   = self->validator;
			wrapper->blocks.core   = detail_rhi::query_block<queue_api>(innerQueue);
			wrapper->blocks.sparse = detail_rhi::query_block<sparse_api>(innerQueue);
			wrapper->type		   = type;

			return adopt(self, std::move(wrapper));
		}

		void * validated_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self		 = static_cast<wrapped_device *>(impl);
			void * innerPool = self->blocks.core->createCommandPool(self->inner, desc, error);
			if (!detail_rhi::checked_child<command_pool_api>(innerPool, error))
			{
				return nullptr;
			}

			std::unique_ptr<wrapped_command_pool> wrapper{ new (std::nothrow) wrapped_command_pool() };
			if (wrapper == nullptr)
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused the storage a validated command pool needs");
			}

			wrapper->object	   = command_pool_object();
			wrapper->inner	   = innerPool;
			wrapper->device	   = self;
			wrapper->validator = self->validator;
			wrapper->blocks	   = detail_rhi::query_block<command_pool_api>(innerPool);
			wrapper->queueType = desc.queueType;

			return adopt(self, std::move(wrapper));
		}

		void * validated_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self		  = static_cast<wrapped_device *>(impl);
			void * innerArena = self->blocks.core->createDescriptorArena(self->inner, desc, error);
			if (!detail_rhi::checked_child<descriptor_arena_api>(innerArena, error))
			{
				return nullptr;
			}

			std::unique_ptr<wrapped_descriptor_arena> wrapper{ new (std::nothrow) wrapped_descriptor_arena() };
			if (wrapper == nullptr)
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused the storage a validated descriptor arena needs");
			}

			wrapper->object	   = descriptor_arena_object();
			wrapper->inner	   = innerArena;
			wrapper->device	   = self;
			wrapper->validator = self->validator;
			wrapper->blocks	   = detail_rhi::query_block<descriptor_arena_api>(innerArena);
			wrapper->id		   = self->nextArenaId.fetch_add(1, std::memory_order_relaxed);

			return adopt(self, std::move(wrapper));
		}

		void * validated_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self			  = static_cast<wrapped_device *>(impl);
			void * innerSwapchain = self->blocks.present->createSwapchain(self->inner, desc, error);
			if (!detail_rhi::checked_child<swapchain_api>(innerSwapchain, error))
			{
				return nullptr;
			}

			std::unique_ptr<wrapped_swapchain> wrapper{ new (std::nothrow) wrapped_swapchain() };
			if (wrapper == nullptr)
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused the storage a validated swapchain needs");
			}

			wrapper->object	   = swapchain_object();
			wrapper->inner	   = innerSwapchain;
			wrapper->device	   = self;
			wrapper->validator = self->validator;
			wrapper->blocks	   = detail_rhi::query_block<swapchain_api>(innerSwapchain);

			return adopt(self, std::move(wrapper));
		}

		bool validated_command_pool_reset(void * impl, const retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_pool *>(impl);
			if (!all_usable(*self->validator, safeAfter.timeline))
			{
				return self->validator->fail(error, "command pool reset names a timeline this device did not create or has destroyed");
			}

			if (!self->blocks->reset(self->inner, safeAfter, error))
			{
				return false;
			}

			for (const auto & [inner, list] : self->lists)
			{
				list->recording = false;
				list->rendering = false;
				list->recordedStates.clear();
				list->requiredStates.clear();
				list->pendingOwnership.clear();
				list->pendingArrivals.clear();
			}

			return true;
		}

		void * validated_allocate_command_list(void * impl, const c_string debugName, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self		 = static_cast<wrapped_command_pool *>(impl);
			void * innerList = self->blocks->allocate(self->inner, debugName, error);
			if (innerList == nullptr)
			{
				return nullptr;
			}

			if (const auto recycled = self->lists.find(innerList); recycled != self->lists.end())
			{
				return recycled->second;
			}

			if (!detail_rhi::checked_command_list(innerList, error))
			{
				return nullptr;
			}

			std::unique_ptr<wrapped_command_list> wrapper{ new (std::nothrow) wrapped_command_list() };
			if (wrapper == nullptr)
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused the storage a validated command list needs");
			}

			wrapper->object			  = self->validator->checks_state() ? command_list_object<true>() : command_list_object<false>();
			wrapper->inner			  = innerList;
			wrapper->device			  = self->device;
			wrapper->validator		  = self->validator;
			wrapper->queueType		  = self->queueType;
			wrapper->blocks.queueType = self->queueType;

			wrapper->blocks.render		  = detail_rhi::query_block<render_command_api>(innerList);
			wrapper->blocks.aliasing	  = detail_rhi::query_block<aliasing_command_api>(innerList);
			wrapper->blocks.rayTracing	  = detail_rhi::query_block<ray_tracing_command_api>(innerList);
			wrapper->blocks.query		  = detail_rhi::query_block<query_command_api>(innerList);
			wrapper->blocks.passTimestamps = detail_rhi::query_block<pass_timestamp_api>(innerList);
			wrapper->blocks.profileZones = detail_rhi::query_block<profile_zone_api>(innerList);
			wrapper->blocks.indirect	  = detail_rhi::query_block<indirect_api>(innerList);
			wrapper->blocks.indirectCount = detail_rhi::query_block<indirect_count_api>(innerList);
			wrapper->blocks.nativeEscape  = detail_rhi::query_block<native_escape_api>(innerList);

			void * adopted = adopt(self->device, std::move(wrapper));

			if (!detail_rhi::try_insert_or_assign(self->lists, innerList, static_cast<wrapped_command_list *>(adopted)))
			{
				return self->validator->fail_value<void *>(error, "the host allocator refused to record a validated command list");
			}

			return adopted;
		}

		void validated_destroy_device(void * impl) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			self->blocks.core->destroyDevice(self->inner);

			for (wrapped_object * child = self->children.exchange(nullptr, std::memory_order_acquire); child != nullptr;)
			{
				wrapped_object * next = child->nextChild;
				child->releaseChild(child->self);
				child = next;
			}

			delete self;
		}

		[[nodiscard]] void * unwrap(void * impl) AZO_NOEXCEPT
		{
			return impl != nullptr ? static_cast<wrapped_object *>(impl)->inner : nullptr;
		}

		bool validated_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_queue *>(impl);

			if (!argument_is_usable(*self->validator, desc))
			{
				return self->validator->fail(error, "a submit waits on or signals a timeline this device has already taken back");
			}

			azo::vector<command_list> unwrapped;
			azo::vector<const command_list *> pointers;
			if (!detail_rhi::try_reserve(unwrapped, desc.commandLists.size()) || !detail_rhi::try_reserve(pointers, desc.commandLists.size()))
			{
				return self->validator->fail(error, "the host allocator refused the storage a validated submit needs");
			}

			for (const command_list * list : desc.commandLists)
			{
				if (list == nullptr)
				{
					return self->validator->fail(error, "submit was given a null command list");
				}

				auto * wrapper = static_cast<wrapped_command_list *>(detail_rhi::facade_builder::impl_of(*list));

				if (self->validator->checks_state() && wrapper->queueType != self->type)
				{
					return self->validator->fail(error, "submit of a command list recorded for a different queue type than the queue it was given to");
				}

				if (self->validator->checks_state() && wrapper->recording)
				{
					return self->validator->fail(error, "submit of a command list that is still recording, so end was never called on it");
				}

				unwrapped.push_back(detail_rhi::facade_builder::make_command_list(wrapper->inner, &wrapper->blocks));
			}

			for (const command_list & list : unwrapped)
			{
				pointers.push_back(&list);
			}

			if (self->validator->checks_state() && (!submitted_ownership_is_legal(*self->validator, desc.commandLists, error) ||
													   !submitted_states_are_legal(*self->validator, desc.commandLists, error)))
			{
				return false;
			}

			submit_desc inner  = desc;
			inner.commandLists = pointers;
			if (!self->blocks.core->submit(self->inner, inner, error))
			{
				return false;
			}

			for (const command_list * list : desc.commandLists)
			{
				apply_pending_ownership(*self->validator, *static_cast<const wrapped_command_list *>(detail_rhi::facade_builder::impl_of(*list)));
			}

			return true;
		}

		bool validated_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_queue *>(impl);

			if (!argument_is_usable(*self->validator, desc))
			{
				return self->validator->fail(error, "a sparse bind names a resource this device has already taken back");
			}

			if (self->validator->checks_state())
			{
				for (const sparse_buffer_bind & bind : desc.buffers)
				{
					if (!bind.buffer.is_valid())
					{
						return self->validator->fail(error, "a sparse buffer bind names no buffer");
					}

					if (bind.page.heap.is_valid() && bind.page.size == 0)
					{
						return self->validator->fail(error, "a sparse buffer bind supplies a heap and then binds none of it");
					}
				}

				for (const sparse_texture_bind & bind : desc.textures)
				{
					if (!bind.texture.is_valid())
					{
						return self->validator->fail(error, "a sparse texture bind names no texture");
					}

					if (bind.page.heap.is_valid() && bind.page.size == 0)
					{
						return self->validator->fail(error, "a sparse texture bind supplies a heap and then binds none of it");
					}
				}
			}

			return self->blocks.sparse->bindSparse(self->inner, desc, error);
		}

		bool validated_arena_reset(void * impl, const retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_descriptor_arena *>(impl);

			if (!all_usable(*self->validator, safeAfter))
			{
				return self->validator->fail(error, "an arena reset defers to a timeline this device has already taken back");
			}

			AZO_DISCARD(self->validator->handles().retire_from(resource_type::eDescriptorSet, self->id));

			return self->blocks->reset(self->inner, safeAfter, error);
		}

		[[nodiscard]] std::uint64_t declared_usage(
			device_validator & validator, const resource_type type, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			const resource_record * record = validator.handles().lookup(registered_handle{
				.type		= type,
				.index		= index,
				.generation = generation,
			});

			return record != nullptr ? record->detail.load(std::memory_order_relaxed) : 0;
		}

		template <class Usage>
		[[nodiscard]] bool declared_for(const std::uint64_t usage, const Usage bit) AZO_NOEXCEPT
		{
			return (usage & UsageDeclared) == 0 || (usage & static_cast<std::uint64_t>(bit)) != 0;
		}

		[[nodiscard]] bool declared_for(device_validator & validator, const buffer_handle buffer, const buffer_usage bit) AZO_NOEXCEPT
		{
			return declared_for(declared_usage(validator, resource_type::eBuffer, buffer.index, buffer.generation), bit);
		}

		[[nodiscard]] bool declared_for(device_validator & validator, const texture_handle texture, const texture_usage bit) AZO_NOEXCEPT
		{
			return declared_for(declared_usage(validator, resource_type::eTexture, texture.index, texture.generation), bit);
		}

		const char * copy_buffer_usage(device_validator & validator, const buffer_handle dst, const std::uint64_t /*unused*/, const buffer_handle src,
			const std::uint64_t /*unused*/, const std::uint64_t /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, buffer_usage::eCopySrc))
			{
				return "copyBuffer reads a buffer without buffer_usage::eCopySrc, which Vulkan copies from";
			}

			if (!declared_for(validator, dst, buffer_usage::eCopyDst))
			{
				return "copyBuffer writes a buffer without buffer_usage::eCopyDst, which Vulkan copies into";
			}

			return nullptr;
		}

		const char * copy_buffer_to_texture_usage(device_validator & validator, const texture_handle dst, const buffer_handle src,
			const std::span<const buffer_texture_copy> /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, buffer_usage::eCopySrc))
			{
				return "copyBufferToTexture reads a buffer without buffer_usage::eCopySrc, which Vulkan copies from";
			}

			if (!declared_for(validator, dst, texture_usage::eCopyDst))
			{
				return "copyBufferToTexture writes a texture without texture_usage::eCopyDst, which Vulkan copies into";
			}

			return nullptr;
		}

		const char * copy_texture_to_buffer_usage(device_validator & validator, const buffer_handle dst, const texture_handle src,
			const std::span<const buffer_texture_copy> /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, texture_usage::eCopySrc))
			{
				return "copyTextureToBuffer reads a texture without texture_usage::eCopySrc, which Vulkan copies from";
			}

			if (!declared_for(validator, dst, buffer_usage::eCopyDst))
			{
				return "copyTextureToBuffer writes a buffer without buffer_usage::eCopyDst, which Vulkan copies into";
			}

			return nullptr;
		}

		const char * copy_texture_usage(device_validator & validator, const texture_handle dst, const texture_handle src,
			const std::span<const texture_copy> /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, texture_usage::eCopySrc))
			{
				return "copyTexture reads a texture without texture_usage::eCopySrc, which Vulkan copies from";
			}

			if (!declared_for(validator, dst, texture_usage::eCopyDst))
			{
				return "copyTexture writes a texture without texture_usage::eCopyDst, which Vulkan copies into";
			}

			return nullptr;
		}

		const char * resolve_texture_usage(device_validator & validator, const texture_handle dst, const texture_handle src,
			const std::span<const texture_resolve> /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, texture_usage::eCopySrc))
			{
				return "resolveTexture reads a texture without texture_usage::eCopySrc, which Vulkan resolves from";
			}

			if (!declared_for(validator, dst, texture_usage::eCopyDst))
			{
				return "resolveTexture writes a texture without texture_usage::eCopyDst, which Vulkan resolves into";
			}

			return nullptr;
		}

		const char * blit_usage(device_validator & validator, const texture_handle dst, const texture_handle src,
			const std::span<const texture_blit> /*unused*/, const filter /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, src, texture_usage::eCopySrc))
			{
				return "blit reads a texture without texture_usage::eCopySrc, which Vulkan blits from";
			}

			if (!declared_for(validator, dst, texture_usage::eCopyDst))
			{
				return "blit writes a texture without texture_usage::eCopyDst, which Vulkan blits into";
			}

			return nullptr;
		}

		const char * resolve_query_data_usage(device_validator & validator, const query_pool_handle /*unused*/, const std::uint32_t /*unused*/,
			const std::uint32_t /*unused*/, const buffer_handle dst, const std::uint64_t /*unused*/, rhi::error * /*unused*/) AZO_NOEXCEPT
		{
			if (!declared_for(validator, dst, buffer_usage::eCopyDst))
			{
				return "resolveQueryData writes a buffer without buffer_usage::eCopyDst, which Vulkan copies query results into";
			}

			return nullptr;
		}

		bool validated_clear_buffer(void * impl, const buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size, const std::uint32_t value,
			rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, buffer))
			{
				return self->validator->fail(error, "clearBuffer names a buffer this device has already taken back");
			}

			if (self->validator->checks_state() && self->rendering)
			{
				return self->validator->fail(error, "clearBuffer cannot be recorded inside a rendering scope, so record it between passes");
			}

			if (!declared_for(declared_usage(*self->validator, resource_type::eBuffer, buffer.index, buffer.generation), buffer_usage::eStorage))
			{
				return self->validator->fail(error, "clearBuffer needs buffer_usage::eStorage, which is what Direct3D 12 clears through");
			}

			if (self->validator->checks_state() && !declared_for(*self->validator, buffer, buffer_usage::eCopyDst))
			{
				return self->validator->fail(error, "clearBuffer needs buffer_usage::eCopyDst, which is what Vulkan fills through");
			}

			if (!self->blocks.render->clearBuffer(self->inner, buffer, offset, size, value, error))
			{
				return false;
			}

			if (self->validator->checks_state() && clear_buffer_names_no_work(self, buffer, offset, size))
			{
				self->validator->warn_of_empty_work();
			}

			return true;
		}

		bool validated_clear_texture(void * impl, const texture_handle texture, const clear_color & color,
			const std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, texture))
			{
				return self->validator->fail(error, "clearTexture names a texture this device has already taken back");
			}

			if (self->validator->checks_state() && self->rendering)
			{
				return self->validator->fail(error, "clearTexture cannot be recorded inside a rendering scope, so record it between passes");
			}

			if (!declared_for(declared_usage(*self->validator, resource_type::eTexture, texture.index, texture.generation), texture_usage::eColorAttachment))
			{
				return self->validator->fail(error, "clearTexture needs texture_usage::eColorAttachment, which is what Direct3D 12 and Metal clear through");
			}

			if (self->validator->checks_state() && !declared_for(*self->validator, texture, texture_usage::eCopyDst))
			{
				return self->validator->fail(error, "clearTexture needs texture_usage::eCopyDst, which is what Vulkan clears through");
			}

			if (!self->blocks.render->clearTexture(self->inner, texture, color, ranges, error))
			{
				return false;
			}

			if (self->validator->checks_state() && clear_texture_names_no_work(self, texture, ranges))
			{
				self->validator->warn_of_empty_work();
			}

			return true;
		}

		bool validated_write_timestamp(
			void * impl, const query_pool_handle pool, const std::uint32_t query, const flags<stage> stage, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, pool))
			{
				return self->validator->fail(error, "writeTimestamp names a query pool this device has already taken back");
			}

			if (!is_one_timestamp_stage(stage))
			{
				return self->validator->fail(error, "writeTimestamp takes a single stage and this mask names more than one");
			}

			if (!queue_can_name_stage(self->queueType, stage))
			{
				return self->validator->fail(error, "writeTimestamp names a stage the queue this list was allocated for cannot reach");
			}

			return self->blocks.query->writeTimestamp(self->inner, pool, query, stage, error);
		}

		bool validated_build_acceleration_structures(void * impl, const std::span<const acceleration_structure_build_desc> builds, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, builds))
			{
				return self->validator->fail(error, "an acceleration structure build names a resource this device has already taken back");
			}

			if (self->validator->checks_state())
			{
				for (const acceleration_structure_build_desc & build : builds)
				{
					if (!build.dst.is_valid())
					{
						return self->validator->fail(error, "an acceleration structure build has no destination");
					}

					if (!build.scratchBuffer.is_valid())
					{
						return self->validator->fail(error, "an acceleration structure build has no scratch buffer");
					}

					if (build.mode == acceleration_structure_build_mode::eUpdate && !build.src.is_valid())
					{
						return self->validator->fail(error, "an acceleration structure update has no source to refit from");
					}

					if (build.geometries.empty() && build.instanceCount == 0)
					{
						return self->validator->fail(error, "an acceleration structure build has neither geometry nor instances");
					}
				}
			}

			return self->blocks.rayTracing->buildAccelerationStructures(self->inner, builds, error);
		}

		present_result validated_present(
			void * impl, const std::uint32_t imageIndex, const binary_semaphore_handle renderFinished, void * queueImpl, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_swapchain *>(impl);

			if (!all_usable(*self->validator, renderFinished))
			{
				return self->validator->fail_value<present_result>(error, "present waits on a semaphore this device has already taken back");
			}

			return self->blocks->present(self->inner, imageIndex, renderFinished, unwrap(queueImpl), error);
		}

		bool validated_destroy(void * impl, const resource_type type, const raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_device *>(impl);

			const registered_handle registered
			{
				.type		= type,
				.index		= handle.index,
				.generation = handle.generation,
			};

			if (!all_usable(*self->validator, desc.safeAfter))
			{
				return self->validator->fail(error, "a destroy defers to a timeline this device has already taken back");
			}

			if (!self->validator->handles().retire(registered))
			{
				return self->validator->fail(
					error, "destroy of a handle this device never handed out, has already taken back, or that belongs to another device");
			}

			if (!self->blocks.core->destroy(self->inner, type, handle, desc, error))
			{
				AZO_DISCARD(self->validator->handles().restore(registered));
				return false;
			}

			return true;
		}

		[[nodiscard]] std::uint32_t pack_state(const resource_state & state) AZO_NOEXCEPT
		{
			return state.use.bits();
		}

		constexpr std::uint32_t UnknownState = std::numeric_limits<std::uint32_t>::max();

		[[nodiscard]] bool states_agree(const std::uint32_t tracked, const std::uint32_t wanted) AZO_NOEXCEPT
		{
			return tracked == wanted || tracked == UnknownState;
		}

		[[nodiscard]] registered_handle tracked_resource(const resource_type type, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			return registered_handle{
				.type		= type,
				.index		= index,
				.generation = generation,
			};
		}

		[[nodiscard]] std::uint32_t span_end(const std::uint32_t begin, const std::uint32_t count) AZO_NOEXCEPT
		{
			constexpr std::uint32_t unbounded = std::numeric_limits<std::uint32_t>::max();

			return count > unbounded - begin ? unbounded : begin + count;
		}

		[[nodiscard]] declared_extents extents_of(
			wrapped_command_list * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			const resource_record * record = self->validator->handles().lookup(registered_handle{
				.type		= type,
				.index		= index,
				.generation = generation,
			});

			return record != nullptr ? extents_from(type, record->detail.load(std::memory_order_relaxed)) : declared_extents{};
		}

		[[nodiscard]] std::uint64_t declared_size_of(wrapped_command_list * self, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			const resource_record * record = self->validator->handles().lookup(registered_handle{
				.type		= resource_type::eBuffer,
				.index		= index,
				.generation = generation,
			});

			return record != nullptr ? declared_size_from(record->detail.load(std::memory_order_relaxed)) : 0;
		}

		[[nodiscard]] std::uint32_t bound_or(const std::uint32_t declared, const std::uint32_t fallback) AZO_NOEXCEPT
		{
			return declared != 0 ? declared : fallback;
		}

		[[nodiscard]] tracked_subrange whole_resource_span(const declared_extents & extents = {}) AZO_NOEXCEPT
		{
			constexpr std::uint32_t unbounded = std::numeric_limits<std::uint32_t>::max();

			return tracked_subrange{
				.aspects	= bound_or(extents.aspects, unbounded),
				.mipBegin	= 0,
				.mipEnd		= bound_or(extents.mips, unbounded),
				.layerBegin = 0,
				.layerEnd	= bound_or(extents.layers, unbounded),
				.byteEnd	= extents.bytes != 0 ? extents.bytes : std::numeric_limits<std::uint64_t>::max(),
			};
		}

		[[nodiscard]] tracked_subrange texture_span(const texture_subresource_range & range, const declared_extents & extents) AZO_NOEXCEPT
		{
			constexpr std::uint32_t unbounded = std::numeric_limits<std::uint32_t>::max();

			return tracked_subrange{
				.aspects	= static_cast<std::uint32_t>(range.aspects.bits()) & bound_or(extents.aspects, unbounded),
				.mipBegin	= range.baseMip,
				.mipEnd		= std::min(span_end(range.baseMip, range.mipCount), bound_or(extents.mips, unbounded)),
				.layerBegin = range.baseLayer,
				.layerEnd	= std::min(span_end(range.baseLayer, range.layerCount), bound_or(extents.layers, unbounded)),
			};
		}

		[[nodiscard]] detail_rhi::work_verdict texture_barrier_verdict(wrapped_command_list * self, const texture_barrier & barrier) AZO_NOEXCEPT
		{
			const declared_extents extents = extents_of(self, resource_type::eTexture, barrier.texture.index, barrier.texture.generation);
			if (extents.mips == 0 || extents.layers == 0)
			{
				return detail_rhi::is_empty(barrier.range) ? detail_rhi::work_verdict::eNothingToDo : detail_rhi::work_verdict::eFits;
			}

			return detail_rhi::judge_subresource_range(barrier.range, extents.mips, extents.layers);
		}

		[[nodiscard]] detail_rhi::work_verdict buffer_range_verdict(
			wrapped_command_list * self, const buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size) AZO_NOEXCEPT
		{
			const std::uint64_t declared = declared_size_of(self, buffer.index, buffer.generation);
			if (declared == 0)
			{
				return size == 0 ? detail_rhi::work_verdict::eNothingToDo : detail_rhi::work_verdict::eFits;
			}

			return detail_rhi::judge_buffer_range(offset, size, declared);
		}

		bool clear_buffer_names_no_work(
			wrapped_command_list * self, const buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size) AZO_NOEXCEPT
		{
			const std::uint64_t declared = declared_size_of(self, buffer.index, buffer.generation);

			return declared == 0 ? size == 0 : detail_rhi::resolve_buffer_fill(offset, size, declared).verdict == detail_rhi::work_verdict::eNothingToDo;
		}

		bool clear_texture_names_no_work(
			wrapped_command_list * self, const texture_handle texture, const std::span<const texture_subresource_range> ranges) AZO_NOEXCEPT
		{
			const declared_extents extents = extents_of(self, resource_type::eTexture, texture.index, texture.generation);
			if (extents.mips == 0 || extents.layers == 0)
			{
				return detail_rhi::is_empty(ranges);
			}

			return detail_rhi::judge_subresource_ranges(ranges, extents.mips, extents.layers) == detail_rhi::work_verdict::eNothingToDo;
		}

		validation_message_counts validated_validation_message_counts(void * impl) AZO_NOEXCEPT
		{
			auto * self						 = static_cast<wrapped_device *>(impl);
			validation_message_counts counts = self->blocks.core->getValidationMessageCounts(self->inner);
			counts.warnings					+= self->validator->warnings();

			return counts;
		}

		[[nodiscard]] std::uint64_t byte_span_end(const std::uint64_t begin, const std::uint64_t count) AZO_NOEXCEPT
		{
			constexpr std::uint64_t unbounded = std::numeric_limits<std::uint64_t>::max();

			return count > unbounded - begin ? unbounded : begin + count;
		}

		[[nodiscard]] tracked_subrange buffer_span(const buffer_barrier & barrier, const std::uint64_t declared) AZO_NOEXCEPT
		{
			constexpr std::uint64_t unbounded = std::numeric_limits<std::uint64_t>::max();

			tracked_subrange span = whole_resource_span();
			span.byteBegin		  = barrier.offset;
			span.byteEnd		  = std::min(byte_span_end(barrier.offset, barrier.size), declared != 0 ? declared : unbounded);

			return span;
		}

		[[nodiscard]] bool covers_whole_resource(const tracked_subrange & span, const declared_extents & extents) AZO_NOEXCEPT
		{
			constexpr std::uint32_t unbounded = std::numeric_limits<std::uint32_t>::max();
			const std::uint64_t declaredBytes = extents.bytes != 0 ? extents.bytes : std::numeric_limits<std::uint64_t>::max();

			return (extents.aspects == 0 || (span.aspects & extents.aspects) == extents.aspects) && span.mipBegin == 0 &&
				   span.mipEnd >= bound_or(extents.mips, unbounded) && span.layerBegin == 0 && span.layerEnd >= bound_or(extents.layers, unbounded) &&
				   span.byteBegin == 0 && span.byteEnd >= declaredBytes;
		}

		[[nodiscard]] bool overlaps(const tracked_subrange & lhs, const tracked_subrange & rhs) AZO_NOEXCEPT
		{
			return lhs.resource == rhs.resource && (lhs.aspects & rhs.aspects) != 0u && lhs.mipBegin < rhs.mipEnd && rhs.mipBegin < lhs.mipEnd &&
				   lhs.layerBegin < rhs.layerEnd && rhs.layerBegin < lhs.layerEnd && lhs.byteBegin < rhs.byteEnd && rhs.byteBegin < lhs.byteEnd;
		}

		[[nodiscard]] bool subtract_into(azo::vector<tracked_subrange> & into, const tracked_subrange & from, const tracked_subrange & cut) AZO_NOEXCEPT
		{
			if (const std::uint32_t untouched = from.aspects & ~cut.aspects; untouched != 0u)
			{
				tracked_subrange piece = from;
				piece.aspects		   = untouched;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			tracked_subrange shared = from;
			shared.aspects			= from.aspects & cut.aspects;

			if (shared.mipBegin < cut.mipBegin)
			{
				tracked_subrange piece = shared;
				piece.mipEnd		   = cut.mipBegin;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			if (shared.mipEnd > cut.mipEnd)
			{
				tracked_subrange piece = shared;
				piece.mipBegin		   = cut.mipEnd;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			tracked_subrange band = shared;
			band.mipBegin		  = std::max(shared.mipBegin, cut.mipBegin);
			band.mipEnd			  = std::min(shared.mipEnd, cut.mipEnd);

			if (band.layerBegin < cut.layerBegin)
			{
				tracked_subrange piece = band;
				piece.layerEnd		   = cut.layerBegin;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			if (band.layerEnd > cut.layerEnd)
			{
				tracked_subrange piece = band;
				piece.layerBegin	   = cut.layerEnd;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			tracked_subrange strip = band;
			strip.layerBegin	   = std::max(band.layerBegin, cut.layerBegin);
			strip.layerEnd		   = std::min(band.layerEnd, cut.layerEnd);

			if (strip.byteBegin < cut.byteBegin)
			{
				tracked_subrange piece = strip;
				piece.byteEnd		   = cut.byteBegin;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			if (strip.byteEnd > cut.byteEnd)
			{
				tracked_subrange piece = strip;
				piece.byteBegin		   = cut.byteEnd;
				if (!detail_rhi::try_push_back(into, piece))
				{
					return false;
				}
			}

			return true;
		}

		[[nodiscard]] bool state_is_usable_as_after(
			wrapped_command_list * self, const resource_state & after, const queue_ownership & ownership, rhi::error * error) AZO_NOEXCEPT
		{
			if (after.use.contains(resource_use::eDiscard))
			{
				return self->validator->fail(
					error, "a barrier names eDiscard as its after-state, which describes contents arriving at a barrier and not leaving one");
			}

			const bool releasing = ownership.op == ownership_op::eRelease || ownership.op == ownership_op::eReleaseToExternal;

			if (after.use.bits() == 0u && !releasing)
			{
				return self->validator->fail(error, "a barrier names no after-state, so it does not say what the resource is being moved into");
			}

			return true;
		}

		void forget(wrapped_command_list * self, const registered_handle resource) AZO_NOEXCEPT
		{
			AZO_DISCARD(azo::erase_if(self->recordedStates,
				[resource](const tracked_subrange & entry)
				{
					return entry.resource == resource;
				}));
		}

		[[nodiscard]] bool mip_chain_is_ready_to_generate(wrapped_command_list * self, const texture_handle texture, rhi::error * error) AZO_NOEXCEPT
		{
			const registered_handle resource = tracked_resource(resource_type::eTexture, texture.index, texture.generation);
			const std::uint32_t source		 = pack_state(resource_state{ .use = resource_use::eCopySrc });
			const std::uint32_t target		 = pack_state(resource_state{ .use = resource_use::eCopyDst });

			for (const tracked_subrange & tracked : self->recordedStates)
			{
				if (tracked.resource != resource)
				{
					continue;
				}

				if (tracked.mipBegin == 0 && tracked.state != source)
				{
					return self->validator->fail(error, "generateMips reads level zero as a copy source and this recording left it in another use");
				}

				if (tracked.mipEnd > 1 && tracked.state != target)
				{
					return self->validator->fail(error, "generateMips writes every level below zero whole and this recording left one of them in another use");
				}
			}

			return true;
		}

		bool validated_generate_mips(void * impl, const texture_handle texture, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, texture))
			{
				return self->validator->fail(error, "generateMips names a texture this device has already taken back");
			}

			if (self->validator->checks_state())
			{
				if (self->rendering)
				{
					return self->validator->fail(error, "a transfer or dispatch recorded inside a rendering scope, which has to be recorded between passes");
				}

				// A chain of one level blits nothing on any backend.
				if (extents_of(self, resource_type::eTexture, texture.index, texture.generation).mips != 1)
				{
					if (!declared_for(*self->validator, texture, texture_usage::eCopySrc))
					{
						return self->validator->fail(error, "generateMips needs texture_usage::eCopySrc, which Vulkan blits each level from");
					}

					if (!declared_for(*self->validator, texture, texture_usage::eCopyDst))
					{
						return self->validator->fail(error, "generateMips needs texture_usage::eCopyDst, which Vulkan blits each level into");
					}
				}

				if (!mip_chain_is_ready_to_generate(self, texture, error))
				{
					return false;
				}
			}

			if (!self->blocks.render->generateMips(self->inner, texture, error))
			{
				return false;
			}

			if (self->validator->checks_state() && extents_of(self, resource_type::eTexture, texture.index, texture.generation).mips == 1)
			{
				self->validator->warn_of_empty_work();
			}

			if (self->validator->checks_state())
			{
				const registered_handle resource = tracked_resource(resource_type::eTexture, texture.index, texture.generation);
				const std::uint32_t exits		 = pack_state(resource_state{
					.use	= resource_use::eCopySrc,
					.stages = stage::eCopy,
				});

				bool tracked = false;
				for (tracked_subrange & span : self->recordedStates)
				{
					if (span.resource == resource)
					{
						span.state = exits;
						tracked	   = true;
					}
				}

				if (!tracked)
				{
					tracked_subrange written = whole_resource_span(extents_of(self, resource_type::eTexture, texture.index, texture.generation));
					written.resource		 = resource;
					written.state			 = exits;
					AZO_DISCARD(detail_rhi::try_push_back(self->recordedStates, written));
				}
			}

			return true;
		}

		[[nodiscard]] bool retrack(azo::vector<tracked_subrange> & states, const tracked_subrange & box, const std::uint32_t state) AZO_NOEXCEPT
		{
			const std::size_t existing = states.size();
			for (std::size_t i = 0; i < existing; ++i)
			{
				const tracked_subrange covered = azo::rhi::detail_rhi::at(states, i);
				if (!overlaps(covered, box))
				{
					continue;
				}

				azo::rhi::detail_rhi::at(states, i).aspects = 0u;
				if (!subtract_into(states, covered, box))
				{
					return false;
				}
			}

			tracked_subrange written = box;
			written.state			 = state;
			if (!detail_rhi::try_push_back(states, written))
			{
				return false;
			}

			AZO_DISCARD(azo::erase_if(states,
				[](const tracked_subrange & entry)
				{
					return entry.aspects == 0u;
				}));

			return true;
		}

		[[nodiscard]] bool retrack(wrapped_command_list * self, const tracked_subrange & box, const std::uint32_t state) AZO_NOEXCEPT
		{
			return retrack(self->recordedStates, box, state);
		}

		[[nodiscard]] bool untracked_parts(
			const tracked_subrange & box, const azo::vector<tracked_subrange> & states, azo::vector<tracked_subrange> & uncovered) AZO_NOEXCEPT
		{
			if (!detail_rhi::try_push_back(uncovered, box))
			{
				return false;
			}

			for (const tracked_subrange & tracked : states)
			{
				const std::size_t existing = uncovered.size();
				for (std::size_t i = 0; i < existing; ++i)
				{
					const tracked_subrange piece = azo::rhi::detail_rhi::at(uncovered, i);
					if (!overlaps(piece, tracked))
					{
						continue;
					}

					azo::rhi::detail_rhi::at(uncovered, i).aspects = 0;
					if (!subtract_into(uncovered, piece, tracked))
					{
						return false;
					}
				}

				AZO_DISCARD(azo::erase_if(uncovered,
					[](const tracked_subrange & piece)
					{
						return piece.aspects == 0;
					}));
			}

			return true;
		}

		[[nodiscard]] bool submitted_states_are_legal(device_validator & validator, std::span<const command_list * const> lists, rhi::error * error) AZO_NOEXCEPT
		{
			azo::vector<tracked_subrange> staged;
			for (const command_list * list : lists)
			{
				const auto * wrapper = static_cast<const wrapped_command_list *>(detail_rhi::facade_builder::impl_of(*list));
				for (const tracked_subrange & arrival : wrapper->requiredStates)
				{
					for (const tracked_subrange & earlier : staged)
					{
						if (overlaps(arrival, earlier) && !states_agree(earlier.state, arrival.state))
						{
							return validator.fail(error, "a submitted barrier claims a before-state an earlier command list did not leave");
						}
					}

					azo::vector<tracked_subrange> uncovered;
					if (!untracked_parts(arrival, staged, uncovered))
					{
						return validator.fail(error, "the host allocator refused the storage a validated submit needs to check resource states");
					}

					if (!uncovered.empty())
					{
						if (const resource_record * record = validator.handles().lookup(arrival.resource);
							record != nullptr &&
							(record->useKnown.load(std::memory_order_relaxed) && record->use.load(std::memory_order_relaxed) != arrival.state))

						{
							return validator.fail(error, "a submitted barrier claims a before-state the resource did not arrive in");
						}
					}
				}

				for (const tracked_subrange & finalState : wrapper->recordedStates)
				{
					if (!retrack(staged, finalState, finalState.state))
					{
						return validator.fail(error, "the host allocator refused the storage a validated submit needs to check resource states");
					}
				}
			}

			return true;
		}

		[[nodiscard]] pending_ownership * pending_ownership_of(
			wrapped_command_list * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation) AZO_NOEXCEPT
		{
			const registered_handle resource = tracked_resource(type, index, generation);
			for (pending_ownership & pending : self->pendingOwnership)
			{
				if (pending.resource == resource)
				{
					return &pending;
				}
			}

			return nullptr;
		}

		void set_pending_ownership(wrapped_command_list * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation,
			const queue_ownership & ownership, const std::uint8_t owner, const bool owned) AZO_NOEXCEPT
		{
			if (pending_ownership * pending = pending_ownership_of(self, type, index, generation))
			{
				pending->owner = owner;
				pending->owned = owned;
				return;
			}

			AZO_DISCARD(detail_rhi::try_push_back(self->pendingOwnership,
				pending_ownership{
					.resource		  = tracked_resource(type, index, generation),
					.firstOp		  = ownership.op,
					.firstCounterpart = ownership.counterpart,
					.recordedOn		  = self->queueType,
					.owner			  = owner,
					.owned			  = owned,
				}));
		}

		[[nodiscard]] bool ownership_step_is_legal(
			const pending_ownership & pending, const bool owned, const std::uint8_t held, rhi::error * error, device_validator & validator) AZO_NOEXCEPT
		{
			if (!owned)
			{
				return true;
			}

			const bool releasing = pending.firstOp == ownership_op::eRelease || pending.firstOp == ownership_op::eReleaseToExternal;
			if (releasing && held != std::to_underlying(pending.recordedOn))
			{
				return validator.fail(error, "a submitted barrier releases a resource from a queue that does not own it");
			}

			if (pending.firstOp == ownership_op::eAcquire && held != std::to_underlying(pending.firstCounterpart))
			{
				return validator.fail(error, "a submitted barrier acquires a resource from a queue that does not hold it");
			}

			return true;
		}

		[[nodiscard]] bool submitted_ownership_is_legal(device_validator & validator, std::span<const command_list * const> lists, rhi::error * error) AZO_NOEXCEPT
		{
			azo::vector<pending_ownership> staged;

			for (const command_list * list : lists)
			{
				const auto * wrapper = static_cast<const wrapped_command_list *>(detail_rhi::facade_builder::impl_of(*list));
				for (const pending_ownership & pending : wrapper->pendingOwnership)
				{
					const resource_record * record = validator.handles().lookup(pending.resource);
					if (record == nullptr)
					{
						continue;
					}

					bool owned					= record->owned.load(std::memory_order_relaxed);
					std::uint8_t held			= record->owner.load(std::memory_order_relaxed);
					pending_ownership * earlier = nullptr;
					for (pending_ownership & seen : staged)
					{
						if (seen.resource == pending.resource)
						{
							earlier = &seen;
							owned	= seen.owned;
							held	= seen.owner;
							break;
						}
					}

					if (!ownership_step_is_legal(pending, owned, held, error, validator))
					{
						return false;
					}

					if (earlier != nullptr)
					{
						earlier->owner = pending.owner;
						earlier->owned = pending.owned;
						continue;
					}

					if (!detail_rhi::try_push_back(staged, pending))
					{
						return validator.fail(error, "the host allocator refused the storage a validated submit needs to check queue ownership");
					}
				}
			}

			return true;
		}

		void apply_pending_ownership(device_validator & validator, const wrapped_command_list & list) AZO_NOEXCEPT
		{
			for (const pending_ownership & pending : list.pendingOwnership)
			{
				if (resource_record * record = validator.handles().lookup(pending.resource))
				{
					record->owner.store(pending.owner, std::memory_order_relaxed);
					record->owned.store(pending.owned, std::memory_order_relaxed);
				}
			}

			for (const pending_arrival & pending : list.pendingArrivals)
			{
				if (resource_record * record = validator.handles().lookup(pending.resource))
				{
					record->use.store(pending.use, std::memory_order_relaxed);
					record->useKnown.store(pending.known, std::memory_order_relaxed);
				}
			}
		}

		void set_pending_arrival(wrapped_command_list * self, const registered_handle resource, const std::uint32_t use, const bool known) AZO_NOEXCEPT
		{
			for (pending_arrival & pending : self->pendingArrivals)
			{
				if (pending.resource == resource)
				{
					pending.use	  = use;
					pending.known = known;
					return;
				}
			}

			AZO_DISCARD(detail_rhi::try_push_back(self->pendingArrivals,
				pending_arrival{
					.resource = resource,
					.use	  = use,
					.known	  = known,
				}));
		}

		[[nodiscard]] bool check_and_transfer_ownership(wrapped_command_list * self, const resource_type type, const std::uint32_t index,
			const std::uint32_t generation, const queue_ownership & ownership, rhi::error * error) AZO_NOEXCEPT
		{
			if (ownership.op == ownership_op::eNone)
			{
				return true;
			}

			const bool namesQueue = ownership.op == ownership_op::eRelease || ownership.op == ownership_op::eAcquire;
			if (namesQueue && ownership.counterpart == self->queueType)
			{
				return self->validator->fail(error, "a barrier transfers queue ownership between one queue and itself, which is not a transfer");
			}

			const resource_record * record = self->validator->handles().lookup(registered_handle{
				.type		= type,
				.index		= index,
				.generation = generation,
			});
			if (record == nullptr)
			{
				return true;
			}

			const pending_ownership * pending = pending_ownership_of(self, type, index, generation);
			const bool owned				  = pending != nullptr && pending->owned;

			if (owned)
			{
				const std::uint8_t held = pending->owner;
				const bool releasing	= ownership.op == ownership_op::eRelease || ownership.op == ownership_op::eReleaseToExternal;

				if (releasing && held != std::to_underlying(self->queueType))
				{
					return self->validator->fail(error, "a barrier releases a resource from a queue that does not own it");
				}

				if (ownership.op == ownership_op::eAcquire && held != std::to_underlying(ownership.counterpart))
				{
					return self->validator->fail(error, "a barrier acquires a resource from a queue that does not hold it");
				}
			}

			if (ownership.op == ownership_op::eReleaseToExternal)
			{
				set_pending_ownership(self, type, index, generation, ownership, 0, false);
				return true;
			}

			const queue_type holder = ownership.op == ownership_op::eRelease ? ownership.counterpart : self->queueType;
			set_pending_ownership(self, type, index, generation, ownership, std::to_underlying(holder), true);

			return true;
		}

		[[nodiscard]] bool check_and_advance(wrapped_command_list * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation,
			const tracked_subrange & span, const resource_state & before, const resource_state & after, const queue_ownership & ownership,
			rhi::error * error) AZO_NOEXCEPT
		{
			tracked_subrange box	   = span;
			box.resource			   = tracked_resource(type, index, generation);
			const std::uint32_t wanted = pack_state(before);
			const bool discard		   = before.use == resource_use::eDiscard;

			for (const tracked_subrange & tracked : self->recordedStates)
			{
				if (tracked.resource != box.resource)
				{
					continue;
				}

				if (!overlaps(tracked, box))
				{
					continue;
				}

				if (!discard && !states_agree(tracked.state, wanted))
				{
					return self->validator->fail(error, "a barrier claims a before-state the resource was not left in by the last one");
				}
			}

			if (!discard)
			{
				azo::vector<tracked_subrange> uncovered;
				if (!untracked_parts(box, self->recordedStates, uncovered))
				{
					return self->validator->fail(error, "the host allocator refused the storage needed to record resource arrival states");
				}

				for (tracked_subrange arrival : uncovered)
				{
					arrival.state = wanted;
					if (!detail_rhi::try_push_back(self->requiredStates, arrival))
					{
						return self->validator->fail(error, "the host allocator refused the storage needed to record resource arrival states");
					}
				}
			}

			if (!check_and_transfer_ownership(self, type, index, generation, ownership, error))
			{
				return false;
			}

			if (!retrack(self, box, pack_state(after)))
			{
				forget(self, box.resource);
			}

			if (covers_whole_resource(box, extents_of(self, type, index, generation)))
			{
				set_pending_arrival(self, box.resource, after.use.bits(), true);
			}
			else
			{
				set_pending_arrival(self, box.resource, 0, false);
			}

			return true;
		}

		struct tracking_snapshot final
		{
			azo::vector<tracked_subrange> recordedStates;
			azo::vector<tracked_subrange> requiredStates;
			azo::vector<pending_ownership> pendingOwnership;
			azo::vector<pending_arrival> pendingArrivals;
		};

		template <class Entry>
		[[nodiscard]] bool copy_into(azo::vector<Entry> & into, const azo::vector<Entry> & from) AZO_NOEXCEPT
		{
			if (!detail_rhi::try_reserve(into, from.size()))
			{
				return false;
			}

			into.assign(from.begin(), from.end());

			return true;
		}

		[[nodiscard]] bool take_snapshot(const wrapped_command_list * self, tracking_snapshot & into) AZO_NOEXCEPT
		{
			return copy_into(into.recordedStates, self->recordedStates) && copy_into(into.requiredStates, self->requiredStates) &&
				   copy_into(into.pendingOwnership, self->pendingOwnership) && copy_into(into.pendingArrivals, self->pendingArrivals);
		}

		void restore_snapshot(wrapped_command_list * self, tracking_snapshot & from) AZO_NOEXCEPT
		{
			std::swap(self->recordedStates, from.recordedStates);
			std::swap(self->requiredStates, from.requiredStates);
			std::swap(self->pendingOwnership, from.pendingOwnership);
			std::swap(self->pendingArrivals, from.pendingArrivals);
		}

		[[nodiscard]] bool advance_barrier_states(
			wrapped_command_list * self, const barrier_batch & batch, std::uint32_t & emptyBarriers, rhi::error * error) AZO_NOEXCEPT
		{
			for (const buffer_barrier & barrier : batch.buffers)
			{
				if (!state_is_usable_as_after(self, barrier.after, barrier.ownership, error))
				{
					return false;
				}

				const detail_rhi::work_verdict verdict = buffer_range_verdict(self, barrier.buffer, barrier.offset, barrier.size);
				if (verdict == detail_rhi::work_verdict::eRefused)
				{
					return self->validator->fail(error, "a buffer barrier names bytes past the end of the buffer");
				}

				if (verdict == detail_rhi::work_verdict::eNothingToDo)
				{
					++emptyBarriers;
					continue;
				}

				const std::uint64_t declared = declared_size_of(self, barrier.buffer.index, barrier.buffer.generation);

				if (!check_and_advance(self,
						resource_type::eBuffer,
						barrier.buffer.index,
						barrier.buffer.generation,
						buffer_span(barrier, declared),
						barrier.before,
						barrier.after,
						barrier.ownership,
						error))
				{
					return false;
				}
			}

			for (const texture_barrier & barrier : batch.textures)
			{
				if (!state_is_usable_as_after(self, barrier.after, barrier.ownership, error))
				{
					return false;
				}

				if (texture_barrier_verdict(self, barrier) == detail_rhi::work_verdict::eNothingToDo)
				{
					++emptyBarriers;
					continue;
				}

				if (!check_and_advance(self,
						resource_type::eTexture,
						barrier.texture.index,
						barrier.texture.generation,
						texture_span(barrier.range, extents_of(self, resource_type::eTexture, barrier.texture.index, barrier.texture.generation)),
						barrier.before,
						barrier.after,
						barrier.ownership,
						error))
				{
					return false;
				}
			}

			return true;
		}

		bool validated_barriers(void * impl, const barrier_batch & batch, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, batch))
			{
				return self->validator->fail(error, "a barrier names a resource this device has already taken back");
			}

			if (self->validator->checks_state())
			{
				if (self->rendering)
				{
					return self->validator->fail(error, "a barrier recorded inside a rendering scope, which has to be recorded between passes");
				}

				for (const texture_barrier & barrier : batch.textures)
				{
					if (!barrier.texture.is_valid())
					{
						return self->validator->fail(error, "a texture barrier names no texture");
					}

					if (texture_barrier_verdict(self, barrier) == detail_rhi::work_verdict::eRefused)
					{
						return self->validator->fail(error, detail_rhi::SubresourceRangeRule);
					}
				}

				for (const memory_barrier & barrier : batch.memory)
				{
					if (!state_is_usable_as_after(self, barrier.after, queue_ownership{}, error))
					{
						return false;
					}
				}

				tracking_snapshot before;
				if (!take_snapshot(self, before))
				{
					return self->validator->fail(error, "the host allocator refused the storage needed to record resource arrival states");
				}

				std::uint32_t emptyBarriers = 0;
				if (!advance_barrier_states(self, batch, emptyBarriers, error) || !self->blocks.render->barriers(self->inner, batch, error))
				{
					restore_snapshot(self, before);
					return false;
				}

				self->validator->warn_of_empty_work(emptyBarriers);

				return true;
			}

			return self->blocks.render->barriers(self->inner, batch, error);
		}

		bool validated_alias_barriers(void * impl, const std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, barriers))
			{
				return self->validator->fail(error, "an alias barrier names a resource this device has already taken back");
			}

			if (self->validator->checks_state() && self->rendering)
			{
				return self->validator->fail(error, "aliasBarriers cannot be recorded inside a rendering scope, so record it between passes");
			}

			return self->blocks.aliasing->aliasBarriers(self->inner, barriers, error);
		}

		void reconcile_native_mutation(wrapped_command_list * self, const resource_type type, const std::uint32_t index, const std::uint32_t generation,
			const tracked_subrange & span, const resource_state & finalState, const bool finalStateUnknown) AZO_NOEXCEPT
		{
			tracked_subrange written = span;
			written.resource		 = tracked_resource(type, index, generation);

			if (!retrack(self, written, finalStateUnknown ? UnknownState : pack_state(finalState)))
			{
				forget(self, written.resource);
			}

			if (self->validator->handles().lookup(written.resource) == nullptr)
			{
				return;
			}

			if (finalStateUnknown || !covers_whole_resource(written, extents_of(self, type, index, generation)))
			{
				set_pending_arrival(self, written.resource, 0, false);
				return;
			}

			set_pending_arrival(self, written.resource, finalState.use.bits(), true);
		}

		bool validated_end_native_mutation(void * impl, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (self->validator->checks_state())
			{
				for (const native_touched_buffer & touched : desc.buffers)
				{
					if (touched.access == native_mutation_access::eReadWrite)
					{
						const tracked_subrange span =
							whole_resource_span(extents_of(self, resource_type::eBuffer, touched.buffer.index, touched.buffer.generation));
						reconcile_native_mutation(
							self, resource_type::eBuffer, touched.buffer.index, touched.buffer.generation, span, touched.finalState, touched.finalStateUnknown);
					}
				}

				for (const native_touched_texture & touched : desc.textures)
				{
					if (touched.access == native_mutation_access::eReadWrite)
					{
						const tracked_subrange span =
							texture_span(touched.range, extents_of(self, resource_type::eTexture, touched.texture.index, touched.texture.generation));
						reconcile_native_mutation(self,
							resource_type::eTexture,
							touched.texture.index,
							touched.texture.generation,
							span,
							touched.finalState,
							touched.finalStateUnknown);
					}
				}
			}

			return self->blocks.nativeEscape->endNativeMutation(self->inner, desc, error);
		}

		bool validated_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (self->validator->checks_state() && self->recording)
			{
				return self->validator->fail(error, "begin on a command list that is already recording");
			}

			self->recordedStates.clear();
			self->requiredStates.clear();
			self->pendingOwnership.clear();
			self->pendingArrivals.clear();
			self->rendering		  = false;
			self->graphicsBound	  = false;
			self->computeBound	  = false;
			self->rayTracingBound = false;

			self->recordingThread = std::this_thread::get_id();
			self->checksThread	  = self->validator->checks_state();

			if (!self->blocks.render->begin(self->inner, error))
			{
				return false;
			}

			self->recording = true;

			return true;
		}

		bool validated_end(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_on_its_own_thread(self, error))
			{
				return false;
			}

			if (self->validator->checks_state())
			{
				if (!self->recording)
				{
					return self->validator->fail(error, "end on a command list that is not recording");
				}

				if (self->rendering)
				{
					return self->validator->fail(error, "end with a rendering scope still open");
				}
			}

			if (!self->blocks.render->end(self->inner, error))
			{
				return false;
			}

			self->recording = false;

			return true;
		}

		[[nodiscard]] bool attachment_format_is_renderable(
			wrapped_command_list * self, const rendering_attachment & attachment, const bool depthStencil) AZO_NOEXCEPT
		{
			const resource_record * record = self->validator->handles().lookup(registered_handle{
				.type		= resource_type::eTextureView,
				.index		= attachment.view.index,
				.generation = attachment.view.generation,
			});
			if (record == nullptr)
			{
				return true;
			}

			const auto format = static_cast<rhi::format>(record->format.load(std::memory_order_relaxed));
			if (format == format::eUndefined || self->device == nullptr || self->device->blocks.core == nullptr)
			{
				return true;
			}

			const format_support support = self->device->blocks.core->getFormatSupport(self->device->inner, format);

			return depthStencil ? support.depthStencilAttachment : support.colorAttachment;
		}

		bool validated_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!argument_is_usable(*self->validator, desc))
			{
				return self->validator->fail(error, "a rendering scope names an attachment this device has already taken back");
			}

			if (self->validator->checks_state())
			{
				if (!self->recording)
				{
					return self->validator->fail(error, "a rendering scope opened on a command list that is not recording");
				}

				if (self->rendering)
				{
					return self->validator->fail(error, "a rendering scope opened inside another one, and nothing nests here");
				}

				for (const rendering_attachment & color : desc.colors)
				{
					if (!attachment_format_is_renderable(self, color, false))
					{
						return self->validator->fail(error, "a color attachment in a format this device does not advertise as renderable");
					}
				}

				if (desc.depthStencil != nullptr && !attachment_format_is_renderable(self, *desc.depthStencil, true))
				{
					return self->validator->fail(error, "a depth stencil attachment in a format this device does not advertise as renderable");
				}
			}

			if (!self->blocks.render->beginRendering(self->inner, desc, error))
			{
				return false;
			}

			self->rendering = true;

			return true;
		}

		bool validated_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (self->validator->checks_state() && !self->rendering)
			{
				return self->validator->fail(error, "a rendering scope closed without one being open");
			}

			if (!self->blocks.render->endRendering(self->inner, error))
			{
				return false;
			}

			self->rendering		= false;
			self->graphicsBound = false;

			return true;
		}

		bool validated_set_graphics_pipeline(void * impl, const graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!all_usable(*self->validator, pipeline))
			{
				return self->validator->fail(error, "a graphics pipeline bound after this device took it back");
			}

			if (!self->blocks.render->setGraphicsPipeline(self->inner, pipeline, error))
			{
				return false;
			}

			self->graphicsBound = true;

			return true;
		}

		bool validated_set_compute_pipeline(void * impl, const compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!all_usable(*self->validator, pipeline))
			{
				return self->validator->fail(error, "a compute pipeline bound after this device took it back");
			}

			if (!self->blocks.render->setComputePipeline(self->inner, pipeline, error))
			{
				return false;
			}

			self->computeBound = true;

			return true;
		}

		bool validated_set_ray_tracing_pipeline(void * impl, const ray_tracing_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!all_usable(*self->validator, pipeline))
			{
				return self->validator->fail(error, "a ray tracing pipeline bound after this device took it back");
			}

			if (!self->blocks.rayTracing->setRayTracingPipeline(self->inner, pipeline, error))
			{
				return false;
			}

			self->rayTracingBound = true;

			return true;
		}

		[[nodiscard]] bool draw_is_legal(wrapped_command_list * self, rhi::error * error) AZO_NOEXCEPT
		{
			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (!self->validator->checks_state())
			{
				return true;
			}

			if (!self->rendering)
			{
				return self->validator->fail(error, "a draw recorded outside a rendering scope");
			}

			return self->graphicsBound ? true : self->validator->fail(error, "a draw recorded with no graphics pipeline bound");
		}

		bool validated_draw(void * impl, const std::uint32_t vertexCount, const std::uint32_t instanceCount, const std::uint32_t firstVertex,
			const std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			return draw_is_legal(self, error) ? self->blocks.render->draw(self->inner, vertexCount, instanceCount, firstVertex, firstInstance, error) : false;
		}

		bool validated_draw_indexed(void * impl, const std::uint32_t indexCount, const std::uint32_t instanceCount, const std::uint32_t firstIndex,
			const std::int32_t vertexOffset, const std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			return draw_is_legal(self, error)
					   ? self->blocks.render->drawIndexed(self->inner, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance, error)
					   : false;
		}

		bool validated_dispatch(
			void * impl, const std::uint32_t groupCountX, const std::uint32_t groupCountY, const std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);

			if (!recorded_legally(self, error))
			{
				return false;
			}

			if (self->validator->checks_state())
			{
				if (self->rendering)
				{
					return self->validator->fail(error, "a dispatch recorded inside a rendering scope");
				}

				if (!self->computeBound)
				{
					return self->validator->fail(error, "a dispatch recorded with no compute pipeline bound");
				}
			}

			return self->blocks.render->dispatch(self->inner, groupCountX, groupCountY, groupCountZ, error);
		}

	} // namespace

	void * wrap_device(void * deviceImpl, const device_desc & desc) AZO_NOEXCEPT
	{
		if (deviceImpl == nullptr || desc.validation == validation_mode::eOff)
		{
			return deviceImpl;
		}

		const auto * core = detail_rhi::query_block<core_device_api>(deviceImpl);
		if (core == nullptr)
		{
			return deviceImpl;
		}

		std::unique_ptr<wrapped_device> wrapper{ new (std::nothrow) wrapped_device() };
		if (wrapper == nullptr)
		{
			return deviceImpl;
		}

		wrapper->ownedValidator.set_mode(desc.validation);
		wrapper->ownedValidator.report_to(desc.nativeValidation.onMessage, desc.nativeValidation.messageUserData);

		wrapper->object	   = device_object();
		wrapper->inner	   = deviceImpl;
		wrapper->device	   = wrapper.get();
		wrapper->validator = &wrapper->ownedValidator;

		wrapper->blocks.core			= core;
		wrapper->blocks.present			= detail_rhi::query_block<present_api>(deviceImpl);
		wrapper->blocks.placedMemory	= detail_rhi::query_block<placed_memory_api>(deviceImpl);
		wrapper->blocks.rayTracing		= detail_rhi::query_block<ray_tracing_api>(deviceImpl);
		wrapper->blocks.query			= detail_rhi::query_block<query_api>(deviceImpl);
		wrapper->blocks.pipelineCache	= detail_rhi::query_block<pipeline_cache_api>(deviceImpl);
		wrapper->blocks.residency		= detail_rhi::query_block<residency_api>(deviceImpl);
		wrapper->blocks.deferredRelease = detail_rhi::query_block<deferred_release_api>(deviceImpl);
		wrapper->blocks.introspection	= detail_rhi::query_block<resource_introspection_api>(deviceImpl);
		wrapper->blocks.adoption		= detail_rhi::query_block<adoption_api>(deviceImpl);
		wrapper->blocks.externalSharing = detail_rhi::query_block<external_sharing_api>(deviceImpl);

		return wrapper.release();
	}

	device_validator * validator_of(void * deviceImpl) AZO_NOEXCEPT
	{
		if (deviceImpl == nullptr || detail_rhi::object_of(deviceImpl) != device_object())
		{
			return nullptr;
		}

		return static_cast<wrapped_device *>(deviceImpl)->validator;
	}

} // namespace azo::rhi::validation

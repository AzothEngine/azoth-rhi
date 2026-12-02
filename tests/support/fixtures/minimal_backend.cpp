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

#include "fixtures/minimal_backend.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/handle.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <span>
#include <string_view>

namespace azo::rhi::test::minimal
{
	namespace
	{

		std::atomic<std::size_t> g_Live{ 0 };
		std::atomic<std::uint32_t> g_NextHandle{ 1 };

		struct Object final
		{
			const backend_object * object = nullptr;
			bool presenting				  = false;
			queue_type queueType		  = queue_type::eGraphics;
			device_caps caps{};
			adapter_info adapter{};

			Object * instance = nullptr;

			Object * owner = nullptr;
			azo::vector<Object *> children;

			std::uint32_t width	 = 64;
			std::uint32_t height = 64;

			Object()
			{
				g_Live.fetch_add(1, std::memory_order_relaxed);
			}

			~Object()
			{
				g_Live.fetch_sub(1, std::memory_order_relaxed);
			}

			Object(const Object &)			   = delete;
			Object & operator=(const Object &) = delete;
			Object(Object &&)				   = delete;
			Object & operator=(Object &&)	   = delete;
		};

		[[nodiscard]] Object * New(const backend_object * published, const bool presenting = false)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the RHI holds this as a void * and hands it back to destroy.
			auto * object	   = new Object();
			object->object	   = published;
			object->presenting = presenting;

			return object;
		}

		[[nodiscard]] Object * new_child(Object * owner, const backend_object * published)
		{
			Object * child = New(published, owner->presenting);
			child->owner   = owner;
			owner->children.push_back(child);

			return child;
		}

		bool succeed(rhi::error * error) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = rhi::error{};
			}

			return true;
		}

		template <class HandleT>
		HandleT new_handle(rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);

			return HandleT{
				.index		= g_NextHandle.fetch_add(1, std::memory_order_relaxed),
				.generation = 1,
			};
		}

		template <class... Args>
		bool accept(void * /*impl*/, Args... /*args*/) AZO_NOEXCEPT
		{
			return true;
		}

		template <class... Args>
		bool accept_reporting(void * /*impl*/, Args... /*args*/, rhi::error * error) AZO_NOEXCEPT
		{
			return succeed(error);
		}

	} // namespace

	namespace
	{

		const core_device_api & core_block() AZO_NOEXCEPT;
		const queue_api & queue_block() AZO_NOEXCEPT;
		const command_pool_api & command_pool_block() AZO_NOEXCEPT;
		const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;
		const render_command_api & render_block() AZO_NOEXCEPT;
		const swapchain_api & swapchain_block() AZO_NOEXCEPT;

		const backend_object * command_list_object() AZO_NOEXCEPT
		{
			return publishing_object<published<render_command_api, &render_block>>();
		}

		const backend_object * queue_object() AZO_NOEXCEPT
		{
			return publishing_object<published<queue_api, &queue_block>>();
		}

		const backend_object * command_pool_object() AZO_NOEXCEPT
		{
			return publishing_object<published<command_pool_api, &command_pool_block>>();
		}

		const backend_object * descriptor_arena_object() AZO_NOEXCEPT
		{
			return publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>();
		}

		const backend_object * swapchain_object() AZO_NOEXCEPT
		{
			return publishing_object<published<swapchain_api, &swapchain_block>>();
		}

		graphics_api_id device_api_id(void * impl) AZO_NOEXCEPT
		{
			return static_cast<Object *>(impl)->presenting ? presenting_api::Id : headless_api::Id;
		}

		std::string_view device_api_name(void * impl) AZO_NOEXCEPT
		{
			return static_cast<Object *>(impl)->presenting ? presenting_api::DisplayName : headless_api::DisplayName;
		}

		void * create_descriptor_arena(void * impl, const descriptor_arena_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);

			return new_child(static_cast<Object *>(impl), descriptor_arena_object());
		}

		void * create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);
			Object * pool	= new_child(static_cast<Object *>(impl), command_pool_object());
			pool->queueType = desc.queueType;

			return pool;
		}

		void * get_queue(void * impl, const queue_type type, const std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
		{
			if (index != 0)
			{
				if (error != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eInvalidArgument,
						.message = "this fixture exposes one queue of each type",
					};
				}

				return nullptr;
			}

			succeed(error);
			Object * queue	 = new_child(static_cast<Object *>(impl), queue_object());
			queue->queueType = type;

			return queue;
		}

		mapped_memory Map(void * /*impl*/, buffer_handle /*buffer*/, const map_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "this fixture exposes no mappable memory",
				};
			}

			return mapped_memory{};
		}

		const device_caps & get_caps(void * impl) AZO_NOEXCEPT
		{
			return static_cast<Object *>(impl)->caps;
		}

		format_support get_format_support(void * /*impl*/, format /*format*/) AZO_NOEXCEPT
		{
			return format_support{};
		}

		const adapter_info & get_adapter_info(void * impl) AZO_NOEXCEPT
		{
			return static_cast<Object *>(impl)->adapter;
		}

		validation_message_counts get_validation_message_counts(void * /*impl*/) AZO_NOEXCEPT
		{
			return validation_message_counts{};
		}

		bool Destroy(void * /*impl*/, resource_type /*type*/, raw_handle /*handle*/, const destroy_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
		{
			return succeed(error);
		}

		// NOLINTBEGIN(cppcoreguidelines-owning-memory): these are destroy entries reached through a void *.
		void destroy_device(void * impl) AZO_NOEXCEPT
		{
			auto * device = static_cast<Object *>(impl);
			for (Object * child : device->children)
			{
				delete child;
			}

			delete device->instance;
			delete device;
		}

		void destroy_child(void * impl) AZO_NOEXCEPT
		{
			delete static_cast<Object *>(impl);
		}

		// NOLINTEND(cppcoreguidelines-owning-memory)

		const core_device_api & core_block() AZO_NOEXCEPT
		{
			static const core_device_api block
			{
				.getGraphicsApiId	= &device_api_id,
				.getGraphicsApiName = &device_api_name,
				.createBuffer =
					[](void *, const buffer_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<buffer_handle>(error);
				},
				.createTexture =
					[](void *, const texture_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<texture_handle>(error);
				},
				.createTextureView =
					[](void *, texture_handle, const texture_view_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<texture_view_handle>(error);
				},
				.createSampler =
					[](void *, const sampler_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<sampler_handle>(error);
				},
				.createDescriptorSetLayout =
					[](void *, const descriptor_set_layout_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<descriptor_set_layout_handle>(error);
				},
				.createPipelineLayout =
					[](void *, const pipeline_layout_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<pipeline_layout_handle>(error);
				},
				.createGraphicsPipeline =
					[](void *, const graphics_pipeline_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<graphics_pipeline_handle>(error);
				},
				.createComputePipeline =
					[](void *, const compute_pipeline_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<compute_pipeline_handle>(error);
				},
				.createTimeline =
					[](void *, const timeline_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<timeline_handle>(error);
				},
				.createBinarySemaphore =
					[](void *, const binary_semaphore_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<binary_semaphore_handle>(error);
				},
				.createDescriptorArena = &create_descriptor_arena,
				.createCommandPool	   = &create_command_pool,
				.getQueue			   = &get_queue,
				.map				   = &Map,
				.unmap =
					[](void *, buffer_handle, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.flushMappedRange =
					[](void *, buffer_handle, std::uint64_t, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.invalidateMappedRange =
					[](void *, buffer_handle, std::uint64_t, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.updateDescriptorsBuffer =
					[](void *, std::span<const descriptor_write_buffer>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.updateDescriptorsTexture =
					[](void *, std::span<const descriptor_write_texture>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.updateDescriptorsSampler =
					[](void *, std::span<const descriptor_write_sampler>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.getCaps					= &get_caps,
				.getFormatSupport			= &get_format_support,
				.getAdapterInfo				= &get_adapter_info,
				.getValidationMessageCounts = &get_validation_message_counts,
				.destroy					= &Destroy,
				.collectGarbage =
					[](void *, resource_type, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.collectGarbageTimeline =
					[](void *, resource_type, timeline_handle, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.destroyDevice = &destroy_device,
			};

			return block;
		}

		const queue_api & queue_block() AZO_NOEXCEPT
		{
			static const queue_api block
			{
				.getType =
					[](void * impl) AZO_NOEXCEPT
				{
					return static_cast<Object *>(impl)->queueType;
				},
				.submit =
					[](void *, const submit_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.waitIdle =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.getCompletedValue =
					[](void *, timeline_handle, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT
				{
					*out = ~std::uint64_t{ 0 };
					return succeed(error);
				},
				.wait =
					[](void *, timeline_handle, std::uint64_t, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.signal =
					[](void *, timeline_handle, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.beginDebugLabel =
					[](void *, c_string, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.endDebugLabel =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
			};

			return block;
		}

		const command_pool_api & command_pool_block() AZO_NOEXCEPT
		{
			static const command_pool_api block
			{
				.allocate =
					[](void * impl, c_string, rhi::error * error) AZO_NOEXCEPT
				{
					succeed(error);
					return static_cast<void *>(new_child(static_cast<Object *>(impl)->owner, command_list_object()));
				},
				.reset =
					[](void *, retire_point, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
			};

			return block;
		}

		const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT
		{
			static const descriptor_arena_api block
			{
				.allocate =
					[](void *, const descriptor_set_alloc_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return new_handle<descriptor_set_handle>(error);
				},
				.reset =
					[](void *, retire_point, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
			};

			return block;
		}

		const render_command_api & render_block() AZO_NOEXCEPT
		{
			static const render_command_api block
			{
				.begin =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.end =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.barriers =
					[](void *, const barrier_batch &, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.beginRendering =
					[](void *, const begin_rendering_desc &, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.endRendering =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setGraphicsPipeline =
					[](void *, graphics_pipeline_handle, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setComputePipeline =
					[](void *, compute_pipeline_handle, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.bindDescriptorSet =
					[](void *,
						pipeline_layout_handle,
						std::uint32_t,
						descriptor_set_handle,
						std::span<const dynamic_descriptor_offset>,
						rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.pushConstants =
					[](void *, pipeline_layout_handle, flags<shader_stage>, std::uint32_t, std::uint32_t, const void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setViewport =
					[](void *, const viewport &, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setScissor =
					[](void *, const rect_2d &, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setBlendConstants =
					[](void *, float, float, float, float, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setStencilReference =
					[](void *, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setDepthBias =
					[](void *, float, float, float, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setVertexBuffer =
					[](void *, std::uint32_t, buffer_handle, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.setIndexBuffer =
					[](void *, buffer_handle, std::uint64_t, bool, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.draw =
					[](void *, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.drawIndexed =
					[](void *, std::uint32_t, std::uint32_t, std::uint32_t, std::int32_t, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.dispatch =
					[](void *, std::uint32_t, std::uint32_t, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.copyBuffer =
					[](void *, buffer_handle, std::uint64_t, buffer_handle, std::uint64_t, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.copyBufferToTexture =
					[](void *, texture_handle, buffer_handle, std::span<const buffer_texture_copy>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.copyTextureToBuffer =
					[](void *, buffer_handle, texture_handle, std::span<const buffer_texture_copy>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.copyTexture =
					[](void *, texture_handle, texture_handle, std::span<const texture_copy>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.clearBuffer =
					[](void *, buffer_handle, std::uint64_t, std::uint64_t, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.clearTexture =
					[](void *, texture_handle, const clear_color &, std::span<const texture_subresource_range>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.resolveTexture =
					[](void *, texture_handle, texture_handle, std::span<const texture_resolve>, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.blit =
					[](void *, texture_handle, texture_handle, std::span<const texture_blit>, filter, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.generateMips =
					[](void *, texture_handle, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.beginDebugLabel =
					[](void *, c_string, std::uint32_t, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.endDebugLabel =
					[](void *, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
			};

			return block;
		}

		const swapchain_api & swapchain_block() AZO_NOEXCEPT
		{
			static const swapchain_api block
			{
				.acquireNextImage =
					[](void *, std::uint64_t, rhi::error * error) AZO_NOEXCEPT
				{
					succeed(error);
					return acquire_result{
						.status			= swapchain_status::eOk,
						.imageIndex		= 0,
						.imageAvailable = {},
					};
				},
				.present =
					[](void *, std::uint32_t, binary_semaphore_handle, void *, rhi::error * error) AZO_NOEXCEPT
				{
					succeed(error);
					return present_result{ .status = swapchain_status::eOk };
				},
				.getBackBuffer =
					[](void *, std::uint32_t) AZO_NOEXCEPT
				{
					return texture_handle{
						.index		= 1,
						.generation = 1,
					};
				},
				.getBackBufferView =
					[](void *, std::uint32_t) AZO_NOEXCEPT
				{
					return texture_view_handle{
						.index		= 1,
						.generation = 1,
					};
				},
				.getPerImagePresentSemaphore =
					[](void *, std::uint32_t) AZO_NOEXCEPT
				{
					return binary_semaphore_handle{
						.index		= 1,
						.generation = 1,
					};
				},
				.getFormat =
					[](void *) AZO_NOEXCEPT
				{
					return format::eBGRA8UNorm;
				},
				.getPresentMode =
					[](void *) AZO_NOEXCEPT
				{
					return present_mode::eFifo;
				},
				.getImageCount =
					[](void *) AZO_NOEXCEPT
				{
					return std::uint32_t{ 2 };
				},
				.getWidth =
					[](void * impl) AZO_NOEXCEPT
				{
					return static_cast<Object *>(impl)->width;
				},
				.getHeight =
					[](void * impl) AZO_NOEXCEPT
				{
					return static_cast<Object *>(impl)->height;
				},
				.resize =
					[](void * impl, const std::uint32_t width, const std::uint32_t height, rhi::error * error) AZO_NOEXCEPT
				{
					auto * self	 = static_cast<Object *>(impl);
					self->width	 = width;
					self->height = height;
					return succeed(error);
				},
				.setPresentMode =
					[](void *, present_mode, rhi::error * error) AZO_NOEXCEPT
				{
					return succeed(error);
				},
				.supportsReadback =
					[](void *) AZO_NOEXCEPT
				{
					return false;
				},
			};

			return block;
		}

		const present_api & present_block() AZO_NOEXCEPT
		{
			static const present_api block
			{
				.createSwapchain =
					[](void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
				{
					succeed(error);
					Object * swapchain = new_child(static_cast<Object *>(impl), swapchain_object());
					if (swapchain != nullptr)
					{
						swapchain->width  = desc.width;
						swapchain->height = desc.height;
					}

					return static_cast<void *>(swapchain);
				},
			};

			return block;
		}

		const backend_object * headless_device_object() AZO_NOEXCEPT
		{
			return publishing_object<published<core_device_api, &core_block>>();
		}

		const backend_object * presenting_device_object() AZO_NOEXCEPT
		{
			return publishing_object<published<core_device_api, &core_block>, published<present_api, &present_block>>();
		}

		template <bool Presenting>
		void * create_device(void * instanceImpl, const device_desc & /*desc*/, rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);
			Object * device	 = New(Presenting ? presenting_device_object() : headless_device_object(), Presenting);
			device->instance = static_cast<Object *>(instanceImpl);

			device->caps.apiId				= Presenting ? presenting_api::Id : headless_api::Id;
			device->caps.graphicsQueueCount = 1;
			device->caps.computeQueueCount	= 1;
			device->caps.copyQueueCount		= 1;
			device->adapter.apiId			= device->caps.apiId;
			device->adapter.name			= Presenting ? "Minimal presenting fixture" : "Minimal headless fixture";

			return device;
		}

		template <bool Presenting>
		const instance_api & instance_block() AZO_NOEXCEPT
		{
			static const instance_api block
			{
				.getGraphicsApiId =
					[](void *) AZO_NOEXCEPT
				{
					return Presenting ? presenting_api::Id : headless_api::Id;
				},
				.enumerateAdapters =
					[](void *, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT
				{
					*out = 1;

					if (!adapters.empty())
					{
						adapters.front()	   = adapter_info{};
						adapters.front().apiId = Presenting ? presenting_api::Id : headless_api::Id;
						adapters.front().name  = Presenting ? "Minimal presenting fixture" : "Minimal headless fixture";
					}

					return succeed(error);
				},
				.createDevice	 = &create_device<Presenting>,
				.destroyInstance = &destroy_child,
			};

			return block;
		}

		template <bool Presenting>
		void * create_instance(const void * /*instanceDesc*/, rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);

			return New(publishing_object<published<instance_api, &instance_block<Presenting>>>(), Presenting);
		}

	} // namespace

	rhi::result<void> register_headless(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName = headless_api::CanonicalName;
		info.info.displayName	= headless_api::DisplayName;
		info.createInstance		= &create_instance<false>;

		return registry.Register<headless_api>(info);
	}

	rhi::result<void> register_presenting(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName	   = presenting_api::CanonicalName;
		info.info.displayName	   = presenting_api::DisplayName;
		info.info.supportsSurfaces = true;
		info.createInstance		   = &create_instance<true>;

		return registry.Register<presenting_api>(info);
	}

	std::size_t headless_entry_count() AZO_NOEXCEPT
	{
		return detail_rhi::block_entries<instance_api>::Names.size() + detail_rhi::block_entries<core_device_api>::Names.size() +
			   detail_rhi::block_entries<queue_api>::Names.size() + detail_rhi::block_entries<command_pool_api>::Names.size() +
			   detail_rhi::block_entries<descriptor_arena_api>::Names.size() + detail_rhi::block_entries<render_command_api>::Names.size();
	}

	std::size_t presenting_entry_count() AZO_NOEXCEPT
	{
		return headless_entry_count() + detail_rhi::block_entries<present_api>::Names.size() + detail_rhi::block_entries<swapchain_api>::Names.size();
	}

	std::size_t live_object_count() AZO_NOEXCEPT
	{
		return g_Live.load(std::memory_order_relaxed);
	}

} // namespace azo::rhi::test::minimal

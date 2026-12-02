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
#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/backend/support/object_pool.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/core/stl/vector.hpp"

#include "__backends/null/internal.hpp"
#include "__backends/registration.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

namespace azo::rhi
{
	namespace
	{

		const core_device_api & core_device_block() AZO_NOEXCEPT;
		const present_api & present_block() AZO_NOEXCEPT;
		const placed_memory_api & placed_memory_block() AZO_NOEXCEPT;
		const ray_tracing_api & ray_tracing_block() AZO_NOEXCEPT;
		const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT;
		const query_api & query_block() AZO_NOEXCEPT;
		const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT;
		const residency_api & residency_block() AZO_NOEXCEPT;
		const adoption_api & adoption_block() AZO_NOEXCEPT;
		const instance_api & instance_block() AZO_NOEXCEPT;
		const queue_api & queue_block() AZO_NOEXCEPT;
		const sparse_api & sparse_block() AZO_NOEXCEPT;
		const command_pool_api & command_pool_block() AZO_NOEXCEPT;
		const render_command_api & render_command_block() AZO_NOEXCEPT;
		const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT;
		const ray_tracing_command_api & ray_tracing_command_block() AZO_NOEXCEPT;
		const query_command_api & query_command_block() AZO_NOEXCEPT;
		const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT;
		const indirect_api & indirect_block() AZO_NOEXCEPT;
		const indirect_count_api & indirect_count_block() AZO_NOEXCEPT;
		const native_escape_api & native_escape_block() AZO_NOEXCEPT;
		const swapchain_api & swapchain_block() AZO_NOEXCEPT;
		const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;

		template <typename HandleT>
		[[nodiscard]] HandleT mint_handle(null::null_device * device, const slot_lifetime lifetime = slot_lifetime::eOwned)
		{
			return device->handles.store<HandleT>(null::null_handle_record{ .lifetime = lifetime });
		}

		template <typename HandleT>
		[[nodiscard]] bool resolves(null::null_device * device, HandleT handle) AZO_NOEXCEPT
		{
			return device->handles.resolve(handle, HandleAlreadyChecked) != nullptr;
		}

		[[nodiscard]] void * alloc_object(null::null_device * device, const backend_object * published, queue_type queueType = queue_type::eGraphics)
		{
			null::null_object * object = device->objects.New();
			if (object == nullptr)
			{
				return nullptr;
			}

			object->object	  = published;
			object->owner	  = device;
			object->queueType = queueType;

			return object;
		}

		struct null_backend_owner final
		{
			azo::vector<std::unique_ptr<null::null_instance>> instances;
			azo::vector<std::unique_ptr<null::null_device>> devices;
		};

		[[nodiscard]] null_backend_owner & backend_owner()
		{
			static null_backend_owner s_Owner;

			return s_Owner;
		}

		[[nodiscard]] null::null_device * make_owned_device(null::null_instance * instance, const device_desc & desc, rhi::error * error)
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createDevice");
			const queue_plan plan = plan_queues(desc.queues);
			if ((plan.computeDedicated && plan.computeCount > 0) || (plan.copyDedicated && plan.copyCount > 0))
			{
				if (error != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eUnsupportedFeature,
						.message = "the Null backend has no dedicated compute or copy queue",
					};
				}

				return nullptr;
			}

			std::unique_ptr<null::null_device> device{ new (std::nothrow) null::null_device() };
			if (device == nullptr)
			{
				if (error != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eOutOfHostMemory,
						.message = "the host allocator refused the storage a Null device needs",
					};
				}

				return nullptr;
			}

			device->object					= publishing_object<published<core_device_api, &core_device_block>,
				published<present_api, &present_block>,
				published<placed_memory_api, &placed_memory_block>,
				published<ray_tracing_api, &ray_tracing_block>,
				published<query_api, &query_block>,
				published<pipeline_cache_api, &pipeline_cache_block>,
				published<residency_api, &residency_block>,
				published<resource_introspection_api, &resource_introspection_block>,
				published<adoption_api, &adoption_block>>();
			device->instanceWrapper			= instance;
			device->validation				= desc.validation;
			device->caps.apiId				= null_api::Id;
			device->caps.shaderBinaryFormat = shader_binary_format::eBackendNative;
			device->caps.graphicsQueueCount = plan.graphicsCount;
			device->caps.computeQueueCount	= plan.computeCount;
			device->caps.copyQueueCount		= plan.copyCount;

			device->caps.hasDedicatedComputeQueue = false;

			device->caps.hasDedicatedTransferQueue = false;

			device->caps.maxOpenCommandListsPerQueue = UnlimitedOpenCommandLists;

			device->caps.supportsCommandListResubmit = true;

			device->caps.supportsTextureViewSwizzle = true;
			device->caps.supportsCubeArrays			= true;
			device->caps.supportsScalarBlockLayout	= true;

			device->caps.supportsMultiPlanarFormats = true;

			device->caps.supportsScaledBlit = true;

			device->caps.supportsSamplerLodBias = true;

			// Matches the D3D12 sampler LOD bias range.
			device->caps.minSamplerLodBias = -16.0f;
			device->caps.maxSamplerLodBias = 15.99f;

			device->caps.supportsTimestampWritesInScope = true;

			// Timestamp writes and resolves produce no values to order.
			device->caps.supportsOrderedTimestamps = false;

			device->caps.sparseTier			 = sparse_tier::eResidentVolumes;
			device->caps.sparseTileSizeBytes = std::uint64_t{ 64 } * 1024;

			device->caps.maxDescriptorSets					= 8;
			device->caps.maxDescriptorsPerSet				= 65536;
			device->caps.minUniformBufferOffsetAlignment	= 1;
			device->caps.minStorageBufferOffsetAlignment	= 1;
			device->caps.minTexelBufferOffsetAlignment		= 1;
			device->caps.optimalBufferCopyOffsetAlignment	= 1;
			device->caps.optimalBufferCopyRowPitchAlignment = 1;

			device->adapter.type					  = adapter_type::eCpu;
			device->adapter.apiId					  = null_api::Id;
			device->adapter.name					  = "Null Adapter";
			device->adapter.unifiedMemoryArchitecture = true;

			null::null_device * raw	   = device.get();
			null_backend_owner & owner = backend_owner();

			std::uint32_t deviceTag = 0;
			if (!detail_rhi::acquire_device_tag(deviceTag))
			{
				if (error != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eOutOfHostMemory,
						.message = "no device tag is available, too many devices are alive at once",
					};
				}

				return nullptr;
			}

			raw->deviceTag = deviceTag;
			raw->handles.rebind(deviceTag);

			if (!detail_rhi::try_push_back(owner.devices, std::move(device)))
			{
				detail_rhi::release_device_tag(deviceTag);

				if (error != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eOutOfHostMemory,
						.message = "Null device tracking failed",
					};
				}

				return nullptr;
			}

			return raw;
		}

		[[nodiscard]] null::null_instance * make_owned_instance()
		{
			std::unique_ptr<null::null_instance> instance{ new (std::nothrow) null::null_instance() };
			if (instance == nullptr)
			{
				return nullptr;
			}

			instance->object = publishing_object<published<instance_api, &instance_block>>();

			null::null_instance * raw  = instance.get();
			null_backend_owner & owner = backend_owner();
			if (!detail_rhi::try_push_back(owner.instances, std::move(instance)))
			{
				return nullptr;
			}

			return raw;
		}

		void null_destroy_device(void * impl) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.destroyDevice");
			null_backend_owner & owner = backend_owner();

			null::null_instance * owningInstance = nullptr;
			std::uint32_t releasedTag			 = 0;
			for (const std::unique_ptr<null::null_device> & device : owner.devices)
			{
				if (device.get() == impl)
				{
					owningInstance = device->instanceWrapper;
					releasedTag	   = device->deviceTag;
					break;
				}
			}

			azo::erase_if(owner.devices,
				[impl](const std::unique_ptr<null::null_device> & device)
				{
					return device.get() == impl;
				});

			detail_rhi::release_device_tag(releasedTag);

			if (owningInstance != nullptr)
			{
				bool stillUsed = false;
				for (const std::unique_ptr<null::null_device> & device : owner.devices)
				{
					if (device->instanceWrapper == owningInstance)
					{
						stillUsed = true;
						break;
					}
				}

				if (!stillUsed)
				{
					azo::erase_if(owner.instances,
						[owningInstance](const std::unique_ptr<null::null_instance> & instance)
						{
							return instance.get() == owningInstance;
						});
				}
			}
		}

		void null_destroy_instance(void * impl) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.destroyInstance");
			null_backend_owner & owner = backend_owner();
			azo::erase_if(owner.instances,
				[impl](const std::unique_ptr<null::null_instance> & instance)
				{
					return instance.get() == impl;
				});
		}

		bool succeed(rhi::error * error) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = {};
			}

			return true;
		}

		bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = code,
					.message = message,
				};
			}

			return false;
		}

		[[nodiscard]] bool list_takes(const null::null_object * list, const record_scope scope, rhi::error * error) AZO_NOEXCEPT
		{
			const char * refusal = record_refusal_for(list->lifecycle, list->rendering, scope);

			return refusal == nullptr || fail(error, error_code::eInvalidState, refusal);
		}

		template <typename T>
		[[nodiscard]] bool store(T * out, T value, rhi::error * error) AZO_NOEXCEPT
		{
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "backend output pointer is null");
			}

			*out = std::move(value);

			return succeed(error);
		}

		template <typename T>
		[[nodiscard]] T return_value(T value, rhi::error * error) AZO_NOEXCEPT
		{
			succeed(error);

			return value;
		}

		template <typename T>
		[[nodiscard]] T fail_value(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
		{
			fail(error, code, message);

			return {};
		}

		template <typename... Args>
		[[nodiscard]] rhi::error * last_error(Args &&... args) AZO_NOEXCEPT
		{
			static_assert(sizeof...(Args) > 0);
			auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

			return std::get<sizeof...(Args) - 1>(tuple);
		}

		template <typename T, typename... Args>
		[[nodiscard]] T * output_before_error(Args &&... args) AZO_NOEXCEPT
		{
			static_assert(sizeof...(Args) > 1);
			auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

			return std::get<sizeof...(Args) - 2>(tuple);
		}

		template <typename... Args>
		bool noop_void([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
		{
			return succeed(last_error(args...));
		}

		template <record_scope Scope, typename... Args>
		bool noop_command(void * impl, Args... args) AZO_NOEXCEPT
		{
			rhi::error * error = last_error(args...);

			return list_takes(static_cast<null::null_object *>(impl), Scope, error) && succeed(error);
		}

		template <typename HandleT>
		[[nodiscard]] HandleT mint_created(null::null_device * device, rhi::error * error) AZO_NOEXCEPT
		{
			const auto handle = mint_handle<HandleT>(device);
			if (!handle.is_valid())
			{
				return fail_value<HandleT>(error, error_code::eOutOfHostMemory, "Null backend handle allocation failed");
			}

			return return_value(handle, error);
		}

		template <typename HandleT>
		void track_allocation([[maybe_unused]] null::null_device * device, [[maybe_unused]] const HandleT handle, [[maybe_unused]] const std::uint64_t size,
			[[maybe_unused]] const c_string pool) AZO_NOEXCEPT
		{
#ifdef AZOTH_RHI_ENABLE_PROFILING
			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				const auto identity = static_cast<std::uintptr_t>((std::uint64_t{ handle.generation } << 32) | handle.index);
				AZO_RHI_PROFILE_TRACK_ALLOCATION(record->memory, detail_rhi::unkept{}, std::bit_cast<const void *>(identity), size, pool);
			}
#endif
		}

		template <typename HandleT, typename... Args>
		HandleT null_create_handle(void * impl, Args... args) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.create");

			return mint_created<HandleT>(static_cast<null::null_device *>(impl), last_error(args...));
		}

		template <typename HandleT, typename DescT>
		HandleT null_create_exportable(void * impl, const DescT & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.create");
			if (!desc.exportableHandleTypes.empty())
			{
				return fail_value<HandleT>(error, error_code::eUnsupportedFeature, "the Null backend exports nothing, so nothing it creates is exportable");
			}

			return mint_created<HandleT>(static_cast<null::null_device *>(impl), error);
		}

		sampler_handle null_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.create");
			auto * device = static_cast<null::null_device *>(impl);
			if (const rhi::result<void> checked = detail_rhi::check_sampler_desc(desc, device->caps); !checked)
			{
				return fail_value<sampler_handle>(error, checked.get_error().code, checked.get_error().message);
			}

			return mint_created<sampler_handle>(device, error);
		}

		heap_handle null_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createHeap");
			const heap_handle handle = null_create_exportable<heap_handle, heap_desc>(impl, desc, error);
			if (handle.is_valid())
			{
				track_allocation(static_cast<null::null_device *>(impl), handle, desc.size, detail_rhi::GpuHeapPool);
			}

			return handle;
		}

		texture_handle null_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.create");
			auto * device = static_cast<null::null_device *>(impl);

			if (!desc.exportableHandleTypes.empty())
			{
				return fail_value<texture_handle>(
					error, error_code::eUnsupportedFeature, "the Null backend exports nothing, so nothing it creates is exportable");
			}

			if (desc.width == 0 || desc.height == 0 || desc.depth == 0)
			{
				return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
			}

			if (desc.mipLevels > detail_rhi::max_mip_levels(desc.width, desc.height, desc.type == texture_type::eTex3D ? desc.depth : 1))
			{
				return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
			}

			const auto handle = mint_created<texture_handle>(device, error);
			if (!handle.is_valid())
			{
				return handle;
			}

			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->desc = detail_rhi::recorded(desc);
			}

			track_allocation(device, handle, 0, detail_rhi::GpuTexturePool);

			return handle;
		}

		bool null_get_texture_info(void * impl, const texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.getTextureInfo");
			auto * device = static_cast<null::null_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getTextureInfo output pointer is null");
			}

			const null::null_handle_record * const record = device->handles.resolve(texture, false);
			if (record == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "getTextureInfo names a texture this device did not create");
			}

			if (record->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eUnsupportedFeature, "a swapchain back buffer has no texture description; ask the swapchain instead");
			}

			*out = texture_info{ .desc = record->desc };

			return true;
		}

		buffer_handle null_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.create");
			auto * device = static_cast<null::null_device *>(impl);

			if (!desc.exportableHandleTypes.empty())
			{
				return fail_value<buffer_handle>(
					error, error_code::eUnsupportedFeature, "the Null backend exports nothing, so nothing it creates is exportable");
			}

			if (desc.size == 0)
			{
				return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "buffer size must be greater than zero");
			}

			const auto handle = mint_created<buffer_handle>(device, error);
			if (!handle.is_valid())
			{
				return handle;
			}

			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->bufferDesc = detail_rhi::recorded(desc);
			}

			track_allocation(device, handle, desc.size, detail_rhi::GpuBufferPool);

			return handle;
		}

		bool null_get_buffer_info(void * impl, const buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.getBufferInfo");
			auto * device = static_cast<null::null_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getBufferInfo output pointer is null");
			}

			const null::null_handle_record * const record = device->handles.resolve(buffer, false);
			if (record == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "getBufferInfo names a buffer this device did not create");
			}

			const memory_access access = record->bufferDesc.memory == memory_usage::eGpuOnly || record->bufferDesc.memory == memory_usage::eTransient ||
												 record->bufferDesc.memory == memory_usage::eReserved
											 ? memory_access::eGpuOnly
											 : memory_access::eCpuVisibleCoherent;

			*out = buffer_info{
				.desc		  = record->bufferDesc,
				.memoryAccess = access,
			};

			return true;
		}

		template <typename T, typename... Args>
		bool null_default([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
		{
			T * out = output_before_error<T>(args...);
			if (out == nullptr)
			{
				return fail(last_error(args...), error_code::eInvalidArgument, "operation called with a null output");
			}

			return store(out, T{}, last_error(args...));
		}

		mapped_memory null_map(
			[[maybe_unused]] void * impl, [[maybe_unused]] buffer_handle buffer, [[maybe_unused]] const map_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.map");
			fail(error, error_code::eUnsupportedFeature, "Null backend does not expose mapped memory");

			return {};
		}

		bool null_unmap([[maybe_unused]] void * impl, [[maybe_unused]] buffer_handle buffer, rhi::error * error) AZO_NOEXCEPT
		{
			return fail(error, error_code::eInvalidState, "unmap of a buffer with no map outstanding");
		}

		graphics_api_id null_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return null_api::Id;
		}

		std::string_view null_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return null_api::DisplayName;
		}

		const device_caps & null_device_caps(void * impl) AZO_NOEXCEPT
		{
			return static_cast<null::null_device *>(impl)->caps;
		}

		const adapter_info & null_device_adapter_info(void * impl) AZO_NOEXCEPT
		{
			return static_cast<null::null_device *>(impl)->adapter;
		}

		validation_message_counts null_device_validation_message_counts([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return {};
		}

		format_support null_device_format_support([[maybe_unused]] void * impl, const rhi::format format) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.formatSupport");
			if (format == format::eUndefined)
			{
				return format_support{ .format = format };
			}

			const bool depth	  = is_depth_format(format);
			const bool compressed = detail_rhi::is_compressed_format(format);
			const bool integer	  = detail_rhi::is_integer_format(format);

			return format_support{
				.format					= format,
				.sampled				= true,
				.storage				= !depth && !compressed,
				.colorAttachment		= !depth && !compressed,
				.depthStencilAttachment = depth,
				.copySrc				= true,
				.copyDst				= true,
				.linearFiltering		= !depth && !integer,
				.blendable				= !depth && !compressed && !integer,
			};
		}

		texture_view_handle null_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createTextureView");

			auto * device										 = static_cast<null::null_device *>(impl);
			const null::null_handle_record * const sourceTexture = device->handles.resolve(texture, HandleAlreadyChecked);
			if (sourceTexture == nullptr)
			{
				return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "texture view of an invalid or stale texture handle");
			}

			const texture_desc & source = sourceTexture->desc;
			if (const char * rule = detail_rhi::view_range_refusal(desc.type, desc.range, source.mipLevels, source.arrayLayers); rule != nullptr)
			{
				return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, rule);
			}

			return mint_created<texture_view_handle>(device, error);
		}

		query_pool_handle null_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createQueryPool");

			auto * device = static_cast<null::null_device *>(impl);

			if (desc.queryCount == 0)
			{
				return fail_value<query_pool_handle>(error, error_code::eInvalidArgument, "query pool creation asked for no queries");
			}

			return mint_created<query_pool_handle>(device, error);
		}

		buffer_handle null_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createPlacedBuffer");

			auto * device = static_cast<null::null_device *>(impl);
			if (!resolves(device, desc.heap))
			{
				return fail_value<buffer_handle>(error, error_code::eInvalidHandle, "placed buffer names an invalid or stale heap handle");
			}

			const auto handle = mint_created<buffer_handle>(device, error);
			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->bufferDesc = detail_rhi::recorded(desc.buffer);
			}

			return handle;
		}

		texture_handle null_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createPlacedTexture");

			auto * device = static_cast<null::null_device *>(impl);
			if (!resolves(device, desc.heap))
			{
				return fail_value<texture_handle>(error, error_code::eInvalidHandle, "placed texture names an invalid or stale heap handle");
			}

			const auto handle = mint_created<texture_handle>(device, error);
			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->desc = detail_rhi::recorded(desc.texture);
			}

			return handle;
		}

		pipeline_layout_handle null_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createPipelineLayout");

			auto * device = static_cast<null::null_device *>(impl);
			for (const descriptor_set_layout_handle set : desc.sets)
			{
				if (!resolves(device, set))
				{
					return fail_value<pipeline_layout_handle>(
						error, error_code::eInvalidHandle, "pipeline layout with an invalid descriptor set layout handle");
				}
			}

			return mint_created<pipeline_layout_handle>(device, error);
		}

		graphics_pipeline_handle null_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createGraphicsPipeline");
			if (desc.vertexInput == nullptr)
			{
				return fail_value<graphics_pipeline_handle>(error,
					error_code::eUnsupportedFeature,
					"graphics pipeline without vertex input needs a mesh or task stage, which this backend does not have");
			}

			const vertex_input_desc & vertexInput = *desc.vertexInput;

			if (desc.raster.conservativeRasterEnable && static_cast<null::null_device *>(impl)->caps.conservativeRasterTier == conservative_raster_tier::eNone)
			{
				return fail_value<graphics_pipeline_handle>(
					error, error_code::eUnsupportedFeature, "conservative rasterization was requested on a device that reports none");
			}

			if (vertexInput.topology == primitive_topology::ePatchList && vertexInput.patchControlPoints == 0)
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "a patch list needs a non-zero patchControlPoints");
			}

			if (desc.renderTarget.colorFormatCount > desc.renderTarget.colorFormats.size() || desc.blend.attachmentCount > desc.blend.attachments.size())
			{
				return fail_value<graphics_pipeline_handle>(
					error, error_code::eInvalidArgument, "graphics pipeline names more color attachments than a render target can hold");
			}

			if (desc.shaders.empty())
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "graphics pipeline has no shader stages");
			}

			auto * device = static_cast<null::null_device *>(impl);
			if (!resolves(device, desc.layout))
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidHandle, "graphics pipeline with an invalid layout handle");
			}

			return mint_created<graphics_pipeline_handle>(device, error);
		}

		compute_pipeline_handle null_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createComputePipeline");

			if (desc.shader.isSource)
			{
				return fail_value<compute_pipeline_handle>(error, error_code::eUnsupportedFormat, "the Null backend has no shader compiler");
			}

			if (!desc.shader.threadgroupSize.is_stated())
			{
				return fail_value<compute_pipeline_handle>(error,
					error_code::eInvalidArgument,
					"compute pipeline needs a non-zero threadgroupSize on its shader, which no backend can recover from the binary");
			}

			auto * device = static_cast<null::null_device *>(impl);
			if (!resolves(device, desc.layout))
			{
				return fail_value<compute_pipeline_handle>(error, error_code::eInvalidHandle, "compute pipeline with an invalid layout handle");
			}

			return mint_created<compute_pipeline_handle>(device, error);
		}

		acceleration_structure_handle null_create_acceleration_structure(void * impl, const acceleration_structure_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createAccelerationStructure");

			auto * device = static_cast<null::null_device *>(impl);

			if (desc.storage.is_valid() && !resolves(device, desc.storage))
			{
				return fail_value<acceleration_structure_handle>(
					error, error_code::eInvalidHandle, "acceleration structure with an invalid storage buffer handle");
			}

			return mint_created<acceleration_structure_handle>(device, error);
		}

		void * null_create_descriptor_arena(void * impl, [[maybe_unused]] const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createDescriptorArena");

			void * arena = alloc_object(static_cast<null::null_device *>(impl), publishing_object<published<descriptor_arena_api, &descriptor_arena_block>>());
			if (arena == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null descriptor arena allocation failed");
			}

			return return_value(arena, error);
		}

		void * null_create_command_pool(void * impl, [[maybe_unused]] const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createCommandPool");

			void * pool = alloc_object(static_cast<null::null_device *>(impl), publishing_object<published<command_pool_api, &command_pool_block>>());
			if (pool == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null command pool allocation failed");
			}

			return return_value(pool, error);
		}

		void * null_create_swapchain(void * impl, [[maybe_unused]] const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createSwapchain");

			auto * device	 = static_cast<null::null_device *>(impl);
			auto * swapchain = static_cast<null::null_object *>(alloc_object(device, publishing_object<published<swapchain_api, &swapchain_block>>()));
			if (swapchain == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null swapchain allocation failed");
			}

			// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			for (std::uint32_t i = 0; i < null::NullSwapchainImages; ++i)
			{
				swapchain->backBuffers[i]		= mint_handle<texture_handle>(device, slot_lifetime::eSwapchainBorrowed);
				swapchain->backBufferViews[i]	= mint_handle<texture_view_handle>(device, slot_lifetime::eSwapchainBorrowed);
				swapchain->presentSemaphores[i] = mint_handle<binary_semaphore_handle>(device, slot_lifetime::eSwapchainBorrowed);

				if (!swapchain->backBuffers[i].is_valid() || !swapchain->backBufferViews[i].is_valid() || !swapchain->presentSemaphores[i].is_valid())
				{
					return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null swapchain allocation failed");
				}
			}

			// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

			return return_value(static_cast<void *>(swapchain), error);
		}

		void * null_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.getQueue");
			auto * device			  = static_cast<null::null_device *>(impl);
			const std::uint32_t count = queue_count_for_type(device->caps, type);
			if (index >= count)
			{
				return fail_value<void *>(error, error_code::eInvalidArgument, "queue index is out of range for the requested queue type");
			}

			void * queue = alloc_object(device, publishing_object<published<queue_api, &queue_block>, published<sparse_api, &sparse_block>>(), type);
			if (queue == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null queue allocation failed");
			}

			return return_value(queue, error);
		}

		bool null_destroy(
			void * impl, [[maybe_unused]] resource_type type, raw_handle handle, [[maybe_unused]] const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.destroy");

			auto * device = static_cast<null::null_device *>(impl);

			null::null_handle_record * record = device->handles.resolve(type, handle, true);
			if (record == nullptr)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a stale, foreign, or already destroyed handle");
			}

			if (record->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eValidationFailed, "destroy of a handle the device lends out and does not own, such as a back buffer");
			}

			AZO_RHI_PROFILE_RELEASE_ALLOCATION(record->memory);
			AZO_DISCARD(device->handles.retire(type, handle, true));

			[[maybe_unused]] const std::uint64_t pending = device->pendingRetire.fetch_add(1, std::memory_order_relaxed) + 1;
			AZO_RHI_PROFILE_PLOT("rhi.null.pendingRetire", static_cast<std::int64_t>(pending));

			return succeed(error);
		}

		bool null_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.collectGarbage");

			if (type == resource_type::eBuffer)
			{
				static_cast<null::null_device *>(impl)->pendingRetire.store(0, std::memory_order_relaxed);
				AZO_RHI_PROFILE_PLOT("rhi.null.pendingRetire", static_cast<std::int64_t>(0));
			}

			return succeed(error);
		}

		bool null_collect_garbage_timeline(void * impl, resource_type type, [[maybe_unused]] timeline_handle timeline,
			[[maybe_unused]] std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT
		{
			return null_collect_garbage(impl, type, error);
		}

		timeline_handle null_adopt_timeline([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
			[[maybe_unused]] const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			return fail_value<timeline_handle>(error, error_code::eUnsupportedFeature, "the Null backend has no native timeline to adopt");
		}

		binary_semaphore_handle null_adopt_binary_semaphore([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api,
			[[maybe_unused]] const void * nativeImport, [[maybe_unused]] const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eUnsupportedFeature, "the Null backend has no native binary semaphore to adopt");
		}

		bool null_get_native_timeline([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] timeline_handle timeline,
			[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return fail(error, error_code::eUnsupportedFeature, "the Null backend has no native timeline to hand back");
		}

		bool null_get_native_binary_semaphore([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api,
			[[maybe_unused]] binary_semaphore_handle semaphore, [[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return fail(error, error_code::eUnsupportedFeature, "the Null backend has no native binary semaphore to hand back");
		}

		texture_view_handle null_adopt_texture_view([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api,
			[[maybe_unused]] const void * nativeImport, [[maybe_unused]] const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			return fail_value<texture_view_handle>(error, error_code::eUnsupportedFeature, "the Null backend has no native texture view to adopt");
		}

		sampler_handle null_adopt_sampler([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
			[[maybe_unused]] const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			return fail_value<sampler_handle>(error, error_code::eUnsupportedFeature, "the Null backend has no native sampler to adopt");
		}

		bool null_get_native_texture_view([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] texture_view_handle view,
			[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return fail(error, error_code::eUnsupportedFeature, "the Null backend has no native texture view to hand back");
		}

		bool null_get_native_sampler([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] sampler_handle sampler,
			[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return fail(error, error_code::eUnsupportedFeature, "the Null backend has no native sampler to hand back");
		}

		buffer_handle null_adopt_buffer(void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
			const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.adoptBuffer");

			auto * device	  = static_cast<null::null_device *>(impl);
			const auto handle = mint_handle<buffer_handle>(device);
			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->bufferDesc = detail_rhi::recorded(desc.desc);
			}

			return return_value(handle, error);
		}

		texture_handle null_adopt_texture(void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
			const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.adoptTexture");

			auto * device	  = static_cast<null::null_device *>(impl);
			const auto handle = mint_handle<texture_handle>(device);
			if (null::null_handle_record * record = device->handles.resolve(handle, HandleAlreadyChecked); record != nullptr)
			{
				record->desc = detail_rhi::recorded(desc.desc);
			}

			return return_value(handle, error);
		}

		bool null_get_native_buffer([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] buffer_handle buffer,
			[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return succeed(error);
		}

		bool null_get_native_texture([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] texture_handle texture,
			[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
		{
			return succeed(error);
		}

		queue_type null_queue_type(void * impl) AZO_NOEXCEPT
		{
			return static_cast<null::null_object *>(impl)->queueType;
		}

		bool null_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.submit");

			const null::null_device * device = static_cast<null::null_object *>(impl)->owner;

			// Null submissions have no pending work to prevent resubmission.
			if (const char * refusal = submit_refusal_for_lists(desc.commandLists,
					device->caps.supportsCommandListResubmit,
					[](const command_list & list)
					{
						return static_cast<const null::null_object *>(detail_rhi::unwrapped_impl_of(list));
					},
					[](const null::null_object &)
					{
						return false;
					});

				refusal != nullptr)
			{
				return fail(error, error_code::eInvalidState, refusal);
			}

			for (const command_list * list : desc.commandLists)
			{
				if (list == nullptr)
				{
					continue;
				}

				auto * record	  = static_cast<null::null_object *>(detail_rhi::unwrapped_impl_of(*list));
				record->lifecycle = list_lifecycle::eSubmitted;
			}

			return succeed(error);
		}

		bool null_queue_bind_sparse([[maybe_unused]] void * impl, [[maybe_unused]] const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.bindSparse");

			return succeed(error);
		}

		void * null_command_pool_allocate(void * impl, [[maybe_unused]] c_string debugName, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.commandPool.allocate");

			auto * poolObject		   = static_cast<null::null_object *>(impl);
			null::null_device * device = poolObject->owner;

			if (poolObject->handedOut < poolObject->lists.size())
			{
				null::null_object * recycled = azo::rhi::detail_rhi::at(poolObject->lists, poolObject->handedOut);
				++poolObject->handedOut;
				return return_value(static_cast<void *>(recycled), error);
			}

			void * listObject = alloc_object(device,
				publishing_object<published<render_command_api, &render_command_block>,
					published<aliasing_command_api, &aliasing_command_block>,
					published<ray_tracing_command_api, &ray_tracing_command_block>,
					published<query_command_api, &query_command_block>,
					published<pass_timestamp_api, &pass_timestamp_block>,
					published<indirect_api, &indirect_block>,
					published<indirect_count_api, &indirect_count_block>,
					published<native_escape_api, &native_escape_block>>());
			if (listObject == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null command list allocation failed");
			}

			if (!detail_rhi::try_push_back(poolObject->lists, static_cast<null::null_object *>(listObject)))
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null command list allocation failed");
			}

			++poolObject->handedOut;

			return return_value(listObject, error);
		}

		bool null_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.commandPool.reset");

			auto * poolObject = static_cast<null::null_object *>(impl);
			for (null::null_object * listObject : poolObject->lists)
			{
				listObject->lifecycle = list_lifecycle::eFresh;
				listObject->rendering = false;
			}

			poolObject->handedOut = 0;

			return succeed(error);
		}

		bool null_begin_native_mutation(
			void * impl, graphics_api_id api, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			if (api != null_api::Id)
			{
				return fail(error, error_code::eUnsupportedApi, "native mutation API does not match the device backend");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error) && succeed(error);
		}

		bool null_command_list_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.commandListBegin");
			auto * list		= static_cast<null::null_object *>(impl);
			list->lifecycle = list_lifecycle::eRecording;
			list->rendering = false;
			list->passScope = {};

			return succeed(error);
		}

		bool null_command_list_end(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.commandListEnd");
			auto * list		= static_cast<null::null_object *>(impl);
			list->lifecycle = list_lifecycle::eEnded;
			list->rendering = false;

			return succeed(error);
		}

		bool null_command_list_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.barriers");
			auto * list				   = static_cast<null::null_object *>(impl);
			null::null_device * device = list->owner;
			for (const buffer_barrier & barrier : barriers.buffers)
			{
				if (device->handles.resolve(barrier.buffer, true) == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "buffer barrier names a buffer this device did not create");
				}
			}

			for (const texture_barrier & barrier : barriers.textures)
			{
				if (!resolves(device, barrier.texture))
				{
					return fail(error, error_code::eInvalidHandle, "texture barrier names a texture this device did not create");
				}
			}

			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			for (const buffer_barrier & barrier : barriers.buffers)
			{
				const null::null_handle_record * const record = device->handles.resolve(barrier.buffer, HandleAlreadyChecked);
				if (detail_rhi::judge_buffer_range(barrier.offset, barrier.size, record->bufferDesc.size) == detail_rhi::work_verdict::eRefused)
				{
					return fail(error, error_code::eInvalidArgument, detail_rhi::BufferRangeRule);
				}
			}

			for (const texture_barrier & barrier : barriers.textures)
			{
				const null::null_handle_record * const record = device->handles.resolve(barrier.texture, HandleAlreadyChecked);
				if (detail_rhi::judge_subresource_range(barrier.range, record->desc.mipLevels, record->desc.arrayLayers) == detail_rhi::work_verdict::eRefused)
				{
					return fail(error, error_code::eInvalidArgument, detail_rhi::SubresourceRangeRule);
				}
			}

			return succeed(error);
		}

		descriptor_set_handle null_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.descriptorArena.allocate");

			auto * arena			   = static_cast<null::null_object *>(impl);
			null::null_device * device = arena->owner;
			if (!resolves(device, desc.layout))
			{
				return fail_value<descriptor_set_handle>(error, error_code::eInvalidHandle, "descriptor set allocated from an invalid or stale layout handle");
			}

			const auto handle = device->handles.store<descriptor_set_handle>(null::null_handle_record{});
			if (!handle.is_valid())
			{
				return fail_value<descriptor_set_handle>(error, error_code::eOutOfHostMemory, "Null descriptor set allocation failed");
			}

			return return_value(handle, error);
		}

		bool null_arena_reset([[maybe_unused]] void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.descriptorArena.reset");

			return succeed(error);
		}

		[[nodiscard]] null::null_device * list_owner(void * impl) AZO_NOEXCEPT
		{
			return static_cast<null::null_object *>(impl)->owner;
		}

		template <typename HandleT>
		bool requires_created(null::null_device * device, const HandleT handle, const char * refusal, rhi::error * error) AZO_NOEXCEPT
		{
			return resolves(device, handle) ? succeed(error) : fail(error, error_code::eInvalidHandle, refusal);
		}

		bool null_bind_descriptor_set(void * impl, [[maybe_unused]] pipeline_layout_handle layout, [[maybe_unused]] std::uint32_t setIndex,
			const descriptor_set_handle set, [[maybe_unused]] std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), set, "bindDescriptorSet names a descriptor set this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.beginRendering");
			null::null_device * device = list_owner(impl);
			for (const rendering_attachment & color : desc.colors)
			{
				if (!resolves(device, color.view))
				{
					return fail(error, error_code::eInvalidHandle, "beginRendering names a color view this device did not create");
				}
			}

			if (desc.depthStencil != nullptr && !resolves(device, desc.depthStencil->view))
			{
				return fail(error, error_code::eInvalidHandle, "beginRendering names a depth view this device did not create");
			}

			if (desc.timestamps != nullptr && !resolves(device, desc.timestamps->pool))
			{
				return fail(error, error_code::eInvalidHandle, "beginRendering names a timestamp pool this device did not create");
			}

			auto * list = static_cast<null::null_object *>(impl);
			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			list->rendering = true;

			return succeed(error);
		}

		bool null_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.endRendering");
			auto * list = static_cast<null::null_object *>(impl);
			if (!list_takes(list, record_scope::eInsideRendering, error))
			{
				return false;
			}

			list->rendering = false;

			return succeed(error);
		}

		bool null_set_graphics_pipeline(void * impl, const graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), pipeline, "setGraphicsPipeline names a pipeline this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_set_compute_pipeline(void * impl, const compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), pipeline, "setComputePipeline names a pipeline this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_set_vertex_buffer(
			void * impl, [[maybe_unused]] std::uint32_t slot, const buffer_handle buffer, [[maybe_unused]] std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), buffer, "setVertexBuffer names a buffer this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_set_index_buffer(
			void * impl, const buffer_handle buffer, [[maybe_unused]] std::uint64_t offset, [[maybe_unused]] bool index32, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), buffer, "setIndexBuffer names a buffer this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_draw_indirect(void * impl, const buffer_handle args, [[maybe_unused]] std::uint64_t offset, [[maybe_unused]] std::uint32_t drawCount,
			[[maybe_unused]] std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), args, "an indirect draw names an argument buffer this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eInsideRendering, error);
		}

		bool null_dispatch_indirect(void * impl, const buffer_handle args, [[maybe_unused]] std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.dispatchIndirect");
			return requires_created(list_owner(impl), args, "dispatchIndirect names an argument buffer this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error);
		}

		bool null_draw_indirect_count(void * impl, const buffer_handle args, [[maybe_unused]] std::uint64_t argsOffset, const buffer_handle count,
			[[maybe_unused]] std::uint64_t countOffset, [[maybe_unused]] std::uint32_t maxDrawCount, [[maybe_unused]] std::uint32_t stride,
			rhi::error * error) AZO_NOEXCEPT
		{
			null::null_device * device = list_owner(impl);
			if (!resolves(device, args) || !resolves(device, count))
			{
				return fail(error, error_code::eInvalidHandle, "an indirect count draw names a buffer this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eInsideRendering, error) && succeed(error);
		}

		bool null_reset_query_pool(void * impl, const query_pool_handle pool, [[maybe_unused]] std::uint32_t firstQuery,
			[[maybe_unused]] std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.resetQueryPool");
			return requires_created(list_owner(impl), pool, "resetQueryPool names a pool this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_write_timestamp(
			void * impl, const query_pool_handle pool, [[maybe_unused]] std::uint32_t query, [[maybe_unused]] flags<stage> stages, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), pool, "writeTimestamp names a pool this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT
		{
			auto * list = static_cast<null::null_object *>(impl);
			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			return set_pass_timestamps_by_writes(list->passScope,
				writes,
				sampled,
				[impl, error](const query_pool_handle pool, const std::uint32_t query) AZO_NOEXCEPT
				{
					return null_write_timestamp(impl, pool, query, stage::eAllCommands, error);
				});
		}

		bool null_begin_or_end_query(void * impl, const query_pool_handle pool, [[maybe_unused]] std::uint32_t query, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), pool, "a query names a pool this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_resolve_query_data(void * impl, const query_pool_handle pool, [[maybe_unused]] std::uint32_t firstQuery,
			[[maybe_unused]] std::uint32_t queryCount, const buffer_handle dst, [[maybe_unused]] std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.resolveQueryData");
			null::null_device * device = list_owner(impl);
			if (!resolves(device, pool) || !resolves(device, dst))
			{
				return fail(error, error_code::eInvalidHandle, "resolveQueryData names a pool or buffer this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_set_ray_tracing_pipeline(void * impl, const ray_tracing_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT
		{
			return requires_created(list_owner(impl), pipeline, "setRayTracingPipeline names a pipeline this device did not create", error) &&
				   list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error);
		}

		bool null_copy_or_compact_acceleration_structure(
			void * impl, const acceleration_structure_handle dst, const acceleration_structure_handle src, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.copyOrCompactAccelerationStructure");
			null::null_device * device = list_owner(impl);
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "an acceleration structure copy names a structure this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error) && succeed(error);
		}

		bool null_trace_rays(void * impl, const shader_binding_table_desc & sbt, [[maybe_unused]] std::uint32_t width, [[maybe_unused]] std::uint32_t height,
			[[maybe_unused]] std::uint32_t depth, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.traceRays");
			null::null_device * device = list_owner(impl);
			for (const shader_binding_table_region & region : { sbt.rayGeneration, sbt.miss, sbt.hit, sbt.callable })
			{
				if (region.size != 0 && !resolves(device, region.buffer))
				{
					return fail(error, error_code::eInvalidHandle, "traceRays names a shader binding table buffer this device did not create");
				}
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_clear_buffer(void * impl, const buffer_handle buffer, const std::uint64_t offset, const std::uint64_t size,
			[[maybe_unused]] const std::uint32_t value, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.clearBuffer");
			auto * list									  = static_cast<null::null_object *>(impl);
			const null::null_handle_record * const record = list->owner->handles.resolve(buffer, HandleAlreadyChecked);
			if (record == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "clearBuffer names a buffer this device did not create");
			}

			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			if (detail_rhi::resolve_buffer_fill(offset, size, record->bufferDesc.size).verdict == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BufferFillRule);
			}

			return succeed(error);
		}

		bool null_blit(void * impl, const texture_handle dst, const texture_handle src, const std::span<const texture_blit> regions,
			[[maybe_unused]] const filter filter, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.blit");
			auto * list									  = static_cast<null::null_object *>(impl);
			null::null_device * device					  = list->owner;
			const null::null_handle_record * const target = device->handles.resolve(dst, HandleAlreadyChecked);
			const null::null_handle_record * const source = device->handles.resolve(src, HandleAlreadyChecked);
			if (target == nullptr || source == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "blit names a texture this device did not create");
			}

			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			const auto described = [](const texture_desc & desc)
			{
				return detail_rhi::blit_texture{
					.type	= desc.type,
					.extent = {
						.width	= desc.width,
						.height = desc.height,
						.depth	= desc.depth,
					},
					.mipLevels	 = desc.mipLevels,
					.arrayLayers = desc.arrayLayers,
				};
			};

			if (detail_rhi::judge_blits(regions, described(source->desc), described(target->desc)) == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::BlitBoxRule);
			}

			return succeed(error);
		}

		bool null_copy_buffer(void * impl, const buffer_handle dst, [[maybe_unused]] const std::uint64_t dstOffset, const buffer_handle src,
			[[maybe_unused]] const std::uint64_t srcOffset, [[maybe_unused]] const std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.copyBuffer");
			null::null_device * device = static_cast<null::null_object *>(impl)->owner;
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "copyBuffer names a buffer this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_copy_buffer_to_texture(void * impl, const texture_handle dst, const buffer_handle src,
			[[maybe_unused]] const std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.copyBufferToTexture");
			null::null_device * device = static_cast<null::null_object *>(impl)->owner;
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "copyBufferToTexture names a texture or buffer this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_copy_texture_to_buffer(void * impl, const buffer_handle dst, const texture_handle src,
			[[maybe_unused]] const std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.copyTextureToBuffer");
			null::null_device * device = static_cast<null::null_object *>(impl)->owner;
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "copyTextureToBuffer names a buffer or texture this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_copy_texture(void * impl, const texture_handle dst, const texture_handle src, [[maybe_unused]] const std::span<const texture_copy> regions,
			rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.copyTexture");
			null::null_device * device = static_cast<null::null_object *>(impl)->owner;
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "copyTexture names a texture this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_clear_texture(void * impl, const texture_handle texture, [[maybe_unused]] const clear_color & color,
			const std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.clearTexture");
			auto * list									  = static_cast<null::null_object *>(impl);
			const null::null_handle_record * const record = list->owner->handles.resolve(texture, HandleAlreadyChecked);
			if (record == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "clearTexture names a texture this device did not create");
			}

			if (!list_takes(list, record_scope::eOutsideRendering, error))
			{
				return false;
			}

			if (!detail_rhi::clears_as_color(record->desc.format))
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::ClearFormatRule);
			}

			if (detail_rhi::judge_clear_ranges(ranges, record->desc.mipLevels, record->desc.arrayLayers) == detail_rhi::work_verdict::eRefused)
			{
				return fail(error, error_code::eInvalidArgument, detail_rhi::ClearRangeRule);
			}

			return succeed(error);
		}

		bool null_resolve_texture(void * impl, const texture_handle dst, const texture_handle src,
			[[maybe_unused]] const std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.resolveTexture");
			null::null_device * device = static_cast<null::null_object *>(impl)->owner;
			if (!resolves(device, dst) || !resolves(device, src))
			{
				return fail(error, error_code::eInvalidHandle, "resolveTexture names a texture this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_generate_mips(void * impl, const texture_handle texture, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.generateMips");
			if (!resolves(static_cast<null::null_object *>(impl)->owner, texture))
			{
				return fail(error, error_code::eInvalidHandle, "generateMips names a texture this device did not create");
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eOutsideRendering, error) && succeed(error);
		}

		bool null_command_list_build_acceleration_structures(
			void * impl, std::span<const acceleration_structure_build_desc> builds, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.buildAccelerationStructures");
			null::null_device * device = list_owner(impl);
			for (const acceleration_structure_build_desc & build : builds)
			{
				bool named = resolves(device, build.dst) && resolves(device, build.scratchBuffer);
				named	   = named && (build.mode != acceleration_structure_build_mode::eUpdate || resolves(device, build.src));
				named	   = named && (build.instanceCount == 0 || resolves(device, build.instanceBuffer));
				for (const acceleration_structure_geometry_desc & geometry : build.geometries)
				{
					named = named && resolves(device, geometry.vertexBuffer) && (!geometry.indexBuffer.is_valid() || resolves(device, geometry.indexBuffer));
				}

				if (!named)
				{
					return fail(error, error_code::eInvalidHandle, "buildAccelerationStructures names a structure or buffer this device did not create");
				}
			}

			return list_takes(static_cast<null::null_object *>(impl), record_scope::eAnywhere, error) && succeed(error);
		}

		acquire_result null_acquire(void * impl, [[maybe_unused]] std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.acquire");
			const auto * swapchain = static_cast<null::null_object *>(impl);

			return return_value(
				acquire_result{
					.status		= swapchain_status::eOk,
					.imageIndex = 0,
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					.imageAvailable = swapchain->presentSemaphores[0],
				},
				error);
		}

		present_result null_present([[maybe_unused]] void * impl, [[maybe_unused]] std::uint32_t imageIndex,
			[[maybe_unused]] binary_semaphore_handle renderFinished, [[maybe_unused]] void * queueImpl, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.present");

			return return_value(present_result{ .status = swapchain_status::eOk }, error);
		}

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		texture_handle null_swapchain_back_buffer(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
		{
			const auto * swapchain = static_cast<null::null_object *>(impl);

			return imageIndex < null::NullSwapchainImages ? swapchain->backBuffers[imageIndex] : texture_handle{};
		}

		texture_view_handle null_swapchain_back_buffer_view(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
		{
			const auto * swapchain = static_cast<null::null_object *>(impl);

			return imageIndex < null::NullSwapchainImages ? swapchain->backBufferViews[imageIndex] : texture_view_handle{};
		}

		binary_semaphore_handle null_swapchain_present_semaphore(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT
		{
			const auto * swapchain = static_cast<null::null_object *>(impl);

			return imageIndex < null::NullSwapchainImages ? swapchain->presentSemaphores[imageIndex] : binary_semaphore_handle{};
		}

		// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		rhi::format null_swapchain_format([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return format::eBGRA8UNorm;
		}

		present_mode null_swapchain_present_mode([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return present_mode::eFifo;
		}

		bool null_swapchain_supports_readback([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return false;
		}

		std::uint32_t null_swapchain_image_count([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return 3;
		}

		std::uint32_t null_swapchain_extent([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return 1;
		}

		graphics_api_id null_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return null_api::Id;
		}

		bool null_enumerate_adapters([[maybe_unused]] void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.enumerateAdapters");
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "adapter count output pointer is null");
			}

			*out = 0;

			if (!adapters.empty())
			{
				adapters.front() = adapter_info{
					.type					   = adapter_type::eCpu,
					.apiId					   = null_api::Id,
					.unifiedMemoryArchitecture = true,
					.name					   = "Null Adapter",
				};
			}

			*out = 1;

			return succeed(error);
		}

		void * null_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			null::null_device * device = make_owned_device(static_cast<null::null_instance *>(impl), desc, error);
			if (device == nullptr)
			{
				return nullptr;
			}

			return return_value(static_cast<void *>(device), error);
		}

		void * null_create_instance([[maybe_unused]] const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.createInstance");
			null::null_instance * instance = make_owned_instance();
			if (instance == nullptr)
			{
				return fail_value<void *>(error, error_code::eOutOfHostMemory, "Null instance creation failed");
			}

			return return_value(static_cast<void *>(instance), error);
		}

		const core_device_api & core_device_block() AZO_NOEXCEPT
		{
			static const core_device_api block
			{
				.getGraphicsApiId			= &null_device_api_id,
				.getGraphicsApiName			= &null_device_api_name,
				.createBuffer				= &null_create_buffer,
				.createTexture				= &null_create_texture,
				.createTextureView			= &null_create_texture_view,
				.createSampler				= &null_create_sampler,
				.createDescriptorSetLayout	= &null_create_handle<descriptor_set_layout_handle>,
				.createPipelineLayout		= &null_create_pipeline_layout,
				.createGraphicsPipeline		= &null_create_graphics_pipeline,
				.createComputePipeline		= &null_create_compute_pipeline,
				.createTimeline				= &null_create_exportable<timeline_handle, timeline_desc>,
				.createBinarySemaphore		= &null_create_exportable<binary_semaphore_handle, binary_semaphore_desc>,
				.createDescriptorArena		= &null_create_descriptor_arena,
				.createCommandPool			= &null_create_command_pool,
				.getQueue					= &null_get_queue,
				.map						= &null_map,
				.unmap						= &null_unmap,
				.flushMappedRange			= &noop_void,
				.invalidateMappedRange		= &noop_void,
				.updateDescriptorsBuffer	= &noop_void,
				.updateDescriptorsTexture	= &noop_void,
				.updateDescriptorsSampler	= &noop_void,
				.getCaps					= &null_device_caps,
				.getFormatSupport			= &null_device_format_support,
				.getAdapterInfo				= &null_device_adapter_info,
				.getValidationMessageCounts = &null_device_validation_message_counts,
				.destroy					= &null_destroy,
				.collectGarbage				= &null_collect_garbage,
				.collectGarbageTimeline		= &null_collect_garbage_timeline,
				.destroyDevice				= &null_destroy_device,
			};

			return block;
		}

		const present_api & present_block() AZO_NOEXCEPT
		{
			static const present_api block
			{
				.createSwapchain = &null_create_swapchain,
			};

			return block;
		}

		const placed_memory_api & placed_memory_block() AZO_NOEXCEPT
		{
			static const placed_memory_api block
			{
				.createHeap			  = &null_create_heap,
				.createPlacedBuffer	  = &null_create_placed_buffer,
				.createPlacedTexture  = &null_create_placed_texture,
				.getTextureMemoryInfo = &null_default<memory_info>,
				.getBufferMemoryInfo  = &null_default<memory_info>,
			};

			return block;
		}

		const ray_tracing_api & ray_tracing_block() AZO_NOEXCEPT
		{
			static const ray_tracing_api block
			{
				.createRayTracingPipeline				= &null_create_handle<ray_tracing_pipeline_handle>,
				.createAccelerationStructure			= &null_create_acceleration_structure,
				.updateDescriptorsAccelerationStructure = &noop_void,
			};

			return block;
		}

		const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT
		{
			static const resource_introspection_api block
			{
				.getTextureInfo = &null_get_texture_info,
				.getBufferInfo	= &null_get_buffer_info,
			};

			return block;
		}

		const query_api & query_block() AZO_NOEXCEPT
		{
			static const query_api block
			{
				.createQueryPool	= &null_create_query_pool,
				.calibrateTimestamp = &null_default<timestamp_calibration>,
			};

			return block;
		}

		const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT
		{
			static const pipeline_cache_api block
			{
				.createPipelineCache  = &null_create_handle<pipeline_cache_handle>,
				.getPipelineCacheData = &null_default<pipeline_cache_data>,
			};

			return block;
		}

		const residency_api & residency_block() AZO_NOEXCEPT
		{
			static const residency_api block
			{
				.queryMemoryBudget	  = &null_default<memory_budget_info>,
				.setResidencyPriority = &noop_void,
			};

			return block;
		}

		const adoption_api & adoption_block() AZO_NOEXCEPT
		{
			static const adoption_api block
			{
				.adoptBuffer			  = &null_adopt_buffer,
				.adoptTexture			  = &null_adopt_texture,
				.getNativeBuffer		  = &null_get_native_buffer,
				.getNativeTexture		  = &null_get_native_texture,
				.adoptTextureView		  = &null_adopt_texture_view,
				.adoptSampler			  = &null_adopt_sampler,
				.getNativeTextureView	  = &null_get_native_texture_view,
				.getNativeSampler		  = &null_get_native_sampler,
				.adoptTimeline			  = &null_adopt_timeline,
				.adoptBinarySemaphore	  = &null_adopt_binary_semaphore,
				.getNativeTimeline		  = &null_get_native_timeline,
				.getNativeBinarySemaphore = &null_get_native_binary_semaphore,
			};

			return block;
		}

		const instance_api & instance_block() AZO_NOEXCEPT
		{
			static const instance_api block
			{
				.getGraphicsApiId  = &null_instance_api_id,
				.enumerateAdapters = &null_enumerate_adapters,
				.createDevice	   = &null_instance_create_device,
				.destroyInstance   = &null_destroy_instance,
			};

			return block;
		}

		const queue_api & queue_block() AZO_NOEXCEPT
		{
			static const queue_api block
			{
				.getType		   = &null_queue_type,
				.submit			   = &null_queue_submit,
				.waitIdle		   = &noop_void,
				.getCompletedValue = &null_default<std::uint64_t>,
				.wait			   = &noop_void,
				.signal			   = &noop_void,
				.beginDebugLabel   = &noop_void,
				.endDebugLabel	   = &noop_void,
			};

			return block;
		}

		const sparse_api & sparse_block() AZO_NOEXCEPT
		{
			static const sparse_api block
			{
				.bindSparse = &null_queue_bind_sparse,
			};

			return block;
		}

		const command_pool_api & command_pool_block() AZO_NOEXCEPT
		{
			static const command_pool_api block
			{
				.allocate = &null_command_pool_allocate,
				.reset	  = &null_command_pool_reset,
			};

			return block;
		}

		const render_command_api & render_command_block() AZO_NOEXCEPT
		{
			static const render_command_api block
			{
				.begin				 = &null_command_list_begin,
				.end				 = &null_command_list_end,
				.barriers			 = &null_command_list_barriers,
				.beginRendering		 = &null_begin_rendering,
				.endRendering		 = &null_end_rendering,
				.setGraphicsPipeline = &null_set_graphics_pipeline,
				.setComputePipeline	 = &null_set_compute_pipeline,
				.bindDescriptorSet	 = &null_bind_descriptor_set,
				.pushConstants		 = &noop_command<record_scope::eAnywhere>,
				.setViewport		 = &noop_command<record_scope::eAnywhere>,
				.setScissor			 = &noop_command<record_scope::eAnywhere>,
				.setBlendConstants	 = &noop_command<record_scope::eAnywhere>,
				.setStencilReference = &noop_command<record_scope::eAnywhere>,
				.setDepthBias		 = &noop_command<record_scope::eAnywhere>,
				.setVertexBuffer	 = &null_set_vertex_buffer,
				.setIndexBuffer		 = &null_set_index_buffer,
				.draw				 = &noop_command<record_scope::eInsideRendering>,
				.drawIndexed		 = &noop_command<record_scope::eInsideRendering>,
				.dispatch			 = &noop_command<record_scope::eOutsideRendering>,
				.copyBuffer			 = &null_copy_buffer,
				.copyBufferToTexture = &null_copy_buffer_to_texture,
				.copyTextureToBuffer = &null_copy_texture_to_buffer,
				.copyTexture		 = &null_copy_texture,
				.clearBuffer		 = &null_clear_buffer,
				.clearTexture		 = &null_clear_texture,
				.resolveTexture		 = &null_resolve_texture,
				.blit				 = &null_blit,
				.generateMips		 = &null_generate_mips,
				.beginDebugLabel	 = &noop_command<record_scope::eAnywhere>,
				.endDebugLabel		 = &noop_command<record_scope::eAnywhere>,
			};

			return block;
		}

		bool null_alias_barriers(void * impl, const std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.null.aliasBarriers");
			auto * list				   = static_cast<null::null_object *>(impl);
			null::null_device * device = list->owner;

			for (const alias_barrier & barrier : barriers)
			{
				if ((barrier.beforeBuffer.is_valid() && device->handles.resolve(barrier.beforeBuffer, true) == nullptr) ||
					(barrier.afterBuffer.is_valid() && device->handles.resolve(barrier.afterBuffer, true) == nullptr) ||
					(barrier.beforeTexture.is_valid() && device->handles.resolve(barrier.beforeTexture, true) == nullptr) ||
					(barrier.afterTexture.is_valid() && device->handles.resolve(barrier.afterTexture, true) == nullptr))
				{
					return fail(error, error_code::eInvalidHandle, "aliasBarriers with an invalid resource handle");
				}
			}

			return list_takes(list, record_scope::eOutsideRendering, error) && succeed(error);
		}

		const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT
		{
			static const aliasing_command_api block
			{
				.aliasBarriers = &null_alias_barriers,
			};

			return block;
		}

		const ray_tracing_command_api & ray_tracing_command_block() AZO_NOEXCEPT
		{
			static const ray_tracing_command_api block
			{
				.setRayTracingPipeline		  = &null_set_ray_tracing_pipeline,
				.buildAccelerationStructures  = &null_command_list_build_acceleration_structures,
				.copyAccelerationStructure	  = &null_copy_or_compact_acceleration_structure,
				.compactAccelerationStructure = &null_copy_or_compact_acceleration_structure,
				.traceRays					  = &null_trace_rays,
			};

			return block;
		}

		const query_command_api & query_command_block() AZO_NOEXCEPT
		{
			static const query_command_api block
			{
				.resetQueryPool	  = &null_reset_query_pool,
				.writeTimestamp	  = &null_write_timestamp,
				.beginQuery		  = &null_begin_or_end_query,
				.endQuery		  = &null_begin_or_end_query,
				.resolveQueryData = &null_resolve_query_data,
			};

			return block;
		}

		const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT
		{
			static const pass_timestamp_api block
			{
				.setPassTimestamps = &null_set_pass_timestamps,
			};

			return block;
		}

		const indirect_api & indirect_block() AZO_NOEXCEPT
		{
			static const indirect_api block
			{
				.drawIndirect		 = &null_draw_indirect,
				.drawIndexedIndirect = &null_draw_indirect,
				.dispatchIndirect	 = &null_dispatch_indirect,
			};

			return block;
		}

		const indirect_count_api & indirect_count_block() AZO_NOEXCEPT
		{
			static const indirect_count_api block
			{
				.drawIndirectCount		  = &null_draw_indirect_count,
				.drawIndexedIndirectCount = &null_draw_indirect_count,
			};

			return block;
		}

		const native_escape_api & native_escape_block() AZO_NOEXCEPT
		{
			static const native_escape_api block
			{
				.beginNativeMutation = &null_begin_native_mutation,
				.endNativeMutation	 = &noop_command<record_scope::eAnywhere>,
			};

			return block;
		}

		const swapchain_api & swapchain_block() AZO_NOEXCEPT
		{
			static const swapchain_api block
			{
				.acquireNextImage			 = &null_acquire,
				.present					 = &null_present,
				.getBackBuffer				 = &null_swapchain_back_buffer,
				.getBackBufferView			 = &null_swapchain_back_buffer_view,
				.getPerImagePresentSemaphore = &null_swapchain_present_semaphore,
				.getFormat					 = &null_swapchain_format,
				.getPresentMode				 = &null_swapchain_present_mode,
				.getImageCount				 = &null_swapchain_image_count,
				.getWidth					 = &null_swapchain_extent,
				.getHeight					 = &null_swapchain_extent,
				.resize						 = &noop_void,
				.setPresentMode				 = &noop_void,
				.supportsReadback			 = &null_swapchain_supports_readback,
			};

			return block;
		}

		const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT
		{
			static const descriptor_arena_api block
			{
				.allocate = &null_arena_allocate,
				.reset	  = &null_arena_reset,
			};

			return block;
		}

	} // namespace

	rhi::result<void> register_null_backend(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName		   = null_api::CanonicalName;
		info.info.displayName		   = null_api::DisplayName;
		info.info.apiVersionMajor	   = 1;
		info.info.supportsSurfaces	   = true;
		info.info.supportsDebugMarkers = true;
		info.createInstance			   = &null_create_instance;

		return registry.Register<null_api>(info);
	}

	template <>
	rhi::result<unique_device> create_device<null_api>(const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		rhi::error error{};

		null::null_device * device = make_owned_device(nullptr, desc, &error);
		if (device == nullptr)
		{
			return error;
		}

		void * deviceImpl		   = device;
		backend_block_set * blocks = detail_rhi::resolve_device_blocks(deviceImpl, desc, &error);
		if (blocks == nullptr)
		{
			detail_rhi::release_undrivable_device(deviceImpl);
			return error;
		}

		return detail_rhi::facade_builder::make_unique_device(deviceImpl, blocks);
	}

} // namespace azo::rhi

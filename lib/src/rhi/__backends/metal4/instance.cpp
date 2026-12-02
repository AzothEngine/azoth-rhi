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

#include "azoth/rhi/backend/blocks/instance.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/device_config.hpp"
#include "azoth/rhi/native/metal_config.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/vector.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSArray.hpp>
#include <Foundation/NSError.hpp>
#include <Foundation/NSProcessInfo.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTL4CommandQueue.hpp>
#include <Metal/MTL4Compiler.hpp>
#include <Metal/MTL4Counters.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLResidencySet.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace azo::rhi::metal4
{
	graphics_api_id metal4_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return metal4_api::Id;
	}

	bool metal4_enumerate_adapters([[maybe_unused]] void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.enumerateAdapters");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "adapter count output pointer is null");
		}

		*out = 0;

		NS::SharedPtr<NS::Array> all = NS::TransferPtr(MTL::CopyAllDevices());
		const std::uint32_t present	 = (all.get() != nullptr) ? static_cast<std::uint32_t>(all->count()) : 0;

		std::uint32_t usable = 0;
		for (std::uint32_t i = 0; i < present; ++i)
		{
			auto * device = all->object<MTL::Device>(i);
			if (!adapter_has_metal4(device))
			{
				continue;
			}

			const std::uint32_t slot = usable;
			++usable;

			if (slot >= adapters.size())
			{
				continue;
			}

			azo::rhi::detail_rhi::at(adapters, slot) = adapter_info{
				.type					   = device->hasUnifiedMemory() ? adapter_type::eIntegrated : adapter_type::eDiscrete,
				.apiId					   = metal4_api::Id,
				.adapterIndex			   = i,
				.dedicatedVideoMemoryBytes = device->recommendedMaxWorkingSetSize(),
				.unifiedMemoryArchitecture = device->hasUnifiedMemory(),
				.name					   = nullptr,
			};
		}

		*out = usable;

		return succeed(error);
	}

	void populate_caps(metal4_device * device)
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.populateCaps");
		MTL::Device * mtl		 = device->device.get();
		const bool unifiedMemory = mtl->hasUnifiedMemory();

		device->adapterName.clear();
		if (const NS::String * name = mtl->name(); name != nullptr && name->utf8String() != nullptr)
		{
			device->adapterName = name->utf8String();
		}

		NS::ProcessInfo * processInfo		 = NS::ProcessInfo::processInfo();
		const NS::OperatingSystemVersion osv = processInfo->operatingSystemVersion();
		device->driverVersion.clear();
		std::format_to(std::back_inserter(device->driverVersion), "{}.{}", osv.majorVersion, osv.minorVersion);
		device->driverInfo.clear();
		if (const NS::String * s = processInfo->operatingSystemVersionString(); s != nullptr && s->utf8String() != nullptr)
		{
			device->driverInfo = s->utf8String();
		}

		device->adapter = adapter_info{
			.type					   = unifiedMemory ? adapter_type::eIntegrated : adapter_type::eDiscrete,
			.apiId					   = metal4_api::Id,
			.adapterIndex			   = 0,
			.dedicatedVideoMemoryBytes = mtl->recommendedMaxWorkingSetSize(),
			.unifiedMemoryArchitecture = unifiedMemory,
			.name					   = device->adapterName.empty() ? nullptr : device->adapterName.c_str(),
			.driverVersion			   = device->driverVersion.empty() ? nullptr : device->driverVersion.c_str(),
			.driverInfo				   = device->driverInfo.empty() ? nullptr : device->driverInfo.c_str(),
		};

		device_caps caps{};
		caps.apiId		= metal4_api::Id;
		caps.apiVersion = api_version{
			.major = 4,
			.minor = 0,
		};
		const bool apple3 = mtl->supportsFamily(MTL::GPUFamilyApple3);
		const bool apple5 = mtl->supportsFamily(MTL::GPUFamilyApple5);
		const bool apple7 = mtl->supportsFamily(MTL::GPUFamilyApple7);
		const bool mac2	  = mtl->supportsFamily(MTL::GPUFamilyMac2);

		caps.supportsTimelineSync = apple7 || mac2;

		const MTL::ArgumentBuffersTier argumentTier = mtl->argumentBuffersSupport();
		caps.bindingTier							= argumentTier >= MTL::ArgumentBuffersTier2 ? binding_tier::eUnbounded : binding_tier::eDynamicIndexing;
		caps.shaderBinaryFormat						= shader_binary_format::eBackendNative;
		caps.supportsShaderSource					= true;

		caps.supportsUpdateAfterBind		   = caps.bindingTier >= binding_tier::eDynamicIndexing;
		caps.supportsPartiallyBoundDescriptors = caps.bindingTier >= binding_tier::eDynamicIndexing;

		caps.maxSamplerDescriptors = static_cast<std::uint32_t>(mtl->maxArgumentBufferSamplerCount());

		caps.maxDescriptorSets = caps.bindingTier >= binding_tier::eUnbounded ? MetalMaxBufferArguments - 1 : 1;

		caps.maxDescriptorsPerSet = std::min({ MetalMaxBufferArguments, MetalMaxTextureArguments, MetalMaxSamplerArguments });

		caps.maxBindlessSampledTextures = 0;
		caps.maxBindlessStorageBuffers	= 0;

		caps.supportsAnisotropy		  = true;
		caps.supportsIndependentBlend = true;

		caps.supportsTextureViewSwizzle	  = true;
		caps.supportsCubeArrays			  = true;
		caps.supportsShaderDrawParameters = true;

		caps.supportsShaderFloat16 = true;

		caps.supportsScalarBlockLayout = true;

		caps.supportsDrawIndirectFirstInstance = true;
		caps.supportsDynamicBufferOffsets	   = true;

		const auto timestampDesc = NS::TransferPtr(MTL4::CounterHeapDescriptor::alloc()->init());
		timestampDesc->setType(MTL4::CounterHeapTypeTimestamp);
		timestampDesc->setCount(1);
		const auto timestampHeap	  = NS::TransferPtr(mtl->newCounterHeap(timestampDesc.get(), nullptr));
		const bool canWriteTimestamps = timestampHeap.get() != nullptr;

		caps.supportsTimestampQueries = canWriteTimestamps;

		caps.supportsTimestampWritesInScope = canWriteTimestamps;

		// Encoder samples and command buffer samples are not ordered against each other.
		caps.supportsOrderedTimestamps = false;

		MTL::Timestamp probedCpu = 0;
		MTL::Timestamp probedGpu = 0;
		mtl->sampleTimestamps(&probedCpu, &probedGpu);
		caps.supportsTimestampCalibration = canWriteTimestamps && (probedCpu != 0 || probedGpu != 0);

		caps.supportsRayTracing = false;

		caps.maxColorAttachments = 8;
		caps.maxRenderTargets	 = caps.maxColorAttachments;
		caps.maxVertexBindings	 = 31;
		caps.maxVertexAttributes = 31;
		caps.maxViewports		 = apple5 || mac2 ? 16 : 1;

		const bool bigTextures	   = apple3 || mac2;
		caps.maxTextureDimension1D = bigTextures ? 16384 : 8192;
		caps.maxTextureDimension2D = bigTextures ? 16384 : 8192;
		caps.maxTextureDimension3D = 2048;
		caps.maxTextureArrayLayers = 2048;
		caps.maxPushConstantBytes  = 4096;

		caps.minUniformBufferOffsetAlignment	= 32;
		caps.minStorageBufferOffsetAlignment	= 32;
		caps.minTexelBufferOffsetAlignment		= 16;
		caps.optimalBufferCopyOffsetAlignment	= 16;
		caps.optimalBufferCopyRowPitchAlignment = std::max<std::uint64_t>(mtl->minimumLinearTextureAlignmentForPixelFormat(MTL::PixelFormatRGBA8Unorm), 256);

		caps.timestampPeriodNanoseconds = 1.0f;
		if (const std::uint64_t frequency = mtl->queryTimestampFrequency(); frequency != 0)
		{
			caps.timestampPeriodNanoseconds = 1'000'000'000.0f / static_cast<float>(frequency);
		}

		caps.timestampValidBits = 64;

		caps.sparseTileSizeBytes = 0;

		device->caps = caps;
	}

	bool adapter_has_metal4(MTL::Device * device) AZO_NOEXCEPT
	{
		return device != nullptr && device->supportsFamily(MTL::GPUFamilyMetal4);
	}

	namespace
	{
		[[nodiscard]] bool version_is_ours(const api_version requested, rhi::error & refusal) AZO_NOEXCEPT
		{
			if (requested.major != 0 && requested.major < 4)
			{
				refusal = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "this is the Metal 4 backend; ask for azoth.rhi.metal to get Metal 3",
				};

				return false;
			}

			return true;
		}

		[[nodiscard]] const char * no_metal4_family_message(MTL::Device * mtlDevice)
		{
			static constexpr const char * plain = "this adapter does not report the Metal 4 family";

			const NS::String * name = mtlDevice != nullptr ? mtlDevice->name() : nullptr;
			if (name == nullptr || name->utf8String() == nullptr)
			{
				return plain;
			}

			thread_local azo::string s_Message;
			s_Message.clear();
			s_Message.append(plain).append(": ").append(name->utf8String());

			return s_Message.c_str();
		}
	} // namespace

	[[nodiscard]] metal4_device * make_owned_device(metal4_instance * instance, const device_desc & desc, rhi::error & refusal)
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createDevice");
		NS::SharedPtr<MTL::Device> mtlDevice;

		if (desc.preferredAdapterIndex != InvalidIndex)
		{
			NS::SharedPtr<NS::Array> all = NS::TransferPtr(MTL::CopyAllDevices());
			if (all.get() != nullptr && desc.preferredAdapterIndex < static_cast<std::uint32_t>(all->count()))
			{
				mtlDevice = NS::RetainPtr(all->object<MTL::Device>(desc.preferredAdapterIndex));
			}
		}

		if (mtlDevice.get() == nullptr)
		{
			mtlDevice = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
		}

		if (mtlDevice.get() == nullptr)
		{
			refusal = rhi::error{
				.code	 = error_code::eNoCompatibleAdapter,
				.message = "this machine reports no Metal device",
			};

			return nullptr;
		}

		const auto config = native::find_device_config<metal4_api>(desc.backendConfigs);
		if (config.malformed)
		{
			refusal = rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "the Metal 4 configuration block declares a size or version this backend cannot read",
			};

			return nullptr;
		}

		if (!version_is_ours(config.block != nullptr ? config.block->generation : api_version{}, refusal))
		{
			return nullptr;
		}

		if (!adapter_has_metal4(mtlDevice.get()))
		{
			refusal = rhi::error{
				.code	 = error_code::eNoCompatibleAdapter,
				.message = no_metal4_family_message(mtlDevice.get()),
			};

			return nullptr;
		}

		auto device	   = std::make_unique<metal4_device>();
		device->object = publishing_object<published<core_device_api, &core_device_block>,
			published<present_api, &present_block>,
			published<placed_memory_api, &placed_memory_block>,
			published<ray_tracing_api, &ray_tracing_block>,
			published<query_api, &query_block>,
			published<residency_api, &residency_block>,
			published<deferred_release_api, &deferred_release_block>,
			published<resource_introspection_api, &resource_introspection_block>,
			published<adoption_api, &adoption_block>,
			published<external_sharing_api, &external_sharing_block>>();

		device->instanceWrapper = instance;
		device->validation		= desc.validation;
		device->debugLabels		= desc.enableDebugLabels;
		device->device			= std::move(mtlDevice);

		device->caps.deviceLocalMemoryIsHostVisible = device->device->hasUnifiedMemory();
		device->allowDeviceLocalMapping				= desc.allowDeviceLocalMapping && device->caps.deviceLocalMemoryIsHostVisible;

		const queue_plan plan = plan_queues(desc.queues);
		MTL::Device * mtl	  = device->device.get();
		const auto makeQueues = [mtl](azo::vector<NS::SharedPtr<MTL4::CommandQueue>> & out, std::uint32_t count) -> bool
		{
			for (std::uint32_t i = 0; i < count; ++i)
			{
				NS::SharedPtr<MTL4::CommandQueue> commandQueue = NS::TransferPtr(mtl->newMTL4CommandQueue());
				if (commandQueue.get() == nullptr)
				{
					return false;
				}

				out.push_back(std::move(commandQueue));
			}

			return true;
		};

		if (!makeQueues(device->graphicsQueues, plan.graphicsCount) || !makeQueues(device->computeQueues, plan.computeCount) ||
			!makeQueues(device->copyQueues, plan.copyCount))
		{
			refusal = rhi::error{
				.code	 = error_code::eNativeApiError,
				.message = "this adapter reports the Metal 4 family but would not make a Metal 4 command queue",
			};

			return nullptr;
		}

		device->drainEvent = NS::TransferPtr(mtl->newSharedEvent());
		if (device->drainEvent.get() == nullptr)
		{
			refusal = rhi::error{
				.code	 = error_code::eNativeApiError,
				.message = "this adapter would not make the shared event the device drains on",
			};

			return nullptr;
		}

		{
			const NS::SharedPtr<MTL::ResidencySetDescriptor> residencyDesc = NS::TransferPtr(MTL::ResidencySetDescriptor::alloc()->init());
			for (NS::SharedPtr<MTL::ResidencySet> & set : device->residencySets)
			{
				NS::Error * residencyError = nullptr;
				MTL::ResidencySet * made   = mtl->newResidencySet(residencyDesc.get(), &residencyError);
				if (made == nullptr)
				{
					refusal = rhi::error{
						.code	 = error_code::eNativeApiError,
						.message = "this adapter would not make a residency set",
					};

					return nullptr;
				}

				set = NS::TransferPtr(made);
				for (const queue_type type : { queue_type::eGraphics, queue_type::eCompute, queue_type::eCopy })
				{
					if (MTL4::CommandQueue * queue = device->command_queue_for(type); queue != nullptr)
					{
						queue->addResidencySet(set.get());
					}
				}
			}

			const NS::SharedPtr<MTL4::CompilerDescriptor> compilerDesc = NS::TransferPtr(MTL4::CompilerDescriptor::alloc()->init());

			NS::Error * compilerError = nullptr;
			MTL4::Compiler * compiler = mtl->newCompiler(compilerDesc.get(), &compilerError);
			if (compiler == nullptr)
			{
				refusal = rhi::error{
					.code	 = error_code::eNativeApiError,
					.message = "this adapter would not make the Metal 4 compiler the backend builds pipelines with",
				};

				return nullptr;
			}

			device->compiler = NS::TransferPtr(compiler);
		}

		if (!device->retireClock.create(mtl))
		{
			refusal = rhi::error{
				.code	 = error_code::eNativeApiError,
				.message = "this adapter would not make the shared events its deferred destroys wait on",
			};

			return nullptr;
		}

		for (std::size_t kind = 0; kind < device->residencySets.size(); ++kind)
		{
			device->ledger_for(detail_rhi::at(metal4_device::ResidentTypes, kind)).bind(detail_rhi::at(device->residencySets, kind).get());
		}

		populate_caps(device.get());

		const auto queueCount = [&device](const queue_type type) -> std::uint32_t
		{
			return static_cast<std::uint32_t>(device->queues_for_type(type).size());
		};

		device->caps.graphicsQueueCount		   = queueCount(queue_type::eGraphics);
		device->caps.computeQueueCount		   = queueCount(queue_type::eCompute);
		device->caps.copyQueueCount			   = queueCount(queue_type::eCopy);
		device->caps.hasDedicatedComputeQueue  = device->caps.computeQueueCount != 0;
		device->caps.hasDedicatedTransferQueue = device->caps.copyQueueCount != 0;

		// Per-list MTL4 allocators impose no command queue capacity limit.
		device->caps.maxOpenCommandListsPerQueue = UnlimitedOpenCommandLists;

		// Metal 4 reuses a submitted command buffer by starting a new recording.
		// https://developer.apple.com/documentation/metal/understanding-the-metal-4-core-api#Command-buffers
		device->caps.supportsCommandListResubmit = false;

		metal4_device * raw			 = device.get();
		metal4_backend_owner & owner = backend_owner();

		std::uint32_t deviceTag = 0;
		if (!detail_rhi::acquire_device_tag(deviceTag))
		{
			refusal = rhi::error{
				.code	 = error_code::eOutOfHostMemory,
				.message = "no device tag is available, too many devices are alive at once",
			};

			return nullptr;
		}

		raw->deviceTag = deviceTag;
		raw->tracked.rebind(deviceTag);
		raw->buffers.rebind(deviceTag);
		raw->textures.rebind(deviceTag);
		raw->textureViews.rebind(deviceTag);
		raw->samplers.rebind(deviceTag);
		raw->heaps.rebind(deviceTag);
		raw->timelines.rebind(deviceTag);
		raw->binarySemaphores.rebind(deviceTag);
		raw->graphicsPipelines.rebind(deviceTag);
		raw->computePipelines.rebind(deviceTag);
		raw->descriptorSets.rebind(deviceTag);

		owner.devices.push_back(std::move(device));

		return raw;
	}

	[[nodiscard]] metal4_instance * make_owned_instance()
	{
		std::unique_ptr<metal4_instance> instance{ new (std::nothrow) metal4_instance() };
		if (instance == nullptr)
		{
			return nullptr;
		}

		instance->object = publishing_object<published<instance_api, &instance_block>, published<external_capability_api, &external_capability_block>>();

		metal4_instance * raw		 = instance.get();
		metal4_backend_owner & owner = backend_owner();
		if (!detail_rhi::try_push_back(owner.instances, std::move(instance)))
		{
			return nullptr;
		}

		return raw;
	}

	void metal4_destroy_device(void * impl) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.destroyDevice");
		metal4_backend_owner & owner = backend_owner();

		metal4_instance * owningInstance = nullptr;
		std::uint32_t releasedTag		 = 0;
		for (const std::unique_ptr<metal4_device> & device : owner.devices)
		{
			if (device.get() == impl)
			{
				owningInstance = device->instanceWrapper;
				releasedTag	   = device->deviceTag;
				break;
			}
		}

		azo::erase_if(owner.devices,
			[impl](const std::unique_ptr<metal4_device> & device)
			{
				return device.get() == impl;
			});
		detail_rhi::release_device_tag(releasedTag);

		if (owningInstance != nullptr)
		{
			bool stillUsed = false;
			for (const std::unique_ptr<metal4_device> & device : owner.devices)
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
					[owningInstance](const std::unique_ptr<metal4_instance> & instance)
					{
						return instance.get() == owningInstance;
					});
			}
		}
	}

	void metal4_destroy_instance(void * impl) AZO_NOEXCEPT
	{
		metal4_backend_owner & owner = backend_owner();
		azo::erase_if(owner.instances,
			[impl](const std::unique_ptr<metal4_instance> & instance)
			{
				return instance.get() == impl;
			});
	}

	bool metal4_query_external_handle_support(
		[[maybe_unused]] void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.queryExternalHandleSupport");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external handle support needs somewhere to write the result");
		}

		*out = {};

		NS::SharedPtr<NS::Array> all = NS::TransferPtr(MTL::CopyAllDevices());
		const std::uint32_t count	 = (all.get() != nullptr) ? static_cast<std::uint32_t>(all->count()) : 0;
		if (desc.adapterIndex >= count)
		{
			return fail(error, error_code::eInvalidArgument, "external handle support asked about an adapter index this instance does not have");
		}

		switch (desc.kind)
		{
		case external_object_kind::eTexture:
			if (desc.handleType == external_handle_type::eMtlSharedTexture && desc.format != format::eUndefined)
			{
				out->exportable		 = true;
				out->importable		 = true;
				out->compatibleTypes = external_handle_type::eMtlSharedTexture;
			}

			break;

		case external_object_kind::eTimeline:
		case external_object_kind::eBinarySemaphore:
			if (desc.handleType == external_handle_type::eMtlSharedEvent)
			{
				out->exportable		 = true;
				out->importable		 = true;
				out->compatibleTypes = external_handle_type::eMtlSharedEvent;
			}

			break;

		case external_object_kind::eBuffer:
		case external_object_kind::eHeap:	break;
		}

		return succeed(error);
	}

	void * metal4_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		rhi::error refusal{};
		metal4_device * device = make_owned_device(static_cast<metal4_instance *>(impl), desc, refusal);
		if (device == nullptr)
		{
			return refusal.code != error_code::eOk ? fail_value<void *>(error, refusal.code, refusal.message)
												   : fail_value<void *>(error, error_code::eNativeApiError, "no Metal device available");
		}

		return return_value(static_cast<void *>(device), error);
	}

	void * metal4_create_instance([[maybe_unused]] const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createInstance");
		metal4_instance * instance = make_owned_instance();
		if (instance == nullptr)
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "Metal instance creation failed");
		}

		return return_value(static_cast<void *>(instance), error);
	}

} // namespace azo::rhi::metal4

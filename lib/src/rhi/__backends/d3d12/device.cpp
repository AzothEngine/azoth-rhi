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

#ifdef _WIN32

	#include "azoth/base/pp/discard.hpp"
	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/rhi/native/d3d12_config.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/core/stl/scope_exit.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <iostream>
	#include <memory>

namespace azo::rhi::d3d12
{
	void report_backend_message(const validation_message_callback onMessage, void * userData, const validation_message_severity severity, const char * source,
		const char * message) AZO_NOEXCEPT
	{
		if (message == nullptr)
		{
			return;
		}

		if (onMessage != nullptr)
		{
			onMessage(severity, message, userData);
			return;
		}

		std::cerr << '[' << source << "] " << message << '\n';
	}

	const void * d3d12_queue_query_interface(void * object, const interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
	{
		const auto * queue = static_cast<const d3d12_queue *>(object);

		if (id == interface_traits<sparse_api>::Id && queue->owner->caps.sparseTier == sparse_tier::eNone)
		{
			return nullptr;
		}

		return query_published<published<queue_api, &queue_block>, published<sparse_api, &sparse_block>>(object, id, minVersion);
	}

	const backend_object * queue_object() AZO_NOEXCEPT
	{
		static constexpr backend_object object{ .queryInterface = &d3d12_queue_query_interface };

		return &object;
	}

	[[nodiscard]] adapter_type classify_adapter(const DXGI_ADAPTER_DESC3 & desc, bool unifiedMemory) AZO_NOEXCEPT
	{
		if ((desc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE) != 0)
		{
			return adapter_type::eCpu;
		}

		return unifiedMemory ? adapter_type::eIntegrated : adapter_type::eDiscrete;
	}

	void fill_adapter_info(adapter_info & info, const DXGI_ADAPTER_DESC3 & desc, std::uint32_t index, bool unifiedMemory) AZO_NOEXCEPT
	{
		info.type						= classify_adapter(desc, unifiedMemory);
		info.apiId						= d3d12_api::Id;
		info.adapterIndex				= index;
		info.vendorId					= desc.VendorId;
		info.deviceId					= desc.DeviceId;
		info.dedicatedVideoMemoryBytes	= desc.DedicatedVideoMemory;
		info.dedicatedSystemMemoryBytes = desc.DedicatedSystemMemory;
		info.sharedSystemMemoryBytes	= desc.SharedSystemMemory;
		info.unifiedMemoryArchitecture	= unifiedMemory;
		info.linkedAdapter				= false;

		info.deviceLUID		 = std::bit_cast<azo::array<std::uint8_t, sizeof(LUID)>>(desc.AdapterLuid);
		info.deviceLUIDValid = true;
	}

	[[nodiscard]] bool device_has_enhanced_barriers(ID3D12Device * device) AZO_NOEXCEPT
	{
		D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12{};

		return SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options12, sizeof(options12))) &&
			   options12.EnhancedBarriersSupported != FALSE;
	}

	[[nodiscard]] bool adapter_has_d3d12(IDXGIAdapter4 * adapter) AZO_NOEXCEPT
	{
		ComPtr<ID3D12Device> device;
		if (FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device))))
		{
			return false;
		}

		return device_has_enhanced_barriers(device.Get());
	}

	[[nodiscard]] std::uint32_t present_adapter_count(d3d12_instance * instance) AZO_NOEXCEPT
	{
		UINT present = 0;
		for (;; ++present)
		{
			ComPtr<IDXGIAdapter4> adapter;
			if (FAILED(instance->factory->EnumAdapterByGpuPreference(present, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))))
			{
				break;
			}
		}

		return present;
	}

	[[nodiscard]] d3d12_driver_version query_driver_version(IDXGIAdapter * adapter) AZO_NOEXCEPT
	{
		LARGE_INTEGER umd{};
		if (adapter == nullptr || FAILED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd)))
		{
			return {};
		}

		const std::uint64_t raw = static_cast<std::uint64_t>(umd.QuadPart);

		return { format_d3d12_driver_version(raw), raw };
	}

	void negotiate_caps(d3d12_device & dev, D3D_FEATURE_LEVEL level) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.negotiateCaps");
		device_caps & caps = dev.caps;
		caps.apiId		   = d3d12_api::Id;
		caps.apiVersion	   = feature_level_to_api_version(level);

		ID3D12Device * device = dev.device.Get();

		D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
		device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options));

		D3D12_FEATURE_DATA_ARCHITECTURE1 arch{};
		arch.NodeIndex = 0;
		device->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &arch, sizeof(arch));

		D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12{};
		const bool haveOptions12 = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options12, sizeof(options12)));

		D3D12_FEATURE_DATA_D3D12_OPTIONS2 options2{};
		const bool haveOptions2 = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS2, &options2, sizeof(options2)));

		D3D12_FEATURE_DATA_D3D12_OPTIONS4 options4{};
		const bool haveOptions4 = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS4, &options4, sizeof(options4)));

		caps.supportsTimelineSync			= true;
		caps.supportsTimestampQueries		= true;
		caps.supportsTimestampWritesInScope = true;

		// Timestamps on the same command list are reliably comparable.
		// https://learn.microsoft.com/en-us/windows/win32/direct3d12/queries
		caps.supportsOrderedTimestamps = true;
		caps.supportsAnisotropy		   = true;
		caps.supportsRootDescriptors   = false;

		caps.bindingTier					   = binding_tier_from_resource_binding_tier(options.ResourceBindingTier);
		caps.shaderBinaryFormat				   = shader_binary_format::eDxil;
		caps.supportsPartiallyBoundDescriptors = caps.bindingTier >= binding_tier::eDynamicIndexing;
		caps.supportsUpdateAfterBind		   = caps.bindingTier >= binding_tier::eDynamicIndexing;

		if (caps.bindingTier >= binding_tier::eUnbounded)
		{
			caps.maxBindlessSampledTextures = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
			caps.maxBindlessStorageBuffers	= D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
		}

		if (caps.bindingTier >= binding_tier::eUnbounded)
		{
			caps.maxSamplerDescriptors = D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE;
		}

		caps.maxDescriptorSets = D3D12_MAX_ROOT_COST / 2;

		caps.maxDescriptorsPerSet = D3D12GlobalResourceCapacity;

		caps.minTexelBufferOffsetAlignment = D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT;

		caps.conservativeRasterTier	   = conservative_raster_tier_from(options.ConservativeRasterizationTier);
		caps.supportsEnhancedBarriers  = haveOptions12 && options12.EnhancedBarriersSupported != FALSE;
		caps.supportsDepthBounds	   = haveOptions2 && options2.DepthBoundsTestSupported != FALSE;
		caps.supportsShaderFloat16	   = haveOptions4 && options4.Native16BitShaderOpsSupported != FALSE;
		caps.supportsScalarBlockLayout = true;

		caps.sparseTier			 = sparse_tier_from_tiled_resources_tier(options.TiledResourcesTier);
		caps.sparseTileSizeBytes = caps.sparseTier > sparse_tier::eNone ? D3D12TileSizeBytes : 0;

		caps.supportsIndependentBlend		   = true;
		caps.supportsTextureViewSwizzle		   = true;
		caps.supportsCubeArrays				   = true;
		caps.supportsSamplerLodBias			   = true;
		caps.minSamplerLodBias				   = D3D12_MIP_LOD_BIAS_MIN;
		caps.maxSamplerLodBias				   = D3D12_MIP_LOD_BIAS_MAX;
		caps.supportsMultiPlanarFormats		   = true;
		caps.supportsIndirectCount			   = true;
		caps.supportsMultiDrawIndirect		   = true;
		caps.supportsDrawIndirectFirstInstance = true;
		caps.supportsShaderDrawParameters	   = true;
		caps.supportsPipelineStatisticsQueries = true;
		caps.supportsTimestampCalibration	   = true;

		caps.maxColorAttachments   = D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT;
		caps.maxRenderTargets	   = D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT;
		caps.maxVertexBindings	   = D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
		caps.maxVertexAttributes   = D3D12_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT;
		caps.maxViewports		   = D3D12_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
		caps.maxTextureDimension1D = D3D12_REQ_TEXTURE1D_U_DIMENSION;
		caps.maxTextureDimension2D = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
		caps.maxTextureDimension3D = D3D12_REQ_TEXTURE3D_U_V_OR_W_DIMENSION;
		caps.maxTextureArrayLayers = D3D12_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION;
		caps.maxPushConstantBytes  = D3D12_MAX_ROOT_COST * sizeof(std::uint32_t);

		caps.minUniformBufferOffsetAlignment	= D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
		caps.minStorageBufferOffsetAlignment	= D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT;
		caps.optimalBufferCopyOffsetAlignment	= D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
		caps.optimalBufferCopyRowPitchAlignment = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;

		caps.timestampValidBits			   = 64;
		UINT64 frequency				   = 0;
		ID3D12CommandQueue * graphicsQueue = dev.graphicsQueues.empty() ? nullptr : dev.graphicsQueues.front().queue.Get();
		if (graphicsQueue != nullptr && SUCCEEDED(graphicsQueue->GetTimestampFrequency(&frequency)) && frequency != 0)
		{
			caps.timestampPeriodNanoseconds = 1.0e9f / static_cast<float>(frequency);
		}

		caps.supportsMultiAdapter = false;
	}

	void destroy_device_object(d3d12_device * device) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyDevice");
		if (device == nullptr)
		{
			return;
		}

		d3d12_backend_owner & owner = d3d12::owner();

		d3d12_instance * owningInstance = nullptr;
		bool found						= false;
		bool stalled					= false;
		for (auto it = owner.devices.begin(); it != owner.devices.end(); ++it)
		{
			if (it->get() == device)
			{
				owningInstance = (*it)->instanceWrapper;
				stalled		   = !(*it)->drain_queues();

				const std::uint32_t releasedTag = (*it)->deviceTag;

				if (stalled)
				{
					// Leak the record and what it owns when draining fails. The GPU may still use it.
					(*it)->report_teardown_stall();
					AZO_DISCARD(it->release());
				}

				owner.devices.erase(it);

				if (!stalled)
				{
					detail_rhi::release_device_tag(releasedTag);
				}

				found = true;
				break;
			}
		}

		if (!found)
		{
			return;
		}

		if (owningInstance == nullptr)
		{
			return;
		}

		for (const std::unique_ptr<d3d12_device> & remaining : owner.devices)
		{
			if (remaining->instanceWrapper == owningInstance)
			{
				return;
			}
		}

		if (stalled)
		{
			for (std::unique_ptr<d3d12_instance> & instance : owner.instances)
			{
				if (instance.get() == owningInstance)
				{
					AZO_DISCARD(instance.release());
					break;
				}
			}

			azo::erase_if(owner.instances,
				[](const std::unique_ptr<d3d12_instance> & instance)
				{
					return instance == nullptr;
				});

			return;
		}

		azo::erase_if(owner.instances,
			[owningInstance](const std::unique_ptr<d3d12_instance> & instance)
			{
				return instance.get() == owningInstance;
			});
	}

	graphics_api_id d3d12_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return d3d12_api::Id;
	}

	std::string_view d3d12_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return d3d12_api::DisplayName;
	}

	const device_caps & d3d12_device_caps(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_device *>(impl)->caps;
	}

	const adapter_info & d3d12_device_adapter_info(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_device *>(impl)->adapterInfo;
	}

	validation_message_counts d3d12_device_validation_message_counts(void * impl) AZO_NOEXCEPT
	{
		const auto * device = static_cast<d3d12_device *>(impl);

		return validation_message_counts{
			.errors	  = device->validationErrors.load(std::memory_order_relaxed),
			.warnings = device->validationWarnings.load(std::memory_order_relaxed),
		};
	}

	format_support d3d12_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.formatSupport");
		format_support support{ .format = format };
		const DXGI_FORMAT dxgi = map_format(format);
		if (dxgi == DXGI_FORMAT_UNKNOWN)
		{
			return support;
		}

		auto * device = static_cast<d3d12_device *>(impl);
		D3D12_FEATURE_DATA_FORMAT_SUPPORT query
		{
			.Format	  = dxgi,
			.Support1 = D3D12_FORMAT_SUPPORT1_NONE,
			.Support2 = D3D12_FORMAT_SUPPORT2_NONE,
		};

		if (FAILED(device->device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &query, sizeof(query))))
		{
			return support;
		}

		const auto has = [&](D3D12_FORMAT_SUPPORT1 bit) AZO_NOEXCEPT
		{
			return (query.Support1 & bit) != 0;
		};

		support.sampled				   = has(D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE) || has(D3D12_FORMAT_SUPPORT1_SHADER_LOAD);
		support.storage				   = has(D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW);
		support.colorAttachment		   = has(D3D12_FORMAT_SUPPORT1_RENDER_TARGET);
		support.depthStencilAttachment = has(D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL);
		support.linearFiltering		   = has(D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
		support.blendable			   = has(D3D12_FORMAT_SUPPORT1_BLENDABLE);
		const bool usableResource	   = has(D3D12_FORMAT_SUPPORT1_TEXTURE1D) || has(D3D12_FORMAT_SUPPORT1_TEXTURE2D) || has(D3D12_FORMAT_SUPPORT1_TEXTURE3D) ||
										 has(D3D12_FORMAT_SUPPORT1_TEXTURECUBE) || has(D3D12_FORMAT_SUPPORT1_BUFFER);
		support.copySrc				   = usableResource;
		support.copyDst				   = usableResource;

		return support;
	}

	void * d3d12_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device					= static_cast<d3d12_device *>(impl);
		azo::vector<d3d12_queue> & pool = device->queues_for_type(type);
		if (index >= pool.size())
		{
			fail(error, error_code::eInvalidArgument, "queue index is out of range for the requested queue type");
			return nullptr;
		}

		succeed(error);

		return &pool[index];
	}

	void d3d12_destroy_device(void * impl) AZO_NOEXCEPT
	{
		destroy_device_object(static_cast<d3d12_device *>(impl));
	}

	queue_type d3d12_queue_type(void * impl) AZO_NOEXCEPT
	{
		return static_cast<d3d12_queue *>(impl)->type;
	}

	graphics_api_id d3d12_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return d3d12_api::Id;
	}

	bool d3d12_query_external_handle_support(void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.queryExternalHandleSupport");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external handle support needs somewhere to write the result");
		}

		*out			= {};
		auto * instance = static_cast<d3d12_instance *>(impl);

		if (desc.adapterIndex >= present_adapter_count(instance))
		{
			return fail(error, error_code::eInvalidArgument, "external handle support asked about an adapter index this instance does not have");
		}

		switch (desc.kind)
		{
		case external_object_kind::eHeap:
			if (desc.handleType == external_handle_type::eOpaqueWin32 || desc.handleType == external_handle_type::eD3D12Heap)
			{
				out->exportable		 = true;
				out->importable		 = true;
				out->compatibleTypes = flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Heap;
			}

			break;

		case external_object_kind::eBuffer:
		case external_object_kind::eTexture:
			if (desc.handleType == external_handle_type::eOpaqueWin32 || desc.handleType == external_handle_type::eD3D12Resource)
			{
				out->exportable		 = true;
				out->importable		 = true;
				out->compatibleTypes = flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Resource;
			}

			break;

		case external_object_kind::eTimeline:
		case external_object_kind::eBinarySemaphore:
			if (desc.handleType == external_handle_type::eOpaqueWin32 || desc.handleType == external_handle_type::eD3D12Fence)
			{
				out->exportable		 = true;
				out->importable		 = true;
				out->compatibleTypes = flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Fence;
			}

			break;
		}

		return succeed(error);
	}

	bool d3d12_enumerate_adapters(void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.enumerateAdapters");
		auto * instance = static_cast<d3d12_instance *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "adapter count output is null");
		}

		*out = 0;

		instance->adapterNames.clear();
		instance->driverVersions.clear();
		azo::vector<DXGI_ADAPTER_DESC3> descs;
		azo::vector<std::uint64_t> driverRaws;
		azo::vector<std::uint32_t> dxgiIndices;
		for (UINT i = 0;; ++i)
		{
			ComPtr<IDXGIAdapter4> adapter;
			if (FAILED(instance->factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))))
			{
				break;
			}

			DXGI_ADAPTER_DESC3 desc{};
			if (FAILED(adapter->GetDesc3(&desc)))
			{
				continue;
			}

			if (!adapter_has_d3d12(adapter.Get()))
			{
				continue;
			}

			descs.push_back(desc);
			dxgiIndices.push_back(i);
			instance->adapterNames.push_back(narrow_adapter_name(desc.Description));
			const d3d12_driver_version dv = query_driver_version(adapter.Get());
			instance->driverVersions.push_back(dv.text);
			driverRaws.push_back(dv.raw);
		}

		*out = static_cast<std::uint32_t>(descs.size());

		const std::size_t count = std::min<std::size_t>(adapters.size(), descs.size());
		for (std::size_t i = 0; i < count; ++i)
		{
			fill_adapter_info(adapters[i], descs[i], dxgiIndices[i], false);
			adapters[i].name			 = instance->adapterNames[i].c_str();
			adapters[i].driverVersionRaw = driverRaws[i];
			adapters[i].driverVersion	 = instance->driverVersions[i].empty() ? nullptr : instance->driverVersions[i].c_str();
		}

		return succeed(error);
	}

	void * d3d12_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT;

	[[nodiscard]] std::unique_ptr<d3d12_instance> build_instance(const instance_desc & desc, rhi::error * error)
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.buildInstance");
		auto instance			  = std::make_unique<d3d12_instance>();
		instance->object	= publishing_object<published<instance_api, &instance_block>, published<external_capability_api, &external_capability_block>>();
		instance->onMessage = desc.nativeValidation.onMessage;
		instance->messageUserData = desc.nativeValidation.messageUserData;

		UINT factoryFlags	 = 0;
		const bool wantDebug = desc.validation == validation_mode::eDeveloper || desc.validation == validation_mode::eCapture ||
							   desc.nativeValidation.apiValidation == native_validation_policy::eEnabled;
		if (wantDebug)
		{
			ComPtr<ID3D12Debug> debug;
			if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
			{
				debug->EnableDebugLayer();
				instance->debugLayer = true;
				factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;

				if (desc.nativeValidation.gpuBasedValidation == native_validation_policy::eEnabled)
				{
					ComPtr<ID3D12Debug1> debug1;
					if (SUCCEEDED(debug.As(&debug1)))
					{
						debug1->SetEnableGPUBasedValidation(TRUE);
					}
				}
			}
		}

		const HRESULT hr = CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&instance->factory));
		if (FAILED(hr))
		{
			fail_native(error, hr, "CreateDXGIFactory2 failed");
			return nullptr;
		}

		succeed(error);

		return instance;
	}

	[[nodiscard]] ComPtr<ID3D12CommandQueue> create_queue(ID3D12Device * device, D3D12_COMMAND_LIST_TYPE type, rhi::error * error)
	{
		D3D12_COMMAND_QUEUE_DESC queueDesc{};
		queueDesc.Type	= type;
		queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
		ComPtr<ID3D12CommandQueue> queue;
		const HRESULT hr = device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue));
		if (FAILED(hr))
		{
			fail_native(error, hr, "ID3D12Device::CreateCommandQueue failed");
			return nullptr;
		}

		return queue;
	}

	[[nodiscard]] d3d12_device * make_owned_device(
		d3d12_instance * instance, std::unique_ptr<d3d12_instance> ownedInstance, const device_desc & desc, rhi::error * error)
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createDevice");
		d3d12_backend_owner & owner = d3d12::owner();

		const auto config = native::find_device_config<d3d12_api>(desc.backendConfigs);
		if (config.malformed)
		{
			fail(error, error_code::eInvalidArgument, "the Direct3D 12 configuration block declares fewer bytes than this backend reads");
			return nullptr;
		}

		const D3D_FEATURE_LEVEL floor = api_version_to_floor(config.block != nullptr ? config.block->minimumFeatureLevel : api_version{});

		ComPtr<IDXGIAdapter4> chosenAdapter;
		ComPtr<ID3D12Device> chosenDevice;
		DXGI_ADAPTER_DESC3 chosenDesc{};
		std::uint32_t chosenIndex			   = 0;
		bool sawAdapterWithoutEnhancedBarriers = false;
		for (UINT i = 0;; ++i)
		{
			ComPtr<IDXGIAdapter4> adapter;
			if (FAILED(instance->factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))))
			{
				break;
			}

			DXGI_ADAPTER_DESC3 adapterDesc{};
			if (FAILED(adapter->GetDesc3(&adapterDesc)))
			{
				continue;
			}

			if ((adapterDesc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE) != 0 && !desc.allowSoftwareAdapter)
			{
				continue;
			}

			if (desc.preferredAdapterIndex != InvalidIndex && desc.preferredAdapterIndex != i)
			{
				continue;
			}

			ComPtr<ID3D12Device> device;
			if (FAILED(D3D12CreateDevice(adapter.Get(), floor, IID_PPV_ARGS(&device))))
			{
				continue;
			}

			if (!device_has_enhanced_barriers(device.Get()))
			{
				sawAdapterWithoutEnhancedBarriers = true;
				continue;
			}

			chosenAdapter = adapter;
			chosenDevice  = device;
			chosenDesc	  = adapterDesc;
			chosenIndex	  = i;
			break;
		}

		if (!chosenDevice)
		{
			if (sawAdapterWithoutEnhancedBarriers)
			{
				fail(error, error_code::eNoCompatibleAdapter, "no Direct3D 12 adapter supports enhanced barriers");
				return nullptr;
			}

			fail(error, error_code::eNoCompatibleAdapter, "no Direct3D 12 adapter satisfied the requested feature level");
			return nullptr;
		}

		auto dev			 = std::make_unique<d3d12_device>();
		dev->object			 = publishing_object<published<core_device_api, &core_device_block>,
			published<present_api, &present_block>,
			published<placed_memory_api, &placed_memory_block>,
			published<query_api, &query_block>,
			published<pipeline_cache_api, &pipeline_cache_block>,
			published<residency_api, &residency_block>,
			published<resource_introspection_api, &resource_introspection_block>,
			published<adoption_api, &adoption_block>,
			published<external_sharing_api, &external_sharing_block>>();
		dev->factory		 = instance->factory;
		dev->adapter		 = chosenAdapter;
		dev->device			 = chosenDevice;
		dev->validation		 = desc.validation;
		dev->debugNames		 = desc.enableDebugNames;
		dev->debugLabels	 = desc.enableDebugLabels;
		dev->onMessage		 = instance->onMessage;
		dev->messageUserData = instance->messageUserData;

		D3D12_FEATURE_DATA_D3D12_OPTIONS3 options3{};
		dev->copyQueueTimestamps = SUCCEEDED(chosenDevice->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options3, sizeof(options3))) &&
								   options3.CopyQueueTimestampQueriesSupported != FALSE;

		// https://github.com/microsoft/DirectX-Headers/blob/61c7718954ec73dbdd43c723240fe1a0452a3724/include/directx/d3d12sdklayers.h#L4081
	#ifdef __ID3D12InfoQueue1_INTERFACE_DEFINED__
		if (instance->debugLayer && SUCCEEDED(chosenDevice.As(&dev->infoQueue)))
		{
			const auto onMessage = [](D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID, LPCSTR description, void * context)
			{
				auto * counted = static_cast<d3d12_device *>(context);

				validation_message_severity classified{};
				if (severity == D3D12_MESSAGE_SEVERITY_CORRUPTION || severity == D3D12_MESSAGE_SEVERITY_ERROR)
				{
					counted->validationErrors.fetch_add(1, std::memory_order_relaxed);
					classified = validation_message_severity::eError;
				}
				else if (severity == D3D12_MESSAGE_SEVERITY_WARNING)
				{
					counted->validationWarnings.fetch_add(1, std::memory_order_relaxed);
					classified = validation_message_severity::eWarning;
				}
				else
				{
					return;
				}

				report_backend_message(counted->onMessage, counted->messageUserData, classified, "d3d12 validation", description);
			};

			if (SUCCEEDED(dev->infoQueue->RegisterMessageCallback(onMessage, D3D12_MESSAGE_CALLBACK_FLAG_NONE, dev.get(), &dev->infoQueueCookie)))
			{
				dev->caps.reportsValidationMessageCounts = true;
			}
			else
			{
				dev->infoQueue.Reset();
			}
		}
	#endif

		std::uint32_t deviceTag = 0;
		if (!detail_rhi::acquire_device_tag(deviceTag))
		{
			fail(error, error_code::eOutOfHostMemory, "no device tag is available, too many devices are alive at once");
			return nullptr;
		}

		dev->deviceTag = deviceTag;

		auto tagGuard = make_scope_exit(
			[deviceTag]() AZO_NOEXCEPT
			{
				detail_rhi::release_device_tag(deviceTag);
			});

		dev->bufferSlots.rebind(deviceTag);
		dev->textureSlots.rebind(deviceTag);
		dev->textureViewSlots.rebind(deviceTag);
		dev->samplerSlots.rebind(deviceTag);
		dev->heapSlots.rebind(deviceTag);
		dev->descriptorSetLayoutSlots.rebind(deviceTag);
		dev->pipelineLayoutSlots.rebind(deviceTag);
		dev->graphicsPipelineSlots.rebind(deviceTag);
		dev->computePipelineSlots.rebind(deviceTag);
		dev->pipelineCacheSlots.rebind(deviceTag);
		dev->queryPoolSlots.rebind(deviceTag);
		dev->timelineSlots.rebind(deviceTag);
		dev->binarySemaphoreSlots.rebind(deviceTag);
		dev->descriptorSetSlots.rebind(deviceTag);

		D3D_FEATURE_LEVEL achieved = floor;
		D3D12_FEATURE_DATA_FEATURE_LEVELS levels{};
		levels.NumFeatureLevels		   = static_cast<UINT>(ProbeLevels.size());
		levels.pFeatureLevelsRequested = ProbeLevels.data();
		if (SUCCEEDED(chosenDevice->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &levels, sizeof(levels))))
		{
			achieved = levels.MaxSupportedFeatureLevel;
		}

		const queue_plan plan = plan_queues(desc.queues);
		const auto makeQueues = [&](azo::vector<d3d12_queue> & out, queue_type type, D3D12_COMMAND_LIST_TYPE d3dType, std::uint32_t count) -> bool
		{
			for (std::uint32_t i = 0; i < count; ++i)
			{
				d3d12_queue queue
				{
					.object = queue_object(),
					.queue	= create_queue(chosenDevice.Get(), d3dType, error),
					.type	= type,
					.owner	= dev.get(),
				};

				if (!queue.queue)
				{
					return false;
				}

				chosenDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(queue.idleFence.GetAddressOf()));
				out.push_back(std::move(queue));
			}

			return true;
		};

		if (!makeQueues(dev->graphicsQueues, queue_type::eGraphics, D3D12_COMMAND_LIST_TYPE_DIRECT, plan.graphicsCount) ||
			!makeQueues(dev->computeQueues, queue_type::eCompute, D3D12_COMMAND_LIST_TYPE_COMPUTE, plan.computeCount) ||
			!makeQueues(dev->copyQueues, queue_type::eCopy, D3D12_COMMAND_LIST_TYPE_COPY, plan.copyCount))
		{
			return nullptr;
		}

		D3D12MA::ALLOCATOR_DESC allocatorDesc{};
		allocatorDesc.pDevice		  = chosenDevice.Get();
		allocatorDesc.pAdapter		  = chosenAdapter.Get();
		const HRESULT allocatorResult = D3D12MA::CreateAllocator(&allocatorDesc, dev->allocator.GetAddressOf());
		if (FAILED(allocatorResult))
		{
			fail_native(error, allocatorResult, "D3D12MA::CreateAllocator failed");
			return nullptr;
		}

		const HRESULT rtvResult = dev->rtvHeap.init(chosenDevice.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 256);
		if (FAILED(rtvResult))
		{
			fail_native(error, rtvResult, "failed to create the D3D12 RTV descriptor heap");
			return nullptr;
		}

		const HRESULT dsvResult = dev->dsvHeap.init(chosenDevice.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 64);
		if (FAILED(dsvResult))
		{
			fail_native(error, dsvResult, "failed to create the D3D12 DSV descriptor heap");
			return nullptr;
		}

		{
			const auto makeGlobalHeap = [&](D3D12_DESCRIPTOR_HEAP_TYPE type, std::uint32_t count, bool shaderVisible, ComPtr<ID3D12DescriptorHeap> & out)
			{
				D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
				heapDesc.Type			= type;
				heapDesc.NumDescriptors = count;
				heapDesc.Flags			= shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
				const HRESULT hr		= chosenDevice->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(out.GetAddressOf()));
				if (FAILED(hr))
				{
					fail_native(error, hr, "failed to create the shared D3D12 descriptor heaps");
					return false;
				}

				return true;
			};

			constexpr std::uint32_t globalResourceCapacity = D3D12GlobalResourceCapacity;
			constexpr std::uint32_t globalSamplerCapacity  = D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE;
			if (!makeGlobalHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, globalResourceCapacity, true, dev->globalResourceHeap) ||
				!makeGlobalHeap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, globalSamplerCapacity, true, dev->globalSamplerHeap) ||
				!makeGlobalHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, globalResourceCapacity, false, dev->globalResourceStaging) ||
				!makeGlobalHeap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, globalSamplerCapacity, false, dev->globalSamplerStaging))
			{
				return nullptr;
			}

			dev->globalResourceIncrement = chosenDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
			dev->globalSamplerIncrement	 = chosenDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
			dev->globalResourceCapacity	 = globalResourceCapacity;
			dev->globalSamplerCapacity	 = globalSamplerCapacity;
		}

		D3D12_FEATURE_DATA_ARCHITECTURE1 arch{};
		chosenDevice->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &arch, sizeof(arch));
		const bool unifiedMemory = arch.UMA != FALSE;

		dev->adapterName = narrow_adapter_name(chosenDesc.Description);
		fill_adapter_info(dev->adapterInfo, chosenDesc, chosenIndex, unifiedMemory);
		dev->adapterInfo.name			  = dev->adapterName.c_str();
		const d3d12_driver_version dv	  = query_driver_version(chosenAdapter.Get());
		dev->driverVersion				  = dv.text;
		dev->adapterInfo.driverVersionRaw = dv.raw;
		dev->adapterInfo.driverVersion	  = dev->driverVersion.empty() ? nullptr : dev->driverVersion.c_str();

		negotiate_caps(*dev, achieved);
		dev->caps.graphicsQueueCount		= static_cast<std::uint32_t>(dev->graphicsQueues.size());
		dev->caps.computeQueueCount			= static_cast<std::uint32_t>(dev->computeQueues.size());
		dev->caps.copyQueueCount			= static_cast<std::uint32_t>(dev->copyQueues.size());
		dev->caps.hasDedicatedComputeQueue	= !dev->computeQueues.empty();
		dev->caps.hasDedicatedTransferQueue = !dev->copyQueues.empty();

		// Allocator-backed lists have no queue capacity limit.
		dev->caps.maxOpenCommandListsPerQueue = UnlimitedOpenCommandLists;

		// A closed list can be resubmitted only after its last execution finishes.
		dev->caps.supportsCommandListResubmit = true;

		dev->ownedInstance	 = std::move(ownedInstance);
		dev->instanceWrapper = dev->ownedInstance == nullptr ? instance : nullptr;

		d3d12_device * raw = dev.get();
		owner.devices.push_back(std::move(dev));
		tagGuard.release();
		succeed(error);
		return raw;
	}

	void * d3d12_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return make_owned_device(static_cast<d3d12_instance *>(impl), nullptr, desc, error);
	}

	void * d3d12_create_instance(const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createInstance");
		d3d12_backend_owner & owner				 = d3d12::owner();
		std::unique_ptr<d3d12_instance> instance = build_instance(*static_cast<const instance_desc *>(instanceDesc), error);
		if (!instance)
		{
			return nullptr;
		}

		d3d12_instance * raw = instance.get();
		owner.instances.push_back(std::move(instance));

		return raw;
	}

	void d3d12_destroy_instance(void * impl) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyInstance");
		d3d12_backend_owner & owner = d3d12::owner();
		for (auto it = owner.instances.begin(); it != owner.instances.end(); ++it)
		{
			if (it->get() == impl)
			{
				owner.instances.erase(it);
				return;
			}
		}
	}

} // namespace azo::rhi::d3d12

#endif

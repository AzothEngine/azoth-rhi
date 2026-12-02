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
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/format_info.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/native/d3d12_native.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/scope_exit.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/core/stl/vector.hpp"

#include "__backends/d3d12/barrier_tables.hpp"
#include "__backends/registration.hpp"
#include "__detail/driver_version.hpp"

#ifndef NOMINMAX
	#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
	#define WIN32_LEAN_AND_MEAN
#endif

#include <d3d12.h>
#include <D3D12MemAlloc.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#if defined(AZOTH_RHI_ENABLE_PIX)
	#include <pix3.h>
#endif

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint> // NOLINT
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

namespace azo::rhi::d3d12
{
	using Microsoft::WRL::ComPtr;

	struct d3d12_instance final
	{
		const backend_object * object = nullptr;
		ComPtr<IDXGIFactory6> factory;
		bool debugLayer = false;

		validation_message_callback onMessage = nullptr;
		void * messageUserData				  = nullptr;
		azo::vector<azo::string> adapterNames;
		azo::vector<azo::string> driverVersions;
	};

	struct d3d12_device;

	struct buffer_slot final
	{
		ComPtr<D3D12MA::Allocation> allocation;
		ComPtr<ID3D12Resource> resource;
		std::uint64_t size = 0;
		bool hostVisible   = false;

		bounded_count mapCount;

		D3D12_HEAP_TYPE heapType = D3D12_HEAP_TYPE_DEFAULT;

		slot_lifetime lifetime = slot_lifetime::eOwned;

		bool reserved = false;

		flags<external_handle_type> exportableHandleTypes;

		buffer_desc desc{};

		AZO_RHI_PROFILE_ALLOCATION(ComPtr<ID3D12Resource>, memory);
	};

	struct texture_slot final
	{
		ComPtr<D3D12MA::Allocation> allocation;
		ComPtr<ID3D12Resource> resource;
		DXGI_FORMAT format		  = DXGI_FORMAT_UNKNOWN;
		rhi::format rhiFormat	  = format::eUndefined;
		texture_type type		  = texture_type::eTex2D;
		std::uint32_t mipLevels	  = 1;
		std::uint32_t arrayLayers = 1;
		flags<texture_usage> usage;

		bool mutableFormat = false;

		slot_lifetime lifetime = slot_lifetime::eOwned;

		bool reserved = false;

		flags<external_handle_type> exportableHandleTypes;

		texture_desc desc{};

		AZO_RHI_PROFILE_ALLOCATION(ComPtr<ID3D12Resource>, memory);
	};

	struct texture_view_slot final
	{
		texture_handle texture{};
		DXGI_FORMAT format	   = DXGI_FORMAT_UNKNOWN;
		texture_view_type type = texture_view_type::eTex2D;
		texture_subresource_range range{};
		std::uint32_t rtvIndex = InvalidIndex;
		std::uint32_t dsvIndex = InvalidIndex;

		UINT planeSlice = 0;

		UINT shaderComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct cpu_descriptor_heap final
	{
		ComPtr<ID3D12DescriptorHeap> heap;
		D3D12_CPU_DESCRIPTOR_HANDLE base{};
		std::uint32_t increment = 0;
		std::uint32_t capacity	= 0;
		std::uint32_t next		= 0;
		azo::vector<std::uint32_t> freeList;

		[[nodiscard]] HRESULT init(ID3D12Device * device, D3D12_DESCRIPTOR_HEAP_TYPE type, std::uint32_t count)
		{
			D3D12_DESCRIPTOR_HEAP_DESC desc{};
			desc.Type			= type;
			desc.NumDescriptors = count;
			desc.Flags			= D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
			const HRESULT hr	= device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.GetAddressOf()));
			if (FAILED(hr))
			{
				return hr;
			}

			base	  = heap->GetCPUDescriptorHandleForHeapStart();
			increment = device->GetDescriptorHandleIncrementSize(type);
			capacity  = count;

			return S_OK;
		}

		[[nodiscard]] std::uint32_t allocate()
		{
			if (!freeList.empty())
			{
				const std::uint32_t index = freeList.back();
				freeList.pop_back();
				return index;
			}

			return next < capacity ? next++ : InvalidIndex;
		}

		void free(std::uint32_t index)
		{
			if (index != InvalidIndex)
			{
				freeList.push_back(index);
			}
		}

		[[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE handle(std::uint32_t index) const AZO_NOEXCEPT
		{
			return { base.ptr + static_cast<SIZE_T>(index) * increment };
		}
	};

	struct sampler_slot final
	{
		D3D12_SAMPLER_DESC desc{};
	};

	struct heap_slot final
	{
		ComPtr<ID3D12Heap> heap;
		D3D12_HEAP_TYPE type = D3D12_HEAP_TYPE_DEFAULT;
		std::uint64_t size	 = 0;

		flags<external_handle_type> exportableHandleTypes;

		AZO_RHI_PROFILE_ALLOCATION(ComPtr<ID3D12Heap>, memory);
	};

	struct descriptor_set_layout_slot final
	{
		azo::vector<descriptor_binding> bindings;
		std::uint32_t cbvSrvUavCount = 0;
		std::uint32_t samplerCount	 = 0;
	};

	struct pipeline_layout_slot final
	{
		struct set_params final
		{
			std::uint32_t resourceParam = InvalidIndex;
			std::uint32_t samplerParam	= InvalidIndex;
		};

		struct push_constant_param final
		{
			std::uint32_t rootParam = InvalidIndex;
			std::uint32_t offset	= 0;
			std::uint32_t size		= 0;
		};

		ComPtr<ID3D12RootSignature> rootSignature;
		azo::vector<set_params> setParams;
		azo::vector<push_constant_param> pushConstantParams;

		azo::vector<descriptor_set_layout_handle> sets;
	};

	struct graphics_pipeline_slot final
	{
		ComPtr<ID3D12PipelineState> pipeline;
		ComPtr<ID3D12RootSignature> rootSignature;
		D3D_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		azo::array<std::uint32_t, D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT> vertexStrides{};

		bool bakeBlendConstants = false;
		azo::array<float, 4> blendConstants{};
		bool bakeStencilReference	   = false;
		std::uint32_t stencilReference = 0;
		bool depthBoundsTestEnable	   = false;
		float minDepthBounds		   = 0.0f;
		float maxDepthBounds		   = 1.0f;
	};

	struct compute_pipeline_slot final
	{
		ComPtr<ID3D12PipelineState> pipeline;
		ComPtr<ID3D12RootSignature> rootSignature;
	};

	struct pipeline_cache_slot final
	{
		ComPtr<ID3D12PipelineLibrary> library;
		azo::vector<std::uint8_t> data;
	};

	struct query_pool_slot final
	{
		ComPtr<ID3D12QueryHeap> heap;

		// For copy lists where supported. A pool serves every queue type so recording picks the heap.
		ComPtr<ID3D12QueryHeap> copyHeap;

		query_type type			 = query_type::eTimestamp;
		std::uint32_t queryCount = 0;
	};

	struct d3d12_descriptor_arena;

	struct descriptor_set_slot final
	{
		d3d12_descriptor_arena * arena = nullptr;
		std::uint32_t resourceBase	   = 0;
		std::uint32_t resourceCount	   = 0;
		std::uint32_t samplerBase	   = 0;
		std::uint32_t samplerCount	   = 0;
		azo::vector<descriptor_binding> bindings;
	};

	struct timeline_slot final
	{
		ComPtr<ID3D12Fence> fence;

		flags<external_handle_type> exportableHandleTypes;

		slot_lifetime lifetime = slot_lifetime::eOwned;
	};

	struct binary_semaphore_slot final
	{
		ComPtr<ID3D12Fence> fence;
		std::uint64_t signalValue = 0;
		std::uint64_t waitValue	  = 0;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct d3d12_queue final
	{
		const backend_object * object = nullptr;
		ComPtr<ID3D12CommandQueue> queue;
		queue_type type		 = queue_type::eGraphics;
		d3d12_device * owner = nullptr;

		ComPtr<ID3D12Fence> idleFence;
		std::uint64_t idleValue = 0;
	};

	struct command_signature_entry final
	{
		D3D12_INDIRECT_ARGUMENT_TYPE type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
		std::uint32_t stride			  = 0;
		ComPtr<ID3D12CommandSignature> signature;
	};

	struct d3d12_command_list;

	// Replaced by begin. Kept until its submission fence passes.
	struct retired_command_recording final
	{
		ComPtr<ID3D12CommandAllocator> allocator;
		ComPtr<ID3D12GraphicsCommandList> list;
		ComPtr<ID3D12DescriptorHeap> clearGpuHeap;
		ComPtr<ID3D12DescriptorHeap> clearStagingHeap;
		azo::vector<ComPtr<ID3D12DescriptorHeap>> clearHeaps;
		azo::vector<ComPtr<ID3D12Resource>> copyScratch;
		azo::vector<ComPtr<D3D12MA::Allocation>> copyAllocs;
		ID3D12Fence * submitFence = nullptr;
		std::uint64_t submitValue = 0;
	};

	struct d3d12_command_pool final
	{
		const backend_object * object = nullptr;
		d3d12_device * owner		  = nullptr;
		D3D12_COMMAND_LIST_TYPE type  = D3D12_COMMAND_LIST_TYPE_DIRECT;
		queue_type queueType		  = queue_type::eGraphics;
		bool resetsIndividualLists	  = false;

		azo::vector<command_signature_entry> commandSignatures;

		azo::vector<d3d12_command_list *> lists;
		std::size_t handedOut = 0;

		azo::vector<retired_command_recording> retired;
	};

	struct d3d12_command_list final
	{
		const backend_object * object = nullptr;
		d3d12_device * owner		  = nullptr;
		ComPtr<ID3D12GraphicsCommandList> list;
		ComPtr<ID3D12GraphicsCommandList7> list7;
		ComPtr<ID3D12CommandAllocator> allocator;
		d3d12_command_pool * pool	 = nullptr;
		D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		queue_type queueType		 = queue_type::eGraphics;

		list_lifecycle lifecycle = list_lifecycle::eFresh;
		bool rendering			 = false;
		pass_timestamp_scope passScope{};

		// Owned by the device and outlives this list. submitValue tracks the last execution.
		ID3D12Fence * submitFence = nullptr;
		std::uint64_t submitValue = 0;

		azo::array<std::uint32_t, D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT> vertexStrides{};

		ID3D12QueryHeap * pendingEndTimestampHeap = nullptr;
		std::uint32_t pendingEndTimestampQuery	  = 0;

		bool computePipelineBound				 = false;
		ID3D12DescriptorHeap * boundResourceHeap = nullptr;
		ID3D12DescriptorHeap * boundSamplerHeap	 = nullptr;

		struct pending_descriptor_set final
		{
			D3D12_GPU_DESCRIPTOR_HANDLE resourceHandle{};
			D3D12_GPU_DESCRIPTOR_HANDLE samplerHandle{};
			std::uint32_t resourceParam = 0;
			std::uint32_t samplerParam	= 0;
			bool hasResource			= false;
			bool hasSampler				= false;
			bool valid					= false;
		};

		static constexpr std::size_t MaxBoundDescriptorSets = 8;
		azo::array<pending_descriptor_set, MaxBoundDescriptorSets> pendingSets{};

		azo::vector<std::uint32_t> transientRtvs;
		azo::vector<std::uint32_t> transientDsvs;

		ComPtr<ID3D12DescriptorHeap> clearGpuHeap;
		ComPtr<ID3D12DescriptorHeap> clearStagingHeap;
		std::uint32_t clearHeapIncrement = 0;
		std::uint32_t clearHeapCapacity	 = 0;
		std::uint32_t clearHeapNext		 = 0;
		azo::vector<ComPtr<ID3D12DescriptorHeap>> retiredClearHeaps;

		azo::vector<ID3D12Resource *> pendingDiscards;

		azo::vector<ComPtr<ID3D12Resource>> retiredCopyScratch;
		azo::vector<ComPtr<D3D12MA::Allocation>> retiredCopyAllocs;
	};

	struct d3d12_descriptor_arena final
	{
		const backend_object * object = nullptr;
		d3d12_device * owner		  = nullptr;
		ComPtr<ID3D12DescriptorHeap> resourceHeap;
		ComPtr<ID3D12DescriptorHeap> samplerHeap;
		ComPtr<ID3D12DescriptorHeap> resourceStaging;
		ComPtr<ID3D12DescriptorHeap> samplerStaging;
		std::uint32_t resourceIncrement = 0;
		std::uint32_t samplerIncrement	= 0;
		std::uint32_t resourceCapacity	= 0;
		std::uint32_t samplerCapacity	= 0;
		std::uint32_t resourceNext		= 0;
		std::uint32_t samplerNext		= 0;
	};

	struct d3d12_swapchain final
	{
		const backend_object * object = nullptr;
		d3d12_device * owner		  = nullptr;
		HWND hwnd					  = nullptr;
		ComPtr<IDXGISwapChain3> swapchain;
		rhi::format format			= format::eBGRA8Srgb;
		DXGI_FORMAT viewFormat		= DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
		DXGI_FORMAT swapchainFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
		std::uint32_t width			= 0;
		std::uint32_t height		= 0;
		std::uint32_t imageCount	= 0;
		UINT presentSyncInterval	= 1;
		UINT presentFlags			= 0;
		bool allowTearing			= false;
		azo::vector<texture_handle> backBuffers;
		azo::vector<texture_view_handle> backBufferViews;
	};

	void report_backend_message(
		validation_message_callback onMessage, void * userData, validation_message_severity severity, const char * source, const char * message) AZO_NOEXCEPT;

	struct d3d12_device final
	{
		const backend_object * object = nullptr;
		ComPtr<IDXGIFactory6> factory;
		ComPtr<IDXGIAdapter4> adapter;
		ComPtr<ID3D12Device> device;
		ComPtr<D3D12MA::Allocator> allocator;

		azo::vector<d3d12_queue> graphicsQueues;
		azo::vector<d3d12_queue> computeQueues;
		azo::vector<d3d12_queue> copyQueues;

		[[nodiscard]] azo::vector<d3d12_queue> & queues_for_type(queue_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case queue_type::eCompute:	return computeQueues;
			case queue_type::eCopy:		return copyQueues;
			case queue_type::eGraphics: break;
			}

			return graphicsQueues;
		}

		std::atomic<std::uint64_t> pendingRetire{ 0 };

		validation_mode validation = validation_mode::eReleaseLight;
		bool debugNames			   = true;
		bool debugLabels		   = true;
		bool copyQueueTimestamps   = false;
		std::uint32_t deviceTag	   = 0;

		device_caps caps{};
		adapter_info adapterInfo{};
		azo::string adapterName;
		azo::string driverVersion;

		std::unique_ptr<d3d12_instance> ownedInstance;

		d3d12_instance * instanceWrapper = nullptr;

		slot_map<buffer_tag, buffer_slot> bufferSlots;

		slot_map<texture_tag, texture_slot> textureSlots;

		slot_map<texture_view_tag, texture_view_slot> textureViewSlots;

		slot_map<sampler_tag, sampler_slot> samplerSlots;

		slot_map<heap_tag, heap_slot> heapSlots;

		slot_map<descriptor_set_layout_tag, descriptor_set_layout_slot> descriptorSetLayoutSlots;

		slot_map<pipeline_layout_tag, pipeline_layout_slot> pipelineLayoutSlots;

		slot_map<graphics_pipeline_tag, graphics_pipeline_slot> graphicsPipelineSlots;

		slot_map<compute_pipeline_tag, compute_pipeline_slot> computePipelineSlots;

		slot_map<pipeline_cache_tag, pipeline_cache_slot> pipelineCacheSlots;

		slot_map<query_pool_tag, query_pool_slot> queryPoolSlots;

		azo::vector<std::unique_ptr<d3d12_descriptor_arena>> descriptorArenas;

		ComPtr<ID3D12DescriptorHeap> globalResourceHeap;
		ComPtr<ID3D12DescriptorHeap> globalSamplerHeap;
		ComPtr<ID3D12DescriptorHeap> globalResourceStaging;
		ComPtr<ID3D12DescriptorHeap> globalSamplerStaging;
		std::uint32_t globalResourceIncrement = 0;
		std::uint32_t globalSamplerIncrement  = 0;
		std::uint32_t globalResourceCapacity  = 0;
		std::uint32_t globalSamplerCapacity	  = 0;
		std::uint32_t globalResourceNext	  = 0;
		std::uint32_t globalSamplerNext		  = 0;

		slot_map<descriptor_set_tag, descriptor_set_slot> descriptorSetSlots;

		azo::vector<std::unique_ptr<d3d12_swapchain>> swapchains;

		slot_map<timeline_tag, timeline_slot> timelineSlots;

		slot_map<binary_semaphore_tag, binary_semaphore_slot> binarySemaphoreSlots;

		azo::vector<std::unique_ptr<d3d12_command_pool>> commandPools;
		azo::vector<std::unique_ptr<d3d12_command_list>> commandLists;

		cpu_descriptor_heap rtvHeap;
		cpu_descriptor_heap dsvHeap;

		std::atomic<std::uint64_t> validationErrors{ 0 };
		std::atomic<std::uint64_t> validationWarnings{ 0 };

		validation_message_callback onMessage = nullptr;
		void * messageUserData				  = nullptr;

#ifdef __ID3D12InfoQueue1_INTERFACE_DEFINED__
		ComPtr<ID3D12InfoQueue1> infoQueue;
		DWORD infoQueueCookie = 0;
#endif

		// The timeout applies separately to each queue fence.
		static constexpr std::uint64_t TeardownDrainNanoseconds = 2'000'000'000ULL;

		bool queuesDrained = false;

		// TODO(IanP): Reject failed idle-fence creation and retain devices on signal or wait failure, including at process exit.
		[[nodiscard]] bool drain_queues() AZO_NOEXCEPT;

		void report_teardown_stall() const
		{
			report_backend_message(onMessage,
				messageUserData,
				validation_message_severity::eError,
				"d3d12 teardown",
				"device destroyed while submitted work was still executing and did not drain in time, so its objects were leaked rather than destroyed");
		}

		~d3d12_device()
		{
			// Destruction outside destroy_device_object (partial construction included) also drains.
			if (!drain_queues())
			{
				report_teardown_stall();
				return;
			}

#ifdef __ID3D12InfoQueue1_INTERFACE_DEFINED__
			if (infoQueue && infoQueueCookie != 0)
			{
				infoQueue->UnregisterMessageCallback(infoQueueCookie);
			}
#endif
		}
	};

	struct d3d12_backend_owner final
	{
		azo::vector<std::unique_ptr<d3d12_instance>> instances;
		azo::vector<std::unique_ptr<d3d12_device>> devices;
	};

	struct d3d12_driver_version final
	{
		azo::string text;
		std::uint64_t raw = 0;
	};

	bool succeed(rhi::error * error) AZO_NOEXCEPT;
	bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT;
	bool fail_native(rhi::error * error, HRESULT hr, const char * message) AZO_NOEXCEPT;

	[[nodiscard]] inline bool list_takes(const d3d12_command_list * list, const record_scope scope, rhi::error * error) AZO_NOEXCEPT
	{
		const char * refusal = record_refusal_for(list->lifecycle, list->rendering, scope);

		return refusal == nullptr || fail(error, error_code::eInvalidState, refusal);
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

	template <typename T>
	[[nodiscard]] T fail_value_native(rhi::error * error, HRESULT hr, const char * message) AZO_NOEXCEPT
	{
		fail_native(error, hr, message);

		return {};
	}

	template <typename... Args>
	[[nodiscard]] rhi::error * last_error(Args &&... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 0);
		auto tuple = std::forward_as_tuple(AZO_FWD(args)...);

		return std::get<sizeof...(Args) - 1>(tuple);
	}

	template <typename... Args>
	bool d3d12_unimplemented([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		static_assert(sizeof...(Args) > 0);
		auto tuple = std::forward_as_tuple(args...);
		if constexpr (sizeof...(Args) > 1)
		{
			auto && value = std::get<sizeof...(Args) - 2>(tuple);
			using Value	  = std::remove_reference_t<decltype(value)>;
			if constexpr (std::is_pointer_v<Value> && !std::is_void_v<std::remove_pointer_t<Value>> && !std::is_const_v<std::remove_pointer_t<Value>>)
			{
				if (value != nullptr)
				{
					*value = {};
				}
			}
		}

		return fail(last_error(args...), error_code::eUnsupportedFeature, "D3D12 RHI backend: operation not implemented yet");
	}

	template <typename T, typename... Args>
	T d3d12_unimplemented_value([[maybe_unused]] void * impl, Args... args) AZO_NOEXCEPT
	{
		return fail_value<T>(last_error(args...), error_code::eUnsupportedFeature, "D3D12 RHI backend: operation not implemented yet");
	}

	[[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT;

	constexpr azo::array ProbeLevels{ D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0 };

	constexpr std::uint64_t D3D12TileSizeBytes = 65536;

	constexpr std::uint32_t D3D12GlobalResourceCapacity = 65536;

	const core_device_api & core_device_block() AZO_NOEXCEPT;
	const present_api & present_block() AZO_NOEXCEPT;
	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT;
	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT;
	const query_api & query_block() AZO_NOEXCEPT;
	const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT;
	const residency_api & residency_block() AZO_NOEXCEPT;
	const adoption_api & adoption_block() AZO_NOEXCEPT;
	const instance_api & instance_block() AZO_NOEXCEPT;
	const external_capability_api & external_capability_block() AZO_NOEXCEPT;
	const queue_api & queue_block() AZO_NOEXCEPT;
	const sparse_api & sparse_block() AZO_NOEXCEPT;
	const command_pool_api & command_pool_block() AZO_NOEXCEPT;
	const render_command_api & render_command_block() AZO_NOEXCEPT;
	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT;
	const query_command_api & query_command_block() AZO_NOEXCEPT;
	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT;
	const indirect_api & indirect_block() AZO_NOEXCEPT;
	const indirect_count_api & indirect_count_block() AZO_NOEXCEPT;
	const native_escape_api & native_escape_block() AZO_NOEXCEPT;
	const swapchain_api & swapchain_block() AZO_NOEXCEPT;
	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;

	[[nodiscard]] azo::string narrow_adapter_name(const wchar_t * wide);
	void name_d3d12_object(ID3D12Object * object, c_string name, bool enabled) AZO_NOEXCEPT;
	[[nodiscard]] api_version feature_level_to_api_version(D3D_FEATURE_LEVEL level) AZO_NOEXCEPT;
	[[nodiscard]] sparse_tier sparse_tier_from_tiled_resources_tier(D3D12_TILED_RESOURCES_TIER tier) AZO_NOEXCEPT;
	[[nodiscard]] conservative_raster_tier conservative_raster_tier_from(D3D12_CONSERVATIVE_RASTERIZATION_TIER tier) AZO_NOEXCEPT;
	[[nodiscard]] binding_tier binding_tier_from_resource_binding_tier(D3D12_RESOURCE_BINDING_TIER tier) AZO_NOEXCEPT;
	[[nodiscard]] D3D_FEATURE_LEVEL api_version_to_floor(api_version requested) AZO_NOEXCEPT;
	[[nodiscard]] d3d12_backend_owner & owner();
	[[nodiscard]] buffer_slot * resolve_buffer(d3d12_device * device, buffer_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_HEAP_TYPE map_heap_type(memory_usage memory, bool & hostVisible) AZO_NOEXCEPT;

	// invalidate_mapped_range calls Map so CPU reads see completed GPU writes to a persistent readback mapping.
	// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12resource-map
	[[nodiscard]] constexpr bool host_reads_are_coherent(const D3D12_HEAP_TYPE heap) AZO_NOEXCEPT
	{
		return heap != D3D12_HEAP_TYPE_READBACK;
	}

	[[nodiscard]] D3D12_RESOURCE_STATES initial_buffer_state(D3D12_HEAP_TYPE heap, flags<buffer_usage> usage) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESOURCE_FLAGS map_buffer_resource_flags(flags<buffer_usage> usage) AZO_NOEXCEPT;
	[[nodiscard]] bool bound_buffer_range(std::uint64_t bufferSize, std::uint64_t offset, std::uint64_t & size) AZO_NOEXCEPT;
	buffer_handle d3d12_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	mapped_memory d3d12_map(void * impl, buffer_handle handle, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_unmap(void * impl, buffer_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_flush_mapped_range(
		void * impl, buffer_handle handle, [[maybe_unused]] std::uint64_t offset, [[maybe_unused]] std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_invalidate_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_buffer(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] DXGI_FORMAT map_format(rhi::format format) AZO_NOEXCEPT;
	[[nodiscard]] UINT map_sample_count(sample_count samples) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESOURCE_DIMENSION map_resource_dimension(texture_type type) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESOURCE_FLAGS map_texture_resource_flags(flags<texture_usage> usage) AZO_NOEXCEPT;
	[[nodiscard]] DXGI_FORMAT depth_typeless_resource_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] DXGI_FORMAT depth_srv_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] DXGI_FORMAT typeless_resource_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESOURCE_DESC make_texture_resource_desc(const texture_desc & desc) AZO_NOEXCEPT;
	texture_handle d3d12_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_texture_info(void * impl, texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_buffer_info(void * impl, buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_texture(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] texture_slot * resolve_texture(d3d12_device * device, texture_handle handle) AZO_NOEXCEPT;
	void fill_rtv_desc(D3D12_RENDER_TARGET_VIEW_DESC & rtv, DXGI_FORMAT format, const texture_view_desc & desc) AZO_NOEXCEPT;
	void fill_dsv_desc(D3D12_DEPTH_STENCIL_VIEW_DESC & dsv, DXGI_FORMAT format, const texture_view_desc & desc) AZO_NOEXCEPT;
	texture_view_handle d3d12_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_texture_view(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_TEXTURE_ADDRESS_MODE map_address_mode(address_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_COMPARISON_FUNC map_compare_op(compare_op op) AZO_NOEXCEPT;
	void fill_border_color(float (&out)[4], border_color color) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_FILTER map_filter(const sampler_desc & desc) AZO_NOEXCEPT;
	sampler_handle d3d12_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_sampler(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_HEAP_TYPE map_heap_class(heap_type type) AZO_NOEXCEPT;
	[[nodiscard]] heap_slot * resolve_heap(d3d12_device * device, heap_handle handle) AZO_NOEXCEPT;
	heap_handle d3d12_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle d3d12_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle d3d12_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_heap(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_DESCRIPTOR_RANGE_TYPE map_range_type(descriptor_type type) AZO_NOEXCEPT;
	[[nodiscard]] bool is_sampler_descriptor(descriptor_type type) AZO_NOEXCEPT;
	[[nodiscard]] bool uses_sampler_heap(descriptor_type type) AZO_NOEXCEPT;
	[[nodiscard]] bool uses_resource_heap(descriptor_type type) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_SHADER_VISIBILITY map_shader_visibility(flags<shader_stage> stages) AZO_NOEXCEPT;
	descriptor_set_layout_handle d3d12_create_descriptor_set_layout(void * impl, const descriptor_set_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] descriptor_set_layout_slot * resolve_descriptor_set_layout(d3d12_device * device, descriptor_set_layout_handle handle) AZO_NOEXCEPT;
	pipeline_layout_handle d3d12_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_descriptor_set_layout(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_pipeline_layout(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool destroy_by_type(d3d12_device * device, resource_type type, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy(void * impl, resource_type type, raw_handle handle, [[maybe_unused]] const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] adapter_type classify_adapter(const DXGI_ADAPTER_DESC3 & desc, bool unifiedMemory) AZO_NOEXCEPT;
	void fill_adapter_info(adapter_info & info, const DXGI_ADAPTER_DESC3 & desc, std::uint32_t index, bool unifiedMemory) AZO_NOEXCEPT;
	[[nodiscard]] d3d12_driver_version query_driver_version(IDXGIAdapter * adapter) AZO_NOEXCEPT;
	[[nodiscard]] bool device_has_enhanced_barriers(ID3D12Device * device) AZO_NOEXCEPT;
	[[nodiscard]] bool adapter_has_d3d12(IDXGIAdapter4 * adapter) AZO_NOEXCEPT;
	[[nodiscard]] std::uint32_t present_adapter_count(d3d12_instance * instance) AZO_NOEXCEPT;
	void negotiate_caps(d3d12_device & dev, D3D_FEATURE_LEVEL level) AZO_NOEXCEPT;
	void destroy_device_object(d3d12_device * device) AZO_NOEXCEPT;
	graphics_api_id d3d12_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	std::string_view d3d12_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	const device_caps & d3d12_device_caps(void * impl) AZO_NOEXCEPT;
	const adapter_info & d3d12_device_adapter_info(void * impl) AZO_NOEXCEPT;
	validation_message_counts d3d12_device_validation_message_counts(void * impl) AZO_NOEXCEPT;
	format_support d3d12_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT;
	void * d3d12_get_queue(void * impl, queue_type type, std::uint32_t index, rhi::error * error) AZO_NOEXCEPT;
	void d3d12_destroy_device(void * impl) AZO_NOEXCEPT;
	queue_type d3d12_queue_type(void * impl) AZO_NOEXCEPT;
	graphics_api_id d3d12_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	bool d3d12_enumerate_adapters(void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_query_external_handle_support(
		void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_export_buffer(void * impl, buffer_handle buffer, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_export_heap(void * impl, heap_handle heap, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_export_texture(void * impl, texture_handle texture, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_export_timeline(void * impl, timeline_handle timeline, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_export_binary_semaphore(
		void * impl, binary_semaphore_handle semaphore, external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle d3d12_import_buffer(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	heap_handle d3d12_import_heap(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle d3d12_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle d3d12_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle d3d12_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_close_exported_handle(void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT;
	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT;

	[[nodiscard]] bool d3d12_refuse_unexportable(
		flags<external_handle_type> declared, flags<external_handle_type> allowed, const char * what, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] std::unique_ptr<d3d12_instance> build_instance(const instance_desc & desc, rhi::error * error);
	[[nodiscard]] ComPtr<ID3D12CommandQueue> create_queue(ID3D12Device * device, D3D12_COMMAND_LIST_TYPE type, rhi::error * error);
	[[nodiscard]] d3d12_device * make_owned_device(
		d3d12_instance * instance, std::unique_ptr<d3d12_instance> ownedInstance, const device_desc & desc, rhi::error * error);
	void * d3d12_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * d3d12_create_instance(const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT;
	void d3d12_destroy_instance(void * impl) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_PRIMITIVE_TOPOLOGY_TYPE map_primitive_topology_type(primitive_topology topology) AZO_NOEXCEPT;
	[[nodiscard]] D3D_PRIMITIVE_TOPOLOGY map_primitive_topology(primitive_topology topology) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_FILL_MODE map_fill_mode(fill_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_CULL_MODE map_cull_mode(cull_mode mode) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_STENCIL_OP map_stencil_op(stencil_op op) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_DEPTH_STENCILOP_DESC map_stencil_face(const stencil_face_desc & face) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_BLEND map_blend_factor(blend_factor factor) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_BLEND to_alpha_blend_factor(D3D12_BLEND factor) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_BLEND_OP map_blend_op(blend_op op) AZO_NOEXCEPT;
	[[nodiscard]] UINT8 map_color_write_mask(flags<color_write> mask) AZO_NOEXCEPT;
	[[nodiscard]] pipeline_layout_slot * resolve_pipeline_layout(d3d12_device * device, pipeline_layout_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] graphics_pipeline_slot * resolve_graphics_pipeline(d3d12_device * device, graphics_pipeline_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] compute_pipeline_slot * resolve_compute_pipeline(d3d12_device * device, compute_pipeline_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] ID3D12PipelineLibrary * resolve_pipeline_library(d3d12_device * device, pipeline_cache_handle handle) AZO_NOEXCEPT;
	void build_input_elements(const vertex_input_desc & vertexInput, const char * semanticName, azo::vector<D3D12_INPUT_ELEMENT_DESC> & out);
	graphics_pipeline_handle d3d12_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	compute_pipeline_handle d3d12_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	pipeline_cache_handle d3d12_create_pipeline_cache(void * impl, const pipeline_cache_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_pipeline_cache_data(void * impl, pipeline_cache_handle cache, pipeline_cache_data * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_graphics_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_compute_pipeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_pipeline_cache(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_COMMAND_LIST_TYPE map_command_list_type(queue_type type) AZO_NOEXCEPT;
	[[nodiscard]] DWORD wait_fence_host(ID3D12Fence * fence, std::uint64_t value, std::uint64_t timeoutNanoseconds) AZO_NOEXCEPT;
	[[nodiscard]] timeline_slot * resolve_timeline(d3d12_device * device, timeline_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] binary_semaphore_slot * resolve_binary_semaphore(d3d12_device * device, binary_semaphore_handle handle) AZO_NOEXCEPT;
	timeline_handle d3d12_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_timeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle d3d12_create_binary_semaphore(void * impl, const binary_semaphore_desc &, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_binary_semaphore(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	void * d3d12_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	void * d3d12_command_pool_allocate(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_command_list_begin(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_command_list_end(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool bind_sparse_buffer(d3d12_device * device, d3d12_queue * queue, const sparse_buffer_bind & bind, rhi::error * error) AZO_NOEXCEPT;
	bool bind_sparse_texture(d3d12_device * device, d3d12_queue * queue, const sparse_texture_bind & bind, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool submission_still_running(ID3D12Fence * fence, std::uint64_t value) AZO_NOEXCEPT;
	[[nodiscard]] bool list_still_running(const d3d12_command_list & record) AZO_NOEXCEPT;
	bool d3d12_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] texture_view_slot * resolve_texture_view(d3d12_device * device, texture_view_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] query_pool_slot * resolve_query_pool(d3d12_device * device, query_pool_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_QUERY_TYPE map_query_type(query_type type) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_QUERY_HEAP_TYPE map_query_heap_type(query_type type) AZO_NOEXCEPT;
	[[nodiscard]] UINT subresource_index(const texture_subresource & sub, std::uint32_t mipLevels) AZO_NOEXCEPT;
	[[nodiscard]] ID3D12CommandSignature * get_command_signature(
		d3d12_command_list * list, D3D12_INDIRECT_ARGUMENT_TYPE type, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	query_pool_handle d3d12_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_query_pool(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_barriers(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_alias_barriers(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_begin_rendering(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_end_rendering(void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_graphics_pipeline(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_compute_pipeline(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_push_constants(void * impl, pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
		const void * data, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_viewport(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_scissor(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_blend_constants(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_stencil_reference(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_depth_bias(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_vertex_buffer(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_index_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT;
	void flush_pending_descriptor_sets(d3d12_command_list * list) AZO_NOEXCEPT;
	bool d3d12_cmd_draw(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
		rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_draw_indexed(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
		std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_execute_indirect(d3d12_command_list * list, D3D12_INDIRECT_ARGUMENT_TYPE type, std::uint32_t stride, buffer_handle args,
		std::uint64_t argsOffset, std::uint32_t maxCount, buffer_handle count, std::uint64_t countOffset, bool hasCount, record_scope scope,
		rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_draw_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_draw_indexed_indirect(
		void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_draw_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_draw_indexed_indirect_count(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
		std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_dispatch(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_dispatch_indirect(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] ID3D12Resource * allocate_copy_scratch(d3d12_device * device, d3d12_command_list * list, std::uint64_t bytes) AZO_NOEXCEPT;
	void barrier_scratch_to_source(d3d12_command_list * list, ID3D12Resource * scratch) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESOURCE_DESC region_footprint_desc(const D3D12_RESOURCE_DESC & texDesc, const extent_3d & extent) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_BOX region_source_box(const offset_3d & offset, const extent_3d & extent) AZO_NOEXCEPT;
	bool d3d12_cmd_copy_buffer_to_texture(
		void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_copy_texture_to_buffer(
		void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_copy_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] bool is_depth_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] bool is_block_compressed_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] bool is_integer_dxgi_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	bool d3d12_cmd_clear_buffer(void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_clear_texture(
		void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_resolve_texture(void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_blit(void * impl, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_generate_mips(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_reset_query_pool(
		void * impl, query_pool_handle pool, [[maybe_unused]] std::uint32_t firstQuery, [[maybe_unused]] std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_write_timestamp(void * impl, query_pool_handle pool, std::uint32_t query, [[maybe_unused]] flags<stage> stage, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_set_pass_timestamps(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_begin_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_end_query(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_resolve_query_data(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
		std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] UINT pix_color(std::uint32_t rgba) AZO_NOEXCEPT;
	bool d3d12_cmd_begin_debug_label(
		[[maybe_unused]] void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_end_debug_label([[maybe_unused]] void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_begin_debug_label(
		[[maybe_unused]] void * impl, [[maybe_unused]] c_string name, [[maybe_unused]] std::uint32_t color, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_queue_end_debug_label([[maybe_unused]] void * impl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_begin_native_mutation(void * impl, graphics_api_id api, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_end_native_mutation(void * impl, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] sampler_slot * resolve_sampler(d3d12_device * device, sampler_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] descriptor_set_slot * resolve_descriptor_set(d3d12_device * device, descriptor_set_handle handle) AZO_NOEXCEPT;
	[[nodiscard]] std::uint32_t binding_offset_in_class(const azo::vector<descriptor_binding> & bindings, std::uint32_t binding, bool wantSampler) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle_at(ID3D12DescriptorHeap * heap, std::uint32_t increment, std::uint32_t index) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_SRV_DIMENSION map_srv_dimension(texture_view_type type) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_UAV_DIMENSION map_uav_dimension(texture_view_type type) AZO_NOEXCEPT;
	void * d3d12_create_descriptor_arena(void * impl, const descriptor_arena_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	descriptor_set_handle d3d12_descriptor_arena_allocate(void * impl, const descriptor_set_alloc_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_descriptor_arena_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_destroy_descriptor_set(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] descriptor_type layout_buffer_type(
		const azo::vector<descriptor_binding> & bindings, std::uint32_t binding, descriptor_type fallback) AZO_NOEXCEPT;
	bool d3d12_update_descriptors_buffer(void * impl, std::span<const descriptor_write_buffer> writes, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_update_descriptors_texture(void * impl, std::span<const descriptor_write_texture> writes, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_update_descriptors_sampler(void * impl, std::span<const descriptor_write_sampler> writes, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_cmd_bind_descriptor_set(void * impl, pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
		std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] DXGI_FORMAT strip_srgb_format(DXGI_FORMAT format) AZO_NOEXCEPT;
	[[nodiscard]] swapchain_status map_present_status(HRESULT hr) AZO_NOEXCEPT;
	bool build_swapchain_back_buffers(d3d12_swapchain * sc, rhi::error * error) AZO_NOEXCEPT;
	void * d3d12_create_swapchain(void * impl, const swapchain_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	acquire_result d3d12_swapchain_acquire(void * impl, [[maybe_unused]] std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT;
	present_result d3d12_swapchain_present(void * impl, [[maybe_unused]] std::uint32_t imageIndex, [[maybe_unused]] binary_semaphore_handle renderFinished,
		[[maybe_unused]] void * queueImpl, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_swapchain_supports_readback([[maybe_unused]] void * impl) AZO_NOEXCEPT;
	bool d3d12_swapchain_resize(void * impl, std::uint32_t width, std::uint32_t height, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_swapchain_set_present_mode(void * impl, present_mode mode, rhi::error * error) AZO_NOEXCEPT;
	texture_handle d3d12_swapchain_get_back_buffer(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	texture_view_handle d3d12_swapchain_get_back_buffer_view(void * impl, std::uint32_t imageIndex) AZO_NOEXCEPT;
	binary_semaphore_handle d3d12_swapchain_get_present_semaphore([[maybe_unused]] void * impl, [[maybe_unused]] std::uint32_t imageIndex) AZO_NOEXCEPT;
	rhi::format d3d12_swapchain_get_format(void * impl) AZO_NOEXCEPT;
	present_mode d3d12_swapchain_get_present_mode(void * impl) AZO_NOEXCEPT;
	std::uint32_t d3d12_swapchain_get_image_count(void * impl) AZO_NOEXCEPT;
	std::uint32_t d3d12_swapchain_get_width(void * impl) AZO_NOEXCEPT;
	std::uint32_t d3d12_swapchain_get_height(void * impl) AZO_NOEXCEPT;
	bool d3d12_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT;
	[[nodiscard]] D3D12_RESIDENCY_PRIORITY map_residency_priority(residency_priority priority) AZO_NOEXCEPT;
	bool d3d12_set_residency_priority(void * impl, std::span<const residency_priority_desc> priorities, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_collect_garbage_timeline(
		void * impl, resource_type type, [[maybe_unused]] timeline_handle timeline, [[maybe_unused]] std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT;
	buffer_handle d3d12_adopt_buffer(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	texture_handle d3d12_adopt_texture(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_buffer(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_texture(void * impl, graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	texture_view_handle d3d12_adopt_texture_view(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	sampler_handle d3d12_adopt_sampler(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_texture_view(void * impl, graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_sampler(void * impl, graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	timeline_handle d3d12_adopt_timeline(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	binary_semaphore_handle d3d12_adopt_binary_semaphore(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_timeline(void * impl, graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	bool d3d12_get_native_binary_semaphore(
		void * impl, graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
	const core_device_api & core_device_block() AZO_NOEXCEPT;
	const present_api & present_block() AZO_NOEXCEPT;
	const placed_memory_api & placed_memory_block() AZO_NOEXCEPT;
	const resource_introspection_api & resource_introspection_block() AZO_NOEXCEPT;
	const query_api & query_block() AZO_NOEXCEPT;
	const pipeline_cache_api & pipeline_cache_block() AZO_NOEXCEPT;
	const residency_api & residency_block() AZO_NOEXCEPT;
	const adoption_api & adoption_block() AZO_NOEXCEPT;
	const instance_api & instance_block() AZO_NOEXCEPT;
	const external_capability_api & external_capability_block() AZO_NOEXCEPT;
	const queue_api & queue_block() AZO_NOEXCEPT;
	const sparse_api & sparse_block() AZO_NOEXCEPT;
	const command_pool_api & command_pool_block() AZO_NOEXCEPT;
	const render_command_api & render_command_block() AZO_NOEXCEPT;
	const aliasing_command_api & aliasing_command_block() AZO_NOEXCEPT;
	const query_command_api & query_command_block() AZO_NOEXCEPT;
	const pass_timestamp_api & pass_timestamp_block() AZO_NOEXCEPT;
	const indirect_api & indirect_block() AZO_NOEXCEPT;
	const indirect_count_api & indirect_count_block() AZO_NOEXCEPT;
	const native_escape_api & native_escape_block() AZO_NOEXCEPT;
	const swapchain_api & swapchain_block() AZO_NOEXCEPT;
	const descriptor_arena_api & descriptor_arena_block() AZO_NOEXCEPT;

} // namespace azo::rhi::d3d12

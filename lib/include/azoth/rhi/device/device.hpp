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
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/native/device_config.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

namespace azo::rhi
{

	class device_memory_allocator;
	class profiler;

	namespace detail_rhi
	{
		struct facade_builder;
		struct registry_access;
	} // namespace detail_rhi

	class unique_device;
	class unique_instance;

	enum class validation_mode : std::uint8_t
	{
		eOff,
		eReleaseLight, //!< Checks handle lifetimes and skips resource state validation.
		eDeveloper,
		eCapture,
	};

	enum class native_validation_policy : std::uint8_t
	{
		eFollowValidationMode,
		eDisabled,
		eEnabled,
	};

	enum class validation_message_severity : std::uint8_t
	{
		eWarning,
		eError,
	};

	using validation_message_callback = void (*)(validation_message_severity severity, const char * message, void * userData) AZO_NOEXCEPT;

	struct native_validation_desc final
	{
		native_validation_policy apiValidation			   = native_validation_policy::eFollowValidationMode;
		native_validation_policy synchronizationValidation = native_validation_policy::eFollowValidationMode;
		native_validation_policy gpuBasedValidation		   = native_validation_policy::eDisabled;
		native_validation_policy bestPractices			   = native_validation_policy::eFollowValidationMode;
		bool breakOnError								   = false;
		bool breakOnWarning								   = false;

		validation_message_callback onMessage = nullptr;
		void * messageUserData				  = nullptr;

		std::span<const char * const> extraNativeLayers;
		std::span<const char * const> extraNativeExtensions;
	};

	struct api_version final
	{
		std::uint32_t major = 0;
		std::uint32_t minor = 0;
	};

	struct instance_desc final
	{
		const char * applicationName		  = "Azoth Application";
		const char * engineName				  = "Azoth";
		std::uint32_t applicationVersionMajor = 0;
		std::uint32_t applicationVersionMinor = 0;
		std::uint32_t engineVersionMajor	  = 0;
		std::uint32_t engineVersionMinor	  = 0;

		validation_mode validation = validation_mode::eReleaseLight;
		native_validation_desc nativeValidation{};
		std::span<const instance_config_entry> backendConfigs;
	};

	struct queue_request final
	{
		queue_type type			   = queue_type::eGraphics;
		std::uint32_t minCount	   = 1;
		bool requireDedicatedQueue = false;
	};

	enum class sparse_tier : std::uint8_t
	{
		eNone,
		eBuffers,
		eResidentTextures,
		eResidentVolumes,
	};

	enum class conservative_raster_tier : std::uint8_t
	{
		eNone,
		eBasic,
		eDegenerateCulling,
		eInnerCoverage,
	};

	enum class binding_tier : std::uint8_t
	{
		eBasic,
		eDynamicIndexing,
		eUnbounded,
	};

	enum class device_feature : std::uint8_t
	{
		eTimestampQueries,
		eSamplerAnisotropy,
		eIndependentBlend,
		eDepthBounds,
		ePipelineStatisticsQueries,
		eMultiDrawIndirect,
		eDrawIndirectFirstInstance,
		eShaderDrawParameters,
		eSparseResources,
		eSparseBuffers,
		eSparseTextures,
		eSparseVolumes,
		eTextureViewSwizzle,
		eMultiPlanarFormats,
		eSamplerYcbcrConversion,
		eTextureCubeArray,
	};

	inline constexpr std::uint32_t DefaultMaxOpenCommandListsPerQueue = 1024;

	inline constexpr std::uint32_t UnlimitedOpenCommandLists = (std::numeric_limits<std::uint32_t>::max)();

	struct device_desc final
	{
		std::span<const queue_request> queues;

		validation_mode validation = validation_mode::eReleaseLight;

		native_validation_desc nativeValidation{};

		bool enableDebugNames = true;

		bool enableDebugLabels = true;
		bool preferDiscreteGpu = true;

		bool requireSwapchain = true;

		bool allowDeviceLocalMapping = false;

		std::uint32_t maxOpenCommandListsPerQueue = DefaultMaxOpenCommandListsPerQueue;

		threading_mode threading = threading_mode::eThreads;

		sync_ops sync{};

		device_memory_allocator * allocator = nullptr;

		rhi::profiler * profiler = nullptr;

		bool allowSoftwareAdapter = false;

		bool allowLinkedAdapters = false;

		std::uint32_t preferredAdapterIndex = InvalidIndex;

		std::span<const device_feature> requiredFeatures;

		std::span<const device_feature> preferredFeatures;

		std::span<const device_config_entry> backendConfigs;
		std::span<const instance_config_entry> instanceConfigs;

		const char * debugName = nullptr;
	};

	[[nodiscard]] constexpr instance_desc instance_desc_for_device(const device_desc & desc) AZO_NOEXCEPT
	{
		instance_desc instance{};
		instance.validation		  = desc.validation;
		instance.nativeValidation = desc.nativeValidation;
		instance.backendConfigs	  = desc.instanceConfigs;

		return instance;
	}

	struct format_support final
	{
		rhi::format format			= format::eUndefined;
		bool sampled				= false;
		bool storage				= false;
		bool colorAttachment		= false;
		bool depthStencilAttachment = false;
		bool copySrc				= false;
		bool copyDst				= false;
		bool linearFiltering		= false;
		bool blendable				= false;

		bool blitSrc = false;

		bool blitDst = false;
	};

	struct device_caps final
	{
		graphics_api_id apiId{};

		api_version apiVersion{};

		bool supportsTimelineSync = false;

		binding_tier bindingTier = binding_tier::eBasic;

		bool supportsUpdateAfterBind = false;

		bool supportsPartiallyBoundDescriptors = false;

		bool supportsSurfaces = false;

		bool supportsAnisotropy		  = false;
		bool supportsIndependentBlend = false;

		bool supportsTextureViewSwizzle = false;

		bool supportsMultiPlanarFormats = false;

		bool supportsSamplerYcbcrConversion = false;

		conservative_raster_tier conservativeRasterTier = conservative_raster_tier::eNone;

		bool supportsDepthBounds			   = false;
		bool supportsTimestampQueries		   = false;
		bool supportsPipelineStatisticsQueries = false;
		bool supportsIndirectCount			   = false;

		bool supportsTimestampWritesInScope = false;

		/**
		 * \brief Timestamps written outside rendering on one list at the same stage resolve in recording order.
		 */
		bool supportsOrderedTimestamps = false;

		bool supportsMultiDrawIndirect = false;

		bool supportsDrawIndirectFirstInstance = false;

		bool supportsShaderDrawParameters = false;

		bool supportsShaderFloat16 = false;

		bool supportsEnhancedBarriers = false;

		bool supportsPlacedResources = false;

		bool deviceLocalMemoryIsHostVisible = false;

		bool supportsScaledBlit = false;

		bool supportsResourceAdoption = false;

		bool supportsMemoryBudget = false;

		sparse_tier sparseTier = sparse_tier::eNone;

		bool supportsDynamicBufferOffsets = false;

		bool supportsRootDescriptors = false;
		bool supportsPipelineCache	 = false;

		shader_binary_format shaderBinaryFormat = shader_binary_format::eBackendNative;

		bool supportsShaderSource = false;

		bool supportsTimestampCalibration = false;

		bool reportsValidationMessageCounts = false;

		bool supportsRayTracing = false;

		bool supportsAccelerationStructureUpdate = false;

		bool supportsAccelerationStructureCompaction = false;

		bool supportsShaderBindingTable = false;

		bool supportsMultiAdapter = false;

		std::uint32_t graphicsQueueCount = 0;
		std::uint32_t computeQueueCount	 = 0;
		std::uint32_t copyQueueCount	 = 0;

		std::uint32_t maxOpenCommandListsPerQueue = 0;

		bool supportsCommandListResubmit = false;

		bool hasDedicatedComputeQueue  = false;
		bool hasDedicatedTransferQueue = false;

		std::uint32_t maxColorAttachments				= 0;
		std::uint32_t maxRenderTargets					= 0;
		std::uint32_t maxDescriptorSets					= 0;
		std::uint32_t maxDescriptorsPerSet				= 0;
		std::uint32_t maxBindlessSampledTextures		= 0;
		std::uint32_t maxBindlessStorageBuffers			= 0;
		std::uint32_t maxBindlessAccelerationStructures = 0;
		std::uint32_t maxSamplerDescriptors				= 0;
		std::uint32_t maxPushConstantBytes				= 0;
		std::uint32_t maxVertexBindings					= 0;
		std::uint32_t maxVertexAttributes				= 0;
		std::uint32_t maxViewports						= 0;
		std::uint32_t maxTextureDimension1D				= 0;
		std::uint32_t maxTextureDimension2D				= 0;
		std::uint32_t maxTextureDimension3D				= 0;
		std::uint32_t maxTextureArrayLayers				= 0;

		std::uint64_t minUniformBufferOffsetAlignment	 = 0;
		std::uint64_t minStorageBufferOffsetAlignment	 = 0;
		std::uint64_t minTexelBufferOffsetAlignment		 = 0;
		std::uint64_t optimalBufferCopyOffsetAlignment	 = 0;
		std::uint64_t optimalBufferCopyRowPitchAlignment = 0;
		std::uint64_t shaderGroupHandleSize				 = 0;
		std::uint64_t shaderGroupBaseAlignment			 = 0;
		std::uint64_t shaderBindingTableAlignment		 = 0;
		std::uint64_t sparseTileSizeBytes				 = 0;

		float timestampPeriodNanoseconds = 1.0f;

		std::uint32_t timestampValidBits = 0;

		bool supportsScalarBlockLayout = false;

		/**
		 * \brief Sampler creation accepts the inclusive range from minSamplerLodBias to maxSamplerLodBias, with both bounds zero when unsupported.
		 */
		bool supportsSamplerLodBias = false;

		float minSamplerLodBias = 0.0f;
		float maxSamplerLodBias = 0.0f;

		bool supportsCubeArrays = false;

		[[nodiscard]] bool supports(const device_feature feature) const AZO_NOEXCEPT
		{
			switch (feature)
			{
			case device_feature::eTimestampQueries:			 return supportsTimestampQueries;
			case device_feature::eSamplerAnisotropy:		 return supportsAnisotropy;
			case device_feature::eIndependentBlend:			 return supportsIndependentBlend;
			case device_feature::eDepthBounds:				 return supportsDepthBounds;
			case device_feature::ePipelineStatisticsQueries: return supportsPipelineStatisticsQueries;
			case device_feature::eMultiDrawIndirect:		 return supportsMultiDrawIndirect;
			case device_feature::eDrawIndirectFirstInstance: return supportsDrawIndirectFirstInstance;
			case device_feature::eShaderDrawParameters:		 return supportsShaderDrawParameters;
			case device_feature::eSparseResources:
			case device_feature::eSparseBuffers:			 return sparseTier >= sparse_tier::eBuffers;
			case device_feature::eSparseTextures:			 return sparseTier >= sparse_tier::eResidentTextures;
			case device_feature::eSparseVolumes:			 return sparseTier >= sparse_tier::eResidentVolumes;
			case device_feature::eTextureViewSwizzle:		 return supportsTextureViewSwizzle;
			case device_feature::eMultiPlanarFormats:		 return supportsMultiPlanarFormats;
			case device_feature::eSamplerYcbcrConversion:	 return supportsSamplerYcbcrConversion;
			case device_feature::eTextureCubeArray:			 return supportsCubeArrays;
			}

			return false;
		}
	};

	enum class adapter_type : std::uint8_t
	{
		eUnknown,
		eIntegrated,
		eDiscrete,
		eVirtual,
		eCpu,
	};

	enum class driver_id : std::uint32_t // NOLINT(performance-enum-size): Intentionally larger than required for future IDs.
	{
		eUnknown				   = 0,
		eAmdProprietary			   = 1,
		eAmdOpenSource			   = 2,
		eMesaRadv				   = 3,
		eNvidiaProprietary		   = 4,
		eIntelProprietaryWindows   = 5,
		eIntelOpenSourceMesa	   = 6,
		eImaginationProprietary	   = 7,
		eQualcommProprietary	   = 8,
		eArmProprietary			   = 9,
		eGoogleSwiftshader		   = 10,
		eGgpProprietary			   = 11,
		eBroadcomProprietary	   = 12,
		eMesaLlvmpipe			   = 13,
		eMoltenvk				   = 14,
		eCoreaviProprietary		   = 15,
		eJuiceProprietary		   = 16,
		eVerisiliconProprietary	   = 17,
		eMesaTurnip				   = 18,
		eMesaV3dv				   = 19,
		eMesaPanvk				   = 20,
		eSamsungProprietary		   = 21,
		eMesaVenus				   = 22,
		eMesaDozen				   = 23,
		eMesaNvk				   = 24,
		eImaginationOpenSourceMesa = 25,
		eMesaHoneykrisp			   = 26,
		eMesaKosmickrisp		   = 28,
	};

	struct adapter_info final
	{
		adapter_type type = adapter_type::eUnknown;

		graphics_api_id apiId{};

		std::uint32_t adapterIndex = 0;

		std::uint32_t vendorId = 0;

		std::uint32_t deviceId = 0;

		azo::array<std::uint8_t, 16> deviceUUID{};

		azo::array<std::uint8_t, 16> driverUUID{};

		azo::array<std::uint8_t, 8> deviceLUID{};

		bool deviceLUIDValid = false;

		std::uint64_t dedicatedVideoMemoryBytes = 0;

		std::uint64_t dedicatedSystemMemoryBytes = 0;

		std::uint64_t sharedSystemMemoryBytes = 0;

		bool unifiedMemoryArchitecture = false;
		bool linkedAdapter			   = false;

		const char * name = nullptr;

		driver_id driverId = driver_id::eUnknown;

		std::uint64_t driverVersionRaw = 0;

		const char * driverVersion = nullptr;

		const char * driverInfo = nullptr;
	};

	using adapter_uuid_string = azo::array<char, 37>;

	using adapter_luid_string = azo::array<char, 17>;

	namespace detail_rhi
	{
		inline constexpr azo::array HexDigits{ '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f' };
	} // namespace detail_rhi

	[[nodiscard]] constexpr adapter_uuid_string format_adapter_uuid(const azo::array<std::uint8_t, 16> & uuid) AZO_NOEXCEPT
	{
		adapter_uuid_string text{};
		std::size_t at = 0;

		// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
		for (std::size_t byte = 0; byte < uuid.size(); ++byte)
		{
			if (byte == 4 || byte == 6 || byte == 8 || byte == 10)
			{
				text[at++] = '-';
			}

			text[at++] = detail_rhi::HexDigits[(uuid[byte] >> 4u) & 0x0Fu];
			text[at++] = detail_rhi::HexDigits[uuid[byte] & 0x0Fu];
		}

		text[at] = '\0';
		// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)

		return text;
	}

	[[nodiscard]] constexpr adapter_luid_string format_adapter_luid(const azo::array<std::uint8_t, 8> & luid) AZO_NOEXCEPT
	{
		adapter_luid_string text{};
		std::size_t at = 0;

		// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
		for (const std::uint8_t byte : luid)
		{
			text[at++] = detail_rhi::HexDigits[(byte >> 4u) & 0x0Fu];
			text[at++] = detail_rhi::HexDigits[byte & 0x0Fu];
		}

		text[at] = '\0';
		// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)

		return text;
	}

	enum class destroy_policy : std::uint8_t
	{
		eDeferUntilSafe,

		eRequireAlreadyIdle, //!< The caller must finish GPU work that uses the resource before destroying it.
	};

	struct destroy_desc final
	{
		destroy_policy policy = destroy_policy::eDeferUntilSafe;
		retire_point safeAfter{};
	};

	struct backend_info final
	{
		graphics_api_id id{};
		std::string_view canonicalName;
		std::string_view displayName;
		std::uint32_t apiVersionMajor = 0;
		std::uint32_t apiVersionMinor = 0;

		bool supportsSurfaces = false;

		bool supportsDebugMarkers = false;

		bool supportsExternalNativeAccess = false;
	};

	struct backend_create_info final
	{
		backend_info info{};
		void * (*createInstance)(const void * instanceDesc, rhi::error * error)AZO_NOEXCEPT = nullptr;
	};

	struct instance_api;
	class backend_block_set;

	class AZO_RHI_API instance final
	{
	public:
		instance() = default;

		[[nodiscard]] graphics_api_id get_graphics_api_id() const AZO_NOEXCEPT;

		[[nodiscard]] bool enumerate_adapters(std::span<adapter_info> adapters, std::uint32_t & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool enumerate_adapters(std::span<adapter_info> adapters, std::uint32_t & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<std::uint32_t> enumerate_adapters_with_result(std::span<adapter_info> adapters) const AZO_NOEXCEPT;

		[[nodiscard]] bool query_external_handle_support(const external_handle_support_desc & desc, external_handle_support & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool query_external_handle_support(
			const external_handle_support_desc & desc, external_handle_support & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle_support> query_external_handle_support_with_result(
			const external_handle_support_desc & desc) const AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;
		friend class unique_instance;

		instance(void * impl, const instance_api * dispatch) AZO_NOEXCEPT : m_impl(impl), m_dispatch(dispatch) {}

		void * m_impl					= nullptr;
		const instance_api * m_dispatch = nullptr;
	};

	class AZO_RHI_API unique_instance final
	{
	public:
		unique_instance() = default;

		unique_instance(const unique_instance &)			 = delete;
		unique_instance & operator=(const unique_instance &) = delete;

		unique_instance(unique_instance && other) AZO_NOEXCEPT : m_impl(other.m_impl), m_dispatch(other.m_dispatch)
		{
			other.m_impl	 = nullptr;
			other.m_dispatch = nullptr;
		}

		unique_instance & operator=(unique_instance && other) AZO_NOEXCEPT
		{
			if (this != &other)
			{
				reset();
				m_impl			 = other.m_impl;
				m_dispatch		 = other.m_dispatch;
				other.m_impl	 = nullptr;
				other.m_dispatch = nullptr;
			}

			return *this;
		}

		~unique_instance()
		{
			reset();
		}

		[[nodiscard]] instance get() const AZO_NOEXCEPT
		{
			return instance{ m_impl, m_dispatch };
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr;
		}

	private:
		friend struct detail_rhi::facade_builder;

		unique_instance(void * impl, const instance_api * dispatch) AZO_NOEXCEPT : m_impl(impl), m_dispatch(dispatch) {}

		void reset() AZO_NOEXCEPT;

		void * m_impl					= nullptr;
		const instance_api * m_dispatch = nullptr;
	};

	struct validation_message_counts final
	{
		std::uint64_t errors   = 0;
		std::uint64_t warnings = 0;
	};

	class AZO_RHI_API device final
	{
	public:
		device() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_blocks != nullptr;
		}

		[[nodiscard]] graphics_api_id get_graphics_api_id() const AZO_NOEXCEPT;
		[[nodiscard]] std::string_view get_graphics_api_name() const AZO_NOEXCEPT;

		[[nodiscard]] buffer_handle create_buffer(const buffer_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] buffer_handle create_buffer(const buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<buffer_handle> create_buffer_with_result(const buffer_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle create_texture(const texture_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle create_texture(const texture_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<texture_handle> create_texture_with_result(const texture_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_view_handle create_texture_view(texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_view_handle create_texture_view(texture_handle texture, const texture_view_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<texture_view_handle> create_texture_view_with_result(texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] sampler_handle create_sampler(const sampler_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] sampler_handle create_sampler(const sampler_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<sampler_handle> create_sampler_with_result(const sampler_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] heap_handle create_heap(const heap_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] heap_handle create_heap(const heap_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<heap_handle> create_heap_with_result(const heap_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] buffer_handle create_placed_buffer(const placed_buffer_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] buffer_handle create_placed_buffer(const placed_buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<buffer_handle> create_placed_buffer_with_result(const placed_buffer_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle create_placed_texture(const placed_texture_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle create_placed_texture(const placed_texture_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<texture_handle> create_placed_texture_with_result(const placed_texture_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] bool get_texture_memory_info(const texture_desc & desc, memory_info & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_texture_memory_info(const texture_desc & desc, memory_info & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<memory_info> get_texture_memory_info_with_result(const texture_desc & desc) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_buffer_memory_info(const buffer_desc & desc, memory_info & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_buffer_memory_info(const buffer_desc & desc, memory_info & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<memory_info> get_buffer_memory_info_with_result(const buffer_desc & desc) const AZO_NOEXCEPT;

		[[nodiscard]] descriptor_set_layout_handle create_descriptor_set_layout(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] descriptor_set_layout_handle create_descriptor_set_layout(const descriptor_set_layout_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<descriptor_set_layout_handle> create_descriptor_set_layout_with_result(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] pipeline_layout_handle create_pipeline_layout(const pipeline_layout_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] pipeline_layout_handle create_pipeline_layout(const pipeline_layout_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<pipeline_layout_handle> create_pipeline_layout_with_result(const pipeline_layout_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] descriptor_arena create_descriptor_arena(const descriptor_arena_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] descriptor_arena create_descriptor_arena(const descriptor_arena_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<descriptor_arena> create_descriptor_arena_with_result(const descriptor_arena_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] graphics_pipeline_handle create_graphics_pipeline(const graphics_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] graphics_pipeline_handle create_graphics_pipeline(const graphics_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<graphics_pipeline_handle> create_graphics_pipeline_with_result(const graphics_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] compute_pipeline_handle create_compute_pipeline(const compute_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] compute_pipeline_handle create_compute_pipeline(const compute_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<compute_pipeline_handle> create_compute_pipeline_with_result(const compute_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] ray_tracing_pipeline_handle create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] ray_tracing_pipeline_handle create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<ray_tracing_pipeline_handle> create_ray_tracing_pipeline_with_result(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] pipeline_cache_handle create_pipeline_cache(const pipeline_cache_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] pipeline_cache_handle create_pipeline_cache(const pipeline_cache_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<pipeline_cache_handle> create_pipeline_cache_with_result(const pipeline_cache_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] bool get_pipeline_cache_data(pipeline_cache_handle cache, pipeline_cache_data & out) AZO_NOEXCEPT;
		[[nodiscard]] bool get_pipeline_cache_data(pipeline_cache_handle cache, pipeline_cache_data & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<pipeline_cache_data> get_pipeline_cache_data_with_result(pipeline_cache_handle cache) AZO_NOEXCEPT;

		[[nodiscard]] acceleration_structure_handle create_acceleration_structure(const acceleration_structure_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] acceleration_structure_handle create_acceleration_structure(const acceleration_structure_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<acceleration_structure_handle> create_acceleration_structure_with_result(
			const acceleration_structure_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] query_pool_handle create_query_pool(const query_pool_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] query_pool_handle create_query_pool(const query_pool_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<query_pool_handle> create_query_pool_with_result(const query_pool_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] timeline_handle create_timeline(const timeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] timeline_handle create_timeline(const timeline_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<timeline_handle> create_timeline_with_result(const timeline_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] binary_semaphore_handle create_binary_semaphore(const binary_semaphore_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] binary_semaphore_handle create_binary_semaphore(const binary_semaphore_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<binary_semaphore_handle> create_binary_semaphore_with_result(const binary_semaphore_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] command_pool create_command_pool(const command_pool_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] command_pool create_command_pool(const command_pool_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<command_pool> create_command_pool_with_result(const command_pool_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] rhi::swapchain create_swapchain(const swapchain_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] rhi::swapchain create_swapchain(const swapchain_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<rhi::swapchain> create_swapchain_with_result(const swapchain_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] queue get_queue(queue_type type, std::uint32_t index = 0) AZO_NOEXCEPT;
		[[nodiscard]] queue get_queue(queue_type type, std::uint32_t index, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<queue> get_queue_with_result(queue_type type, std::uint32_t index = 0) AZO_NOEXCEPT;

		[[nodiscard]] std::uint32_t get_queue_count(queue_type type) const AZO_NOEXCEPT;

		[[nodiscard]] mapped_memory map(buffer_handle buffer, const map_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] mapped_memory map(buffer_handle buffer, const map_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<mapped_memory> map_with_result(buffer_handle buffer, const map_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] bool unmap(buffer_handle buffer) AZO_NOEXCEPT;
		[[nodiscard]] bool unmap(buffer_handle buffer, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] bool flush_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT;
		[[nodiscard]] bool flush_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] bool invalidate_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT;
		[[nodiscard]] bool invalidate_mapped_range(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT;

		bool update_descriptors(std::span<const descriptor_write_buffer> writes) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_buffer> writes, rhi::error & error) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_texture> writes) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_texture> writes, rhi::error & error) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_sampler> writes) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_sampler> writes, rhi::error & error) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_acceleration_structure> writes) AZO_NOEXCEPT;
		bool update_descriptors(std::span<const descriptor_write_acceleration_structure> writes, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool query_memory_budget(heap_type heap, memory_budget_info & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool query_memory_budget(heap_type heap, memory_budget_info & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<memory_budget_info> query_memory_budget_with_result(heap_type heap) const AZO_NOEXCEPT;
		bool set_residency_priority(std::span<const residency_priority_desc> priorities) AZO_NOEXCEPT;
		bool set_residency_priority(std::span<const residency_priority_desc> priorities, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool calibrate_timestamp(queue_type queueType, timestamp_calibration & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool calibrate_timestamp(queue_type queueType, timestamp_calibration & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<timestamp_calibration> calibrate_timestamp_with_result(queue_type queueType) const AZO_NOEXCEPT;

		[[nodiscard]] const device_caps & get_caps() const AZO_NOEXCEPT;
		[[nodiscard]] format_support get_format_support(rhi::format format) const AZO_NOEXCEPT;
		[[nodiscard]] const adapter_info & get_adapter_info() const AZO_NOEXCEPT;

		[[nodiscard]] bool get_texture_info(texture_handle texture, texture_info & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_texture_info(texture_handle texture, texture_info & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<texture_info> get_texture_info_with_result(texture_handle texture) const AZO_NOEXCEPT;

		[[nodiscard]] bool get_buffer_info(buffer_handle buffer, buffer_info & out) const AZO_NOEXCEPT;
		[[nodiscard]] bool get_buffer_info(buffer_handle buffer, buffer_info & out, rhi::error & error) const AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<buffer_info> get_buffer_info_with_result(buffer_handle buffer) const AZO_NOEXCEPT;

		[[nodiscard]] validation_message_counts get_validation_message_counts() const AZO_NOEXCEPT;

		// TODO(IanP): Break ABI here and switch all of the rhi::error items from references to pointers with nullptr as the default.
		/**
		 * \brief Destroys a resource and retires its associated memory if it is applicable.
		 */
		/// @{
		bool destroy(buffer_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(texture_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(texture_view_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(sampler_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(heap_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(descriptor_set_layout_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(descriptor_set_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(pipeline_layout_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(graphics_pipeline_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(compute_pipeline_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(ray_tracing_pipeline_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(pipeline_cache_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(acceleration_structure_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(query_pool_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(timeline_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		bool destroy(binary_semaphore_handle handle, const destroy_desc & desc = {}, rhi::error * error = nullptr) AZO_NOEXCEPT;
		/// @}

		bool collect_garbage() AZO_NOEXCEPT;
		bool collect_garbage(rhi::error & error) AZO_NOEXCEPT;
		bool collect_garbage(timeline_handle timeline, std::uint64_t completedValue) AZO_NOEXCEPT;
		bool collect_garbage(timeline_handle timeline, std::uint64_t completedValue, rhi::error & error) AZO_NOEXCEPT;

		template <graphics_api_tag Api>
		[[nodiscard]] buffer_handle adopt_buffer(const native_buffer<Api> & native, const adopted_buffer_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] buffer_handle adopt_buffer(const native_buffer<Api> & native, const adopted_buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<buffer_handle> adopt_buffer_with_result(const native_buffer<Api> & native, const adopted_buffer_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] texture_handle adopt_texture(const native_texture<Api> & native, const adopted_texture_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] texture_handle adopt_texture(const native_texture<Api> & native, const adopted_texture_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<texture_handle> adopt_texture_with_result(const native_texture<Api> & native, const adopted_texture_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_buffer(buffer_handle buffer, native_buffer<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_buffer(buffer_handle buffer, native_buffer<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_buffer<Api>> get_native_buffer_with_result(buffer_handle buffer) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_texture(texture_handle texture, native_texture<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_texture(texture_handle texture, native_texture<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_texture<Api>> get_native_texture_with_result(texture_handle texture) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] texture_view_handle adopt_texture_view(const native_texture_view<Api> & native, const adopted_texture_view_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] texture_view_handle adopt_texture_view(
			const native_texture_view<Api> & native, const adopted_texture_view_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<texture_view_handle> adopt_texture_view_with_result(
			const native_texture_view<Api> & native, const adopted_texture_view_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] sampler_handle adopt_sampler(const native_sampler<Api> & native, const adopted_sampler_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] sampler_handle adopt_sampler(const native_sampler<Api> & native, const adopted_sampler_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<sampler_handle> adopt_sampler_with_result(const native_sampler<Api> & native, const adopted_sampler_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_texture_view(texture_view_handle view, native_texture_view<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_texture_view(texture_view_handle view, native_texture_view<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_texture_view<Api>> get_native_texture_view_with_result(texture_view_handle view) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_sampler(sampler_handle sampler, native_sampler<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_sampler(sampler_handle sampler, native_sampler<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_sampler<Api>> get_native_sampler_with_result(sampler_handle sampler) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] timeline_handle adopt_timeline(const native_timeline<Api> & native, const adopted_timeline_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] timeline_handle adopt_timeline(const native_timeline<Api> & native, const adopted_timeline_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<timeline_handle> adopt_timeline_with_result(
			const native_timeline<Api> & native, const adopted_timeline_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] binary_semaphore_handle adopt_binary_semaphore(
			const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] binary_semaphore_handle adopt_binary_semaphore(
			const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<binary_semaphore_handle> adopt_binary_semaphore_with_result(
			const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_timeline(timeline_handle timeline, native_timeline<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_timeline(timeline_handle timeline, native_timeline<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_timeline<Api>> get_native_timeline_with_result(timeline_handle timeline) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_binary_semaphore(binary_semaphore_handle semaphore, native_binary_semaphore<Api> & out) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] bool get_native_binary_semaphore(binary_semaphore_handle semaphore, native_binary_semaphore<Api> & out, rhi::error & error) AZO_NOEXCEPT;
		template <graphics_api_tag Api>
		[[nodiscard]] rhi::result<native_binary_semaphore<Api>> get_native_binary_semaphore_with_result(binary_semaphore_handle semaphore) AZO_NOEXCEPT;

		[[nodiscard]] bool export_buffer(buffer_handle buffer, external_handle_type type, external_handle & out) AZO_NOEXCEPT;
		[[nodiscard]] bool export_buffer(buffer_handle buffer, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle> export_buffer_with_result(buffer_handle buffer, external_handle_type type) AZO_NOEXCEPT;
		[[nodiscard]] bool export_heap(heap_handle heap, external_handle_type type, external_handle & out) AZO_NOEXCEPT;
		[[nodiscard]] bool export_heap(heap_handle heap, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle> export_heap_with_result(heap_handle heap, external_handle_type type) AZO_NOEXCEPT;
		[[nodiscard]] bool export_texture(texture_handle texture, external_handle_type type, external_handle & out) AZO_NOEXCEPT;
		[[nodiscard]] bool export_texture(texture_handle texture, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle> export_texture_with_result(texture_handle texture, external_handle_type type) AZO_NOEXCEPT;
		[[nodiscard]] bool export_timeline(timeline_handle timeline, external_handle_type type, external_handle & out) AZO_NOEXCEPT;
		[[nodiscard]] bool export_timeline(timeline_handle timeline, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle> export_timeline_with_result(timeline_handle timeline, external_handle_type type) AZO_NOEXCEPT;
		[[nodiscard]] bool export_binary_semaphore(binary_semaphore_handle semaphore, external_handle_type type, external_handle & out) AZO_NOEXCEPT;
		[[nodiscard]] bool export_binary_semaphore(
			binary_semaphore_handle semaphore, external_handle_type type, external_handle & out, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<external_handle> export_binary_semaphore_with_result(
			binary_semaphore_handle semaphore, external_handle_type type) AZO_NOEXCEPT;

		[[nodiscard]] buffer_handle import_buffer(const external_buffer_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] buffer_handle import_buffer(const external_buffer_import_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<buffer_handle> import_buffer_with_result(const external_buffer_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] heap_handle import_heap(const external_heap_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] heap_handle import_heap(const external_heap_import_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<heap_handle> import_heap_with_result(const external_heap_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle import_texture(const external_texture_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] texture_handle import_texture(const external_texture_import_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<texture_handle> import_texture_with_result(const external_texture_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] timeline_handle import_timeline(const external_timeline_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] timeline_handle import_timeline(const external_timeline_import_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<timeline_handle> import_timeline_with_result(const external_timeline_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] binary_semaphore_handle import_binary_semaphore(const external_binary_semaphore_import_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] binary_semaphore_handle import_binary_semaphore(const external_binary_semaphore_import_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<binary_semaphore_handle> import_binary_semaphore_with_result(const external_binary_semaphore_import_desc & desc) AZO_NOEXCEPT;

		bool close_exported_handle(const external_handle & handle) AZO_NOEXCEPT;
		bool close_exported_handle(const external_handle & handle, rhi::error & error) AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;
		friend class unique_device;

		device(void * impl, backend_block_set * blocks) AZO_NOEXCEPT : m_impl(impl), m_blocks(blocks) {}

		buffer_handle createBufferRouted(const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		texture_handle createTextureRouted(const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;

		buffer_handle adoptBufferRaw(graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		texture_handle adoptTextureRaw(graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeBufferRaw(graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeTextureRaw(graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
		texture_view_handle adoptTextureViewRaw(
			graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		sampler_handle adoptSamplerRaw(graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeTextureViewRaw(graphics_api_id api, texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeSamplerRaw(graphics_api_id api, sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
		timeline_handle adoptTimelineRaw(graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		binary_semaphore_handle adoptBinarySemaphoreRaw(
			graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeTimelineRaw(graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;
		bool getNativeBinarySemaphoreRaw(graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT;

		void * m_impl				 = nullptr;
		backend_block_set * m_blocks = nullptr;
	};

	template <graphics_api_tag Api>
	buffer_handle device::adopt_buffer(const native_buffer<Api> & native, const adopted_buffer_desc & desc) AZO_NOEXCEPT
	{
		return adoptBufferRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	buffer_handle device::adopt_buffer(const native_buffer<Api> & native, const adopted_buffer_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptBufferRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<buffer_handle> device::adopt_buffer_with_result(const native_buffer<Api> & native, const adopted_buffer_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const buffer_handle handle = adoptBufferRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result<buffer_handle>{ handle } : rhi::result<buffer_handle>{ error };
	}

	template <graphics_api_tag Api>
	texture_handle device::adopt_texture(const native_texture<Api> & native, const adopted_texture_desc & desc) AZO_NOEXCEPT
	{
		return adoptTextureRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	texture_handle device::adopt_texture(const native_texture<Api> & native, const adopted_texture_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptTextureRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<texture_handle> device::adopt_texture_with_result(const native_texture<Api> & native, const adopted_texture_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const texture_handle handle = adoptTextureRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result{ handle } : rhi::result<texture_handle>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_buffer(buffer_handle buffer, native_buffer<Api> & out) AZO_NOEXCEPT
	{
		out = {};

		return getNativeBufferRaw(Api::Id, buffer, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_buffer(buffer_handle buffer, native_buffer<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		return getNativeBufferRaw(Api::Id, buffer, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_buffer<Api>> device::get_native_buffer_with_result(buffer_handle buffer) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_buffer<Api> out{};

		return getNativeBufferRaw(Api::Id, buffer, &out, &error) ? rhi::result<native_buffer<Api>>{ out } : rhi::result<native_buffer<Api>>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_texture(texture_handle texture, native_texture<Api> & out) AZO_NOEXCEPT
	{
		out = {};

		return getNativeTextureRaw(Api::Id, texture, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_texture(texture_handle texture, native_texture<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		out	  = {};
		error = {};

		return getNativeTextureRaw(Api::Id, texture, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_texture<Api>> device::get_native_texture_with_result(texture_handle texture) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_texture<Api> out{};

		return getNativeTextureRaw(Api::Id, texture, &out, &error) ? rhi::result<native_texture<Api>>{ out } : rhi::result<native_texture<Api>>{ error };
	}

	class AZO_RHI_API unique_device final
	{
	public:
		unique_device() = default;

		unique_device(const unique_device &)			 = delete;
		unique_device & operator=(const unique_device &) = delete;

		unique_device(unique_device && other) AZO_NOEXCEPT : m_impl(other.m_impl), m_blocks(other.m_blocks)
		{
			other.m_impl   = nullptr;
			other.m_blocks = nullptr;
		}

		unique_device & operator=(unique_device && other) AZO_NOEXCEPT
		{
			if (this != &other)
			{
				reset();
				m_impl		   = other.m_impl;
				m_blocks	   = other.m_blocks;
				other.m_impl   = nullptr;
				other.m_blocks = nullptr;
			}

			return *this;
		}

		~unique_device()
		{
			reset();
		}

		[[nodiscard]] device get() const AZO_NOEXCEPT
		{
			return device{ m_impl, m_blocks };
		}

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr;
		}

	private:
		friend struct detail_rhi::facade_builder;

		unique_device(void * impl, backend_block_set * blocks) AZO_NOEXCEPT : m_impl(impl), m_blocks(blocks) {}

		void reset() AZO_NOEXCEPT;

		void * m_impl				 = nullptr;
		backend_block_set * m_blocks = nullptr;
	};

	class graphics_api_registry final
	{
	public:
		template <graphics_api_tag Api>
		rhi::result<void> Register(const backend_create_info & createInfo)
		{
			return insert(Api::Id, createInfo);
		}

		[[nodiscard]] const backend_info * find(graphics_api_id id) const AZO_NOEXCEPT
		{
			const auto found = std::ranges::find(m_infos, id, &backend_info::id);

			return found != m_infos.end() ? &*found : nullptr;
		}

		[[nodiscard]] const backend_info * find(const std::string_view name) const AZO_NOEXCEPT
		{
			const auto found = std::ranges::find_if(m_infos,
				[name](const backend_info & info)
				{
					return name == info.canonicalName || name == short_api_name(info.canonicalName);
				});

			return found != m_infos.end() ? &*found : nullptr;
		}

		[[nodiscard]] bool is_registered(graphics_api_id id) const AZO_NOEXCEPT
		{
			return find(id) != nullptr;
		}

		[[nodiscard]] std::span<const backend_info> enumerate_backends() const AZO_NOEXCEPT
		{
			return m_infos;
		}

	private:
		friend struct detail_rhi::registry_access;

		AZO_RHI_API rhi::result<void> insert(graphics_api_id id, const backend_create_info & createInfo);

		azo::small_vector<backend_create_info, 4> m_entries;
		azo::small_vector<backend_info, 4> m_infos;
	};

	AZO_RHI_API rhi::result<unique_instance> create_instance(
		graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis, const instance_desc & desc);

	AZO_RHI_API rhi::result<unique_device> create_device(
		graphics_api_registry & registry, std::span<const graphics_api_id> preferredApis, const device_desc & desc);

	template <graphics_api_tag Api>
	rhi::result<unique_device> create_device(const device_desc & desc);

	template <>
	AZO_RHI_API rhi::result<unique_device> create_device<vulkan_api>(const device_desc & desc);
	template <>
	AZO_RHI_API rhi::result<unique_device> create_device<d3d12_api>(const device_desc & desc);
	template <>
	AZO_RHI_API rhi::result<unique_device> create_device<metal_api>(const device_desc & desc);
	template <>
	AZO_RHI_API rhi::result<unique_device> create_device<metal4_api>(const device_desc & desc);
	template <>
	AZO_RHI_API rhi::result<unique_device> create_device<null_api>(const device_desc & desc);

	template <graphics_api_tag Api>
	texture_view_handle device::adopt_texture_view(const native_texture_view<Api> & native, const adopted_texture_view_desc & desc) AZO_NOEXCEPT
	{
		return adoptTextureViewRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	texture_view_handle device::adopt_texture_view(
		const native_texture_view<Api> & native, const adopted_texture_view_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptTextureViewRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<texture_view_handle> device::adopt_texture_view_with_result(
		const native_texture_view<Api> & native, const adopted_texture_view_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const texture_view_handle handle = adoptTextureViewRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result<texture_view_handle>{ handle } : rhi::result<texture_view_handle>{ error };
	}

	template <graphics_api_tag Api>
	sampler_handle device::adopt_sampler(const native_sampler<Api> & native, const adopted_sampler_desc & desc) AZO_NOEXCEPT
	{
		return adoptSamplerRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	sampler_handle device::adopt_sampler(const native_sampler<Api> & native, const adopted_sampler_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptSamplerRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<sampler_handle> device::adopt_sampler_with_result(const native_sampler<Api> & native, const adopted_sampler_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const sampler_handle handle = adoptSamplerRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result<sampler_handle>{ handle } : rhi::result<sampler_handle>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_texture_view(texture_view_handle view, native_texture_view<Api> & out) AZO_NOEXCEPT
	{
		return getNativeTextureViewRaw(Api::Id, view, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_texture_view(texture_view_handle view, native_texture_view<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return getNativeTextureViewRaw(Api::Id, view, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_texture_view<Api>> device::get_native_texture_view_with_result(texture_view_handle view) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_texture_view<Api> out{};

		return getNativeTextureViewRaw(Api::Id, view, &out, &error) ? rhi::result<native_texture_view<Api>>{ out }
																	: rhi::result<native_texture_view<Api>>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_sampler(sampler_handle sampler, native_sampler<Api> & out) AZO_NOEXCEPT
	{
		return getNativeSamplerRaw(Api::Id, sampler, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_sampler(sampler_handle sampler, native_sampler<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return getNativeSamplerRaw(Api::Id, sampler, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_sampler<Api>> device::get_native_sampler_with_result(sampler_handle sampler) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_sampler<Api> out{};

		return getNativeSamplerRaw(Api::Id, sampler, &out, &error) ? rhi::result<native_sampler<Api>>{ out } : rhi::result<native_sampler<Api>>{ error };
	}

	template <graphics_api_tag Api>
	timeline_handle device::adopt_timeline(const native_timeline<Api> & native, const adopted_timeline_desc & desc) AZO_NOEXCEPT
	{
		return adoptTimelineRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	timeline_handle device::adopt_timeline(const native_timeline<Api> & native, const adopted_timeline_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptTimelineRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<timeline_handle> device::adopt_timeline_with_result(const native_timeline<Api> & native, const adopted_timeline_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const timeline_handle handle = adoptTimelineRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result<timeline_handle>{ handle } : rhi::result<timeline_handle>{ error };
	}

	template <graphics_api_tag Api>
	binary_semaphore_handle device::adopt_binary_semaphore(const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc) AZO_NOEXCEPT
	{
		return adoptBinarySemaphoreRaw(Api::Id, &native, desc, nullptr);
	}

	template <graphics_api_tag Api>
	binary_semaphore_handle device::adopt_binary_semaphore(
		const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return adoptBinarySemaphoreRaw(Api::Id, &native, desc, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<binary_semaphore_handle> device::adopt_binary_semaphore_with_result(
		const native_binary_semaphore<Api> & native, const adopted_binary_semaphore_desc & desc) AZO_NOEXCEPT
	{
		rhi::error error{};
		const binary_semaphore_handle handle = adoptBinarySemaphoreRaw(Api::Id, &native, desc, &error);

		return handle.is_valid() ? rhi::result<binary_semaphore_handle>{ handle } : rhi::result<binary_semaphore_handle>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_timeline(timeline_handle timeline, native_timeline<Api> & out) AZO_NOEXCEPT
	{
		return getNativeTimelineRaw(Api::Id, timeline, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_timeline(timeline_handle timeline, native_timeline<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return getNativeTimelineRaw(Api::Id, timeline, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_timeline<Api>> device::get_native_timeline_with_result(timeline_handle timeline) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_timeline<Api> out{};

		return getNativeTimelineRaw(Api::Id, timeline, &out, &error) ? rhi::result<native_timeline<Api>>{ out } : rhi::result<native_timeline<Api>>{ error };
	}

	template <graphics_api_tag Api>
	bool device::get_native_binary_semaphore(binary_semaphore_handle semaphore, native_binary_semaphore<Api> & out) AZO_NOEXCEPT
	{
		return getNativeBinarySemaphoreRaw(Api::Id, semaphore, &out, nullptr);
	}

	template <graphics_api_tag Api>
	bool device::get_native_binary_semaphore(binary_semaphore_handle semaphore, native_binary_semaphore<Api> & out, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		return getNativeBinarySemaphoreRaw(Api::Id, semaphore, &out, &error);
	}

	template <graphics_api_tag Api>
	rhi::result<native_binary_semaphore<Api>> device::get_native_binary_semaphore_with_result(binary_semaphore_handle semaphore) AZO_NOEXCEPT
	{
		rhi::error error{};
		native_binary_semaphore<Api> out{};

		return getNativeBinarySemaphoreRaw(Api::Id, semaphore, &out, &error) ? rhi::result<native_binary_semaphore<Api>>{ out }
																			 : rhi::result<native_binary_semaphore<Api>>{ error };
	}

} // namespace azo::rhi

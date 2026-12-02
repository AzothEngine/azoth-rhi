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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"

#include "__backends/vulkan/internal.hpp"
#include "__detail/driver_version.hpp"

#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <optional>
#include <span>

namespace azo::rhi::vulkan
{
	graphics_api_id vulkan_instance_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
	{
		return vulkan_api::Id;
	}

	bool vulkan_enumerate_adapters(void * impl, std::span<adapter_info> adapters, std::uint32_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.enumerateAdapters");

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "adapter count output pointer is null");
		}

		*out			= 0;
		auto * instance = static_cast<vulkan_instance *>(impl);

		const auto enumerated = enumerate<vk::PhysicalDevice>(
			[&](std::uint32_t * count, vk::PhysicalDevice * values)
			{
				return instance->instance.enumeratePhysicalDevices(count, values, instance->dispatch);
			});
		if (enumerated.result != vk::Result::eSuccess)
		{
			return fail_native(error, "Vulkan adapter enumeration failed", enumerated.result);
		}

		const azo::vector<vk::PhysicalDevice> & physicals = enumerated.value;
		instance->adapterNames.clear();
		instance->driverInfos.clear();
		instance->driverVersions.clear();
		if (!detail_rhi::try_reserve(instance->adapterNames, physicals.size()) || !detail_rhi::try_reserve(instance->driverInfos, physicals.size()) ||
			!detail_rhi::try_reserve(instance->driverVersions, physicals.size()))
		{
			return fail(error, error_code::eOutOfHostMemory, "Vulkan adapter name storage allocation failed");
		}

		for (const vk::PhysicalDevice & phys : physicals)
		{
			const auto chain = phys.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceDriverProperties>(instance->dispatch);
			const vk::PhysicalDeviceProperties & props = chain.get<vk::PhysicalDeviceProperties2>().properties;
			const auto & driverProps				   = chain.get<vk::PhysicalDeviceDriverProperties>();

			if (!detail_rhi::try_push_back(instance->adapterNames, props.deviceName.data()) ||
				!detail_rhi::try_push_back(instance->driverInfos, driverProps.driverInfo.data()) ||
				!detail_rhi::try_push_back(instance->driverVersions, format_vulkan_driver_version(map_driver_id(driverProps.driverID), props.driverVersion)))
			{
				return fail(error, error_code::eOutOfHostMemory, "Vulkan adapter name storage allocation failed");
			}
		}

		std::uint32_t usable = 0;
		for (std::uint32_t i = 0; i < physicals.size(); ++i)
		{
			// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			if (vulkan_adapter_refusal(physicals[i], instance->dispatch) != nullptr)
			{
				continue;
			}

			const std::uint32_t slot = usable;
			++usable;

			if (slot >= adapters.size())
			{
				continue;
			}

			const auto chain = physicals[i].getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceDriverProperties, vk::PhysicalDeviceIDProperties>(
				instance->dispatch);
			const vk::PhysicalDeviceProperties & props = chain.get<vk::PhysicalDeviceProperties2>().properties;
			const auto & driverProps				   = chain.get<vk::PhysicalDeviceDriverProperties>();
			adapters[slot]							   = adapter_info{
				.type					   = map_adapter_type(props.deviceType),
				.apiId					   = vulkan_api::Id,
				.adapterIndex			   = i,
				.vendorId				   = props.vendorID,
				.deviceId				   = props.deviceID,
				.unifiedMemoryArchitecture = props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu || props.deviceType == vk::PhysicalDeviceType::eCpu,
				.name					   = instance->adapterNames[i].c_str(),
				.driverId				   = map_driver_id(driverProps.driverID),
				.driverVersionRaw		   = props.driverVersion,
				.driverVersion			   = instance->driverVersions[i].c_str(),
				.driverInfo				   = instance->driverInfos[i].c_str(),
			};
			fill_adapter_identity(adapters[slot], chain.get<vk::PhysicalDeviceIDProperties>());
			// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		}

		return store(out, usable, error);
	}

	std::optional<vk::ExternalMemoryHandleTypeFlagBits> map_memory_handle_type(const external_handle_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case external_handle_type::eOpaqueFd:		  return vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd;
		case external_handle_type::eOpaqueWin32:	  return vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32;
		case external_handle_type::eOpaqueWin32Kmt:	  return vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32Kmt;
		case external_handle_type::eD3D12Resource:	  return vk::ExternalMemoryHandleTypeFlagBits::eD3D12Resource;
		case external_handle_type::eD3D12Heap:		  return vk::ExternalMemoryHandleTypeFlagBits::eD3D12Heap;
		case external_handle_type::eDmaBuf:			  return vk::ExternalMemoryHandleTypeFlagBits::eDmaBufEXT;
		case external_handle_type::eD3D12Fence:
		case external_handle_type::eMtlSharedEvent:
		case external_handle_type::eMtlSharedTexture: break;
		}

		return std::nullopt;
	}

	std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> map_semaphore_handle_type(const external_handle_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case external_handle_type::eOpaqueFd:		  return vk::ExternalSemaphoreHandleTypeFlagBits::eOpaqueFd;
		case external_handle_type::eOpaqueWin32:	  return vk::ExternalSemaphoreHandleTypeFlagBits::eOpaqueWin32;
		case external_handle_type::eOpaqueWin32Kmt:	  return vk::ExternalSemaphoreHandleTypeFlagBits::eOpaqueWin32Kmt;
		case external_handle_type::eD3D12Fence:		  return vk::ExternalSemaphoreHandleTypeFlagBits::eD3D12Fence;
		case external_handle_type::eD3D12Resource:
		case external_handle_type::eD3D12Heap:
		case external_handle_type::eDmaBuf:
		case external_handle_type::eMtlSharedEvent:
		case external_handle_type::eMtlSharedTexture: break;
		}

		return std::nullopt;
	}

	vk::ExternalMemoryHandleTypeFlags map_memory_handle_types(const flags<external_handle_type> types) AZO_NOEXCEPT
	{
		vk::ExternalMemoryHandleTypeFlags out{};
		for (const external_handle_type type : AllExternalHandleTypes)
		{
			if (const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(type); bit && types.contains(type))
			{
				out |= *bit;
			}
		}

		return out;
	}

	vk::ExternalSemaphoreHandleTypeFlags map_semaphore_handle_types(const flags<external_handle_type> types) AZO_NOEXCEPT
	{
		vk::ExternalSemaphoreHandleTypeFlags out{};
		for (const external_handle_type type : AllExternalHandleTypes)
		{
			if (const std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> bit = map_semaphore_handle_type(type); bit && types.contains(type))
			{
				out |= *bit;
			}
		}

		return out;
	}

	namespace
	{
		[[nodiscard]] flags<external_handle_type> map_memory_handle_mask(const vk::ExternalMemoryHandleTypeFlags mask) AZO_NOEXCEPT
		{
			flags<external_handle_type> out;
			for (const external_handle_type type : AllExternalHandleTypes)
			{
				if (const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(type); bit && (mask & *bit))
				{
					out |= type;
				}
			}

			return out;
		}

		[[nodiscard]] flags<external_handle_type> map_semaphore_handle_mask(const vk::ExternalSemaphoreHandleTypeFlags mask) AZO_NOEXCEPT
		{
			flags<external_handle_type> out;
			for (const external_handle_type type : AllExternalHandleTypes)
			{
				if (const std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> bit = map_semaphore_handle_type(type); bit && (mask & *bit))
				{
					out |= type;
				}
			}

			return out;
		}

		void fill_from_memory_properties(external_handle_support & out, const vk::ExternalMemoryProperties & props) AZO_NOEXCEPT
		{
			out.exportable		= static_cast<bool>(props.externalMemoryFeatures & vk::ExternalMemoryFeatureFlagBits::eExportable);
			out.importable		= static_cast<bool>(props.externalMemoryFeatures & vk::ExternalMemoryFeatureFlagBits::eImportable);
			out.compatibleTypes = map_memory_handle_mask(props.compatibleHandleTypes);
		}
	} // namespace

	external_handle_support vulkan_external_support_of(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch,
		const external_handle_support_desc & desc, const vk::BufferUsageFlags bufferUsage) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.externalSupportOf");
		external_handle_support support{};

		switch (desc.kind)
		{
		case external_object_kind::eHeap:
		case external_object_kind::eBuffer:
		{
			const std::optional<vk::ExternalMemoryHandleTypeFlagBits> handleType = map_memory_handle_type(desc.handleType);
			if (!handleType)
			{
				break;
			}

			vk::PhysicalDeviceExternalBufferInfo info;
			info.handleType = *handleType;

			info.usage = bufferUsage;
			fill_from_memory_properties(support, phys.getExternalBufferProperties(info, dispatch).externalMemoryProperties);
			break;
		}

		case external_object_kind::eTexture:
		{
			const std::optional<vk::ExternalMemoryHandleTypeFlagBits> handleType = map_memory_handle_type(desc.handleType);
			if (!handleType || desc.format == format::eUndefined)
			{
				break;
			}

			vk::PhysicalDeviceImageFormatInfo2 formatInfo;
			formatInfo.format = map_format(desc.format);
			formatInfo.type	  = vk::ImageType::e2D;
			formatInfo.tiling = vk::ImageTiling::eOptimal;
			formatInfo.usage  = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst;

			vk::PhysicalDeviceExternalImageFormatInfo externalInfo;
			externalInfo.handleType = *handleType;
			formatInfo.pNext		= &externalInfo;

			vk::ImageFormatProperties2 properties;
			vk::ExternalImageFormatProperties externalProperties;
			properties.pNext = &externalProperties;

			if (phys.getImageFormatProperties2(&formatInfo, &properties, dispatch) != vk::Result::eSuccess)
			{
				break;
			}

			fill_from_memory_properties(support, externalProperties.externalMemoryProperties);
			break;
		}

		case external_object_kind::eTimeline:
		case external_object_kind::eBinarySemaphore:
		{
			const std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> handleType = map_semaphore_handle_type(desc.handleType);
			if (!handleType)
			{
				break;
			}

			vk::PhysicalDeviceExternalSemaphoreInfo info;
			info.handleType = *handleType;

			vk::SemaphoreTypeCreateInfo semaphoreType;
			semaphoreType.semaphoreType = desc.kind == external_object_kind::eTimeline ? vk::SemaphoreType::eTimeline : vk::SemaphoreType::eBinary;
			info.pNext					= &semaphoreType;

			const vk::ExternalSemaphoreProperties props = phys.getExternalSemaphoreProperties(info, dispatch);
			support.exportable		= static_cast<bool>(props.externalSemaphoreFeatures & vk::ExternalSemaphoreFeatureFlagBits::eExportable);
			support.importable		= static_cast<bool>(props.externalSemaphoreFeatures & vk::ExternalSemaphoreFeatureFlagBits::eImportable);
			support.compatibleTypes = map_semaphore_handle_mask(props.compatibleHandleTypes);
			break;
		}
		}

		return support;
	}

	bool vulkan_query_external_handle_support(
		void * impl, const external_handle_support_desc & desc, external_handle_support * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.queryExternalHandleSupport");

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external handle support needs somewhere to write the result");
		}

		*out			= {};
		auto * instance = static_cast<vulkan_instance *>(impl);

		const auto enumerated = enumerate<vk::PhysicalDevice>(
			[&](std::uint32_t * count, vk::PhysicalDevice * values)
			{
				return instance->instance.enumeratePhysicalDevices(count, values, instance->dispatch);
			});
		if (enumerated.result != vk::Result::eSuccess)
		{
			return fail_native(error, "Vulkan adapter enumeration failed", enumerated.result);
		}

		if (desc.adapterIndex >= enumerated.value.size())
		{
			return fail(error, error_code::eInvalidArgument, "external handle support asked about an adapter index this instance does not have");
		}

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		*out = vulkan_external_support_of(enumerated.value[desc.adapterIndex], instance->dispatch, desc, ExternalQueryBufferUsage);

		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		return succeed(error);
	}

	bool vulkan_refuse_unexportable(const vulkan_device * device, const flags<external_handle_type> declared, const external_object_kind kind,
		const rhi::format format, const vk::BufferUsageFlags bufferUsage, const char * what, rhi::error * error) AZO_NOEXCEPT
	{
		if (declared.empty())
		{
			return true;
		}

		for (const external_handle_type type : AllExternalHandleTypes)
		{
			if (!declared.contains(type))
			{
				continue;
			}

			const external_handle_support_desc query
			{
				.adapterIndex = 0,
				.kind		  = kind,
				.handleType	  = type,
				.format		  = format,
			};
			if (!vulkan_external_support_of(device->phys, device->dispatch, query, bufferUsage).exportable)
			{
				return fail(error, error_code::eUnsupportedFeature, what);
			}
		}

		return true;
	}

	void * vulkan_instance_create_device(void * impl, const device_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		void * out = make_owned_device(static_cast<vulkan_instance *>(impl), desc, error);
		if (out != nullptr && error != nullptr)
		{
			*error = {};
		}

		return out;
	}

	void * vulkan_create_instance(const void * instanceDesc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.createInstance");
		void * out = make_owned_instance(*static_cast<const instance_desc *>(instanceDesc), error);
		if (out != nullptr && error != nullptr)
		{
			*error = {};
		}

		return out;
	}

} // namespace azo::rhi::vulkan
